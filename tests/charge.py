"""Exercise the compiled ARM supervisor. No attachment to a physical charger."""
import sys
import struct
from unicorn import UC_HOOK_MEM_WRITE
from codec import fixture, load_symbols
adc, pmu, buffer = 0x80050000, 0x80044000, 0x421fc000
symbols = load_symbols(sys.argv[1])

def test(kind, expected):
    c = fixture(symbols)
    def put(a, x):
        c.cpu.mem_write(a,struct.pack('<I',x))
    def get(a):
        return struct.unpack('<I',c.cpu.mem_read(a,4))[0]
    def write(uc, access, a, size, val, user):
        if pmu <= a < pmu+256:
            assert a==pmu+0x34 and val==65536
        if a&15 in (4,8):
            r=a&~15
            put(r,get(r)|val if a&4 else get(r)&~val)
        if a in (adc+0x24,adc+0x28): assert not (val&0x3ff)
        if a==adc+4 and (get(adc+0x140)>>16)&255==0x60:
            assert kind=='passive' and val==48 and get(adc+32)&0x30000000==0x30000000
            put(adc+0x90,123)
            put(adc+0xa0,234)
            put(adc+0x10,get(adc+0x10)|48)
            put(adc,get(adc)&~48)
            return
        if a==adc+4:
            assert val==48 and (get(adc+0x140)>>16)&255==0x98
            if kind=='stall': return
            put(adc+0x90,1300)
            put(adc+0xa0,2700 if kind=='hot' else 2500)
            put(adc+0x10,get(adc+0x10)|48)
            put(adc,get(adc)&~48)
    for addr,size in [(pmu,256),(adc,512)]:
        c.cpu.hook_add(UC_HOOK_MEM_WRITE,write,begin=addr,end=addr+size-1)
    put(adc+0x140,0x74321000)
    put(adc+32,0xb0008000)
    put(adc+0x130,1<<20)
    put(pmu+0xe0,(525 if kind=='high' else 480)<<16)
    put(pmu+0xc0,0x822)
    put(pmu+48,0x10408 if kind=='disabled' else 0x408)
    if kind=='reserved':put(adc+0xd0,0x10000000)
    if kind=='passive':
        put(adc+32,0x80008000)
        c.call('power_candidates',buffer)
    now=0xffff0000
    for i in range(7):
        if i==1 and kind=='disconnect': put(pmu+0xc0,0)
        if i==1 and kind in ('end','glitch'): put(pmu+0xc0,0x22)
        if i==3 and kind=='glitch': put(pmu+0xc0,0x822)
        for delta in (0,1000,2000,3000,4000,30000):
            c.call('power_poll',(now+delta)&0xffffffff)
        now+=3000000000 if kind=='timeout' else 1000000
    c.call('power_snapshot',buffer)
    v=struct.unpack('<16I',c.cpu.mem_read(buffer,64))
    assert v[9]==expected,(kind,v)
    assert get(pmu+48)==(0x408 if expected==1 else 0x10408)
    if kind=='passive':
        c.call('power_candidates',buffer)
        assert get(buffer+4)==1 and get(buffer+8)==(234<<16)|123
        assert get(adc+32)==0x80008000 and get(adc+0x140)==0x74321000
        return
    assert get(adc+0x140)==0x74321000 and get(adc+32)==0xb0008000
    if kind=='glitch':assert v[10]==30450 and v[12]==7
for name,code in [('passive',1),('disabled',0),('glitch',1),('end',3),('disconnect',4),('hot',5),
                  ('reserved',6),('stall',6),('timeout',7),('high',8)]:
    test(name,code)
print('ARM power: temperature, ADC ownership, timer wrap, stop-only and charge limits OK')
