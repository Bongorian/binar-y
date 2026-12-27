"""Load the actual CE PE sections, bind a mock COREDLL and run the ARM code."""
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3,UC_ARM_REG_LR,UC_ARM_REG_PC,UC_ARM_REG_SP
from pathlib import Path
from struct import unpack_from,pack
pe=Path('build/BYPOWER/AppMain_.exe').read_bytes()
def check(mode):
    c=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    c.mem_map(65536,0x30000)
    for at in (376,416):
        rva,size,pos=unpack_from('<3I',pe,at+12)
        c.mem_write(65536+rva,pe[pos:pos+size])
    def read(a):return unpack_from('<I',c.mem_read(a,4))[0]
    names=[]
    for i in range(13):
        ptr=65536+read(0x12040+4*i)
        names.append(bytes(c.mem_read(ptr+2,32)).split(b'\0')[0].decode())
        c.mem_write(0x12080+4*i,pack('<I',0x20000+i*4))
    names.append('status')
    log=[]; exitcode=[]
    def mock(c,a,size,_):
        name=names[(a-0x20000)//4]
        x,y,z,t=[c.reg_read(r) for r in [UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3]]
        v=1
        if name=='GetModuleFileNameW':
            s='\\SD\\アプリ\\BYPOWER\\AppMain_.exe'
            c.mem_write(y,(s+'\0').encode('utf-16-le'));v=len(s)
        if name=='GetProcAddressW':v=0x20034
        if name=='CreateFileW':
            assert 'BAT00.BIN' in c.mem_read(x,100).decode('utf-16-le',errors='ignore')
            assert read(c.reg_read(UC_ARM_REG_SP))==1
        if name=='status':
            assert y==96 and z==1
            v=56 if mode!='empty' else 0
            c.mem_write(x+28,pack('<i',-45))
        if name=='GetTickCount':v=len(log)*1000
        if name=='WriteFile':
            log.append(bytes(c.mem_read(y,z)))
            c.mem_write(t,pack('<I',z if mode!='short' else 0))
        if name=='TerminateProcess':
            assert x==66
            exitcode.append(y);c.emu_stop();return
        c.reg_write(UC_ARM_REG_R0,v);c.reg_write(UC_ARM_REG_PC,c.reg_read(UC_ARM_REG_LR))
    c.hook_add(UC_HOOK_CODE,mock,begin=0x20000,end=0x20038)
    c.reg_write(UC_ARM_REG_SP,0x3f000)
    c.emu_start(65536+unpack_from('<I',pe,168)[0],0,count=500000)
    assert exitcode==[4 if mode=='short' else 0] and len(log)==(1 if mode=='short' else 26)
    assert all(len(x)==128 and x[:4]==b'BYC1' for x in log)
for mode in ('normal','short','empty'):check(mode)
print('CE ARM app mock: 26 samples, unavailable fields, short write OK')
