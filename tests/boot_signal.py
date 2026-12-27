"""Inject pre-SD boot failures into the real ARM entry, no card attached."""
from pathlib import Path
import sys,struct
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_R2, UC_CPU_ARM_926
base,dt,lcd,pwm,timer=0x42000000,0x47b65000,0x80030000,0x80064000,0x8001c0c0
def run(passed,code):
    cpu=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_926)
    cpu.mem_map(0x8000,0x14000)
    cpu.mem_map(base,4<<20)
    cpu.mem_map(dt,65536)
    cpu.mem_map(0x80000000,1<<20)
    cpu.mem_write(base,Path('build/brain.zImage').read_bytes())
    cpu.mem_write(dt,(Path(sys.argv[1])/'imx28-pwsh5.dtb').read_bytes())
    cpu.reg_write(UC_ARM_REG_R2,dt if passed!=2 else 0)
    def put(a,v):cpu.mem_write(a,struct.pack('<I',v))
    def get(a):return int.from_bytes(cpu.mem_read(a,4),'little')
    put(pwm,3); put(pwm+16,90<<16); put(pwm+32,0x1b01f3)
    if (passed,code)==(3,2):put(0x80040120,1<<29)
    reset=[]
    frames=[]
    total=passed+3*code
    # Check before and after clearing BSS. The framebuffer later
    # overwrites this location when the splash is drawn.
    sentinel=base+0x100000
    put(sentinel,0x12345678)
    levels=[]
    times=[]
    def read(uc,access,a,size,v,user):
        if a==timer:put(a,get(a)+1000)
        if a==lcd and passed==3:
            if code==1:put(a,1<<31)
            if code==3:put(a,1<<30)
            if code==5 and reset:put(a,get(a)|1)
    def write(uc,access,a,size,v,user):
        assert not 0x80012000<=a<0x80014000
        if a==0x80004004:
            assert v==1<<13
            if (passed,code)!=(3,6):put(a-4,v)
        if a==lcd+8:put(lcd,get(lcd)&~v)
        if a==lcd+4 and v==1<<31:
            reset.append(get(timer))
            put(lcd,1<<31 if (passed,code)==(3,4) else 3<<30)
        if a==lcd+4 and v==1 and get(lcd)&32:
            assert passed>=4 and len(reset)==1
            failure=4 if get(lcd+0x30)==0x10001 else 6
            if failure==6:
                frames.append(8)
                assert not levels and passed==8
            if code==failure:put(lcd,get(lcd)|1)
            if code==failure+1:put(lcd+0x10,1<<25)
        assert not 0x80074000<=a<0x80075000
        if a==pwm+32:
            if passed<8: assert get(sentinel)==0
            times.append(get(timer))
            levels.append(get(pwm+16))
            assert v==0x1b01f3
            if len(levels)==2*total:uc.emu_stop()
    cpu.hook_add(UC_HOOK_MEM_READ,read,begin=0x80000000,end=0x800fffff)
    cpu.hook_add(UC_HOOK_MEM_WRITE,write,begin=0x80000000,end=0x800fffff)
    cpu.emu_start(base,base+(1<<20),count=50000000)
    assert levels==[11<<16,90<<16]*total,levels
    for i in range(total):
        assert 220000<=times[2*i+1]-times[2*i]<240000
        if i:
            gap=times[2*i]-times[2*i-1]
            assert (gap>=2000000)==(i>=passed and (i-passed)%code==0)
    print('ARM dim, restore and boot error group',passed,code,'OK')
run(2,1)
for code in range(1,7):run(3,code)
for code in (4,5):run(4,code)
for phase in (8,):
    for code in (6,7):run(phase,code)
