from pathlib import Path
import codec,struct,subprocess,sys
from unicorn import UC_HOOK_MEM_WRITE
codec.image=Path('build/trial.zImage').read_bytes()
symbols={s[2]:int(s[0],16) for line in subprocess.check_output([sys.argv[1],'build/trial.elf'],text=True).splitlines() if len(s:=line.split())==3}
a,b=0x80050000,0x421fc000
for case in ('success','stall','busy','handoff'):
    c=codec.fixture(symbols)
    def get(addr):return int.from_bytes(c.cpu.mem_read(addr,4),'little')
    def put(addr,v):c.cpu.mem_write(addr,struct.pack('<I',v))
    def write(uc,access,addr,size,v,user):
        assert a<=addr<a+512
        r=addr&~15
        if addr&15 in (4,8):put(r,get(r)|v if addr&4 else get(r)&~v)
        if addr==a+4:
            if v==48:
                put(a+0x90,1300);put(a+0xa0,2500)
            else:
                assert v==16 and get(a+32)&1023==0x107 and (get(a+0x140)>>16)&255==0
                if case=='stall':return
                put(a+0x90,3777)
            put(a+0x10,get(a+0x10)|v);put(a,get(a)&~v)
    for addr in (a,0x80044000):c.cpu.hook_add(UC_HOOK_MEM_WRITE,write,begin=addr,end=addr+511)
    put(a+32,0x30008000)
    put(a+0x140,0x76543210)
    if case=='busy':put(a,1<<24)
    c.call('power_poll',2000000)
    c.call('power_ntc',b,1)
    for i in range(1,40):
        c.call('power_poll',2000000+500*i)
        if i==6 and case=='handoff':c.call('power_release')
    c.call('power_ntc',b,0)
    assert get(a+32)==0x30008000 and get(a+0x140)==0x76543210
    assert get(b+4)==(case=='success') and get(b+12)==(case in ('busy','stall'))
    if case=='success':assert get(b+8)==3777 and get(b+20)==10000
print('ARM H7800 sensor: pulse, release, conflict and timeout OK')
