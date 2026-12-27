"""Exercise ARM idle transitions with mock timer and wake signals."""
import struct,sys
from unicorn import UC_HOOK_CODE,UC_HOOK_MEM_WRITE,UC_HOOK_MEM_READ
from unicorn.arm_const import UC_ARM_REG_LR,UC_ARM_REG_R0,UC_ARM_REG_PC,UC_ARM_REG_CPSR
from codec import fixture,load_symbols,timer
syms=load_symbols(sys.argv[1])
rot=0x800680a0
ic,raw,line,cpu=0x80000020,0x800000b0,0x80000440,0x80040050
route=0x80000120+93*16
buf=0x421fc000
for kind,expected in [('ok',1),('deadline',3),('busy',2),('disabled',0),('stale',1)]:
    c=fixture(syms)
    uc=c.cpu
    def put(a,v):uc.mem_write(a,struct.pack('<I',v))
    def get(a):return int.from_bytes(uc.mem_read(a,4),'little')
    def write(u,access,a,size,v,user):
        assert a&~15 in (rot,rot+32,ic,line,cpu,route),hex(a)
        if a&15 in (4,8):
            b=a&~15
            put(b,get(b)|v if a&4 else get(b)&~v)
        if a==rot+8 and v&32768:put(raw,0)
    def code(u,a,size,user):
        if a==syms['power_charging']:
            u.reg_write(UC_ARM_REG_R0,int(kind!='disabled'))
            u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
        elif (get(a)&0xffff0fff)==0xee070f90:
            assert get(route)==0 and get(line)==20 and get(rot+32)==8
            assert get(cpu)&4096 and get(ic)&0x20000 and not get(ic)&0x10000
            u.reg_write(UC_ARM_REG_PC,a+4)
    def tick(u,access,a,size,v,user):
        if get(rot+32)==8 and kind!='deadline':
            put(raw,1<<18);put(rot,get(rot)|32768)
    uc.hook_add(UC_HOOK_MEM_WRITE,write,begin=0x80000000,end=0x8006ffff)
    uc.hook_add(UC_HOOK_CODE,code)
    uc.hook_add(UC_HOOK_MEM_READ,tick,begin=timer,end=timer)
    uc.reg_write(UC_ARM_REG_CPSR,0xd3)
    put(cpu,0x11001);put(ic,0xf0000);put(route,4)
    if kind=='busy':put(rot,123)
    if kind=='stale':put(rot,32768)
    for _ in range(4):c.call('eco_rest')
    c.call('eco_stats',buf)
    assert get(buf+4)==expected,(kind,get(buf+4))
    assert get(buf+8)==(3 if expected==1 else 0)
    assert get(cpu)==0x11001 and get(ic)==0xf0000 and get(route)==4
    assert get(rot)==(123 if kind=='busy' else 0) and get(line)==get(rot+32)==0
print('ARM ECO: wake, restore, stale flag, timer ownership, timeout and disabled OK')
