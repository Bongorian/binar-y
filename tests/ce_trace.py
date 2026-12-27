"""Relocate BYTRACE and execute the imported mapping/read/unmap path with read-only pages."""
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE,UC_PROT_READ
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3,UC_ARM_REG_LR,UC_ARM_REG_PC,UC_ARM_REG_SP
from pathlib import Path
from struct import pack,unpack_from
pe=Path('build/BYTRACE/ByTrace.dll').read_bytes()
c=Uc(UC_ARCH_ARM,UC_MODE_ARM)
base=0x600000
c.mem_map(base,0x10000)
for at in (376,416):
    rva,size,pos=unpack_from('<3I',pe,at+12)
    c.mem_write(base+rva,pe[pos:pos+size])
def u(a):return unpack_from('<I',c.mem_read(a,4))[0]
def put(a,v):c.mem_write(a,pack('<I',v))
def string(a):return bytes(c.mem_read(a,32)).split(b'\0')[0].decode()
for i in range((u(base+0x2604)-8)//2):
    v=unpack_from('<H',c.mem_read(base+0x2608+2*i,2))[0]
    if not v:continue
    a=base+4096+(v&4095);put(a,u(a)+base-0x10000000)
exp={string(base+u(base+0x2480+4*i)):base+u(base+0x2440+4*i) for i in range(10)}
names=[]
for i in range(6):
    names.append(string(base+2+u(base+0x2040+4*i)))
    put(base+0x20a0+4*i,base+0x3000+4*i)
names.extend(['MmMapIoSpace','MmUnmapIoSpace'])
seen=[]
for a in (0x80050000,0x80044000):
    c.mem_map(a,4096,UC_PROT_READ)
    for i in range(0,512,16):put(a+i,a+i)
def mock(c,a,size,_):
    x,y,z,w=[c.reg_read(r) for r in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3)]
    name=names[(a-base-0x3000)//4]
    v=1
    if name=='LocalAlloc':v=base+0x4000
    if name=='GetProcAddressW':
        s=bytes(c.mem_read(y,40)).decode('utf-16-le').split('\0')[0]
        v=base+0x3000+4*names.index(s)
    if name=='MmMapIoSpace':
        assert not y and not w and z==4096 and x in (0x80050000,0x80044000)
        seen.append(x);v=x
    if name=='MmUnmapIoSpace':seen.remove(x)
    c.reg_write(UC_ARM_REG_R0,v);c.reg_write(UC_ARM_REG_PC,c.reg_read(UC_ARM_REG_LR))
c.hook_add(UC_HOOK_CODE,mock,begin=base+0x3000,end=base+0x3020)
def call(name,x=0,y=0,z=0):
    for r,v in zip([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_LR,UC_ARM_REG_SP],[x,y,z,base+0x3500,base+0xf000]):c.reg_write(r,v)
    c.emu_start(exp['BYP_'+name],base+0x3500,count=5000)
    return c.reg_read(UC_ARM_REG_R0)
ctx=call('Init')
buf=base+0x5000
assert len(seen)==2 and call('Read',ctx,buf,100)==0xffffffff
assert call('Read',ctx,buf,96)==96 and call('Write',ctx,buf,96)==0xffffffff
assert [u(buf+i*4) for i in range(2,24)]==[0x80050000+16*i for i in (2,20,0,1,*range(5,13),2,20)]+[0x80044030,0x800440c0,0x800440e0,0x80044010]+[0x80050000+16*i for i in range(13,17)]
assert call('Deinit',ctx)==1 and not seen
print('Relocated driver: fixed ADC and PMU reads, write rejection and unmap OK')
