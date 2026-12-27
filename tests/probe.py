"""Polled i.MX28 EP0 model and bounded diagnostic control transfers."""
import struct
import sys
from unicorn import UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from codec import load_symbols, fixture
import perf

development='--trial' in sys.argv
payload=b''
if development:
    import codec,subprocess
    from pathlib import Path
    codec.image=Path('build/trial.zImage').read_bytes()
    lines=subprocess.check_output([sys.argv[1],'build/trial.elf'],text=True).splitlines()
    symbols={s[2]:int(s[0],16) for line in lines if len(s:=line.split())==3}
else:
    symbols=load_symbols(sys.argv[1])
USB=0x80080000
c=fixture(symbols)
cpu=c.cpu
regs={}
result=None

def get(a):
    return int.from_bytes(cpu.mem_read(a,4),'little')

def put(a,v):
    cpu.mem_write(a,struct.pack('<I',v))

def read(uc,access,a,n,v,user):
    put(a,regs.get(a-USB,0))

def write(uc,access,a,n,v,user):
    global result
    off=a-USB
    if off in (0x144,0x1ac,0x1bc):
        regs[off]=regs.get(off,0)&~v
    elif off==0x140:
        regs[off]=v&~2
    elif off==0x184:
        assert v==1<<24  # no host port power
    elif off==0x1b4:
        regs[0x1b8]=0
    elif off==0x1b0:
        assert v in (0x10000,0x10001) or (development and v==1)
        base=regs[0x158]
        assert not base%2048
        for direction in (0,1):
            if not (v & 1<<(16*direction)): continue
            head=base+direction*64
            assert get(head)==(64<<16)|(1<<29)|((1-direction)<<15)
            ptr=get(head+8)
            assert ptr%32==0 and get(ptr)==1 and get(head+12)==0
            token=get(ptr+4)
            assert token&65535==0x8080
            count=token>>16
            if direction:
                assert count<=512
                result=bytes(cpu.mem_read(get(ptr+8),count))
            else:
                if count:
                    assert development and count==len(payload)==512
                    cpu.mem_write(get(ptr+8),payload)
            put(ptr+4,0)
        regs[0x1bc]=v
    else:
        regs[off]=v

cpu.hook_add(UC_HOOK_MEM_READ,read,begin=USB,end=USB+0x1ff)
cpu.hook_add(UC_HOOK_MEM_WRITE,write,begin=USB,end=USB+0x1ff)

def request(t,req,value=0,n=0,index=0):
    global result
    result=None
    cpu.mem_write(regs[0x158]+40,struct.pack('<BBHHH',t,req,value,index,n))
    regs[0x1ac]=1
    for _ in range(3):
        c.call('probe_poll',limit=40000000 if req==0x61 else 2000000)
        if result is not None: break
    assert (result is None)==bool(regs.get(0x1c0,0)&0x10001)
    return result

def key(k):
    assert c.call('perf_key',1<<k,0,limit=12000000)==1

m=symbols['m']
c.call('machine_init',m)
put(symbols['model'],5)
put(0x80040010,1<<31)
cpu.mem_write(m+15,b'\x02')
key(30)
key(1)
key(3)
assert not regs and not c.dma.run  # MIDI host blocks both
cpu.mem_write(m+15,b'\0')
original=bytes(cpu.mem_read(m,90000))
key(1)
assert regs[0x1a8]==10 and regs[0x140]==1
regs[0x144]=64
c.call('probe_poll')
assert request(128,6,256,8)==bytes([18,1,0,2,0,0,0,64])
assert request(0,5,17)==b'' and regs[0x154]==35<<24
assert request(128,6,256,18)[8:12]==bytes.fromhex('09120200')
assert request(128,6,769,255,0x409)[2:].decode('utf-16le')=='binar-y PERF'
assert request(128,6,512,255)[8]==250
assert request(128,6,512,255)[13:16]==bytes([0,255,0])
assert request(192,80,0,64) is None
assert request(0,9,1)==b'' and request(128,8,0,1)==b'\1'
assert request(64,81,0,512) is None
assert request(192,81,0,512) is None
regs[0x1b8]=1
assert request(128,0,0,2)==b'\1\0'
perf.packet=lambda dev,req,value,n:request(192,req,value,n)
if development:
    import diagnose,trial,zlib
    from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_PC
    cpu.mem_map(0x42400000,524288)
    put(symbols['sound'],0)
    assert diagnose.status(None)['phase']=='DONE'
    trial.packet=perf.packet
    def tx(dev,req,value=0,body=b''):
        global payload
        payload=body
        assert request(64,req,value&65535,len(body),value>>16)==b''
    trial.transmit=tx
    image=codec.image
    payload=bytes(512)
    assert request(64,0x60,0,512) is None
    assert request(64,0x60,1024,512) is None
    assert request(64,0x60,1,512) is None
    tx(None,0x60,0,image[:512])
    assert request(64,0x54,1) is None
    assert request(64,0x61) is None
    assert request(192,0x63,1,512) is None
    regs[0x144]=64
    c.call('probe_poll')
    assert request(0,9,1)==b''
    assert request(192,0x63,0,512) is None
    small=bytearray(image[:1024])
    struct.pack_into('<I',small,44,0x42000400)
    tx(None,0x60,0,bytes(small[:512]))
    tx(None,0x60,1,bytes(small[512:]))
    assert request(64,0x61,0) is None
    assert trial.upload(None,image)==zlib.crc32(image)
    assert request(64,0x60,0,512) is None
    assert bytes(cpu.mem_read(0x42000000,len(image)))==image
    assert 0x8000<=symbols['trial_jump']<0x1c000
    cpu.mem_write(0x42000000,bytes(len(image)))
    cpu.reg_write(UC_ARM_REG_R0,len(image))
    cpu.reg_write(UC_ARM_REG_R1,0x47b65000)
    cpu.reg_write(UC_ARM_REG_R2,0x4259570e)
    cpu.emu_start(symbols['trial_jump'],0x42000000,count=500000)
    assert cpu.reg_read(UC_ARM_REG_R1)==0x4259570e
    assert cpu.reg_read(UC_ARM_REG_PC)==0x42000000
    assert cpu.reg_read(UC_ARM_REG_R2)==0x47b65000 and cpu.reg_read(UC_ARM_REG_R0)==0
    assert bytes(cpu.mem_read(0x42000000,len(image)))==image
    print('RAM trial model: bounded OUT, reset/abort, invalid header and CRC, full readback and OCRAM handoff OK')
    sys.exit(0)
assert request(64,0x60,0,512) is None
assert request(192,0x62,0,64) is None
key(3)
c.check_hp(0)
for _ in range(240): c.call('service')
v,_,_=perf.status(None)
assert v[2:6]==(5,1,1,0) and v[6]>8 and v[12]==1 and not v[9]
assert request(192,81,0,512) is None
key(10)
key(1)
c.check_hp(0)
key(3)
c.check_off()
r=perf.decode(perf.download(None))
assert r['mode']=='BENCH' and r['state']=='STOP' and r['summary']['count']>=v[6]
assert request(192,81,128,512) is None
assert request(192,81,0,513) is None
key(18) # left wraps BENCH -> CLOCK
key(3)
c.check_hp(0)
key(10)
c.check_hp(1)
for _ in range(90): c.call('service')
assert perf.status(None)[0][3:5]==(3,1)
key(3)
c.check_off()
assert perf.decode(perf.download(None))['mode']=='CLOCK'
key(24)
assert regs[0x140]==0 and bytes(cpu.mem_read(m,90000))==original
print('ARM PERF: MIDI exclusion, HP00, EP0 reset/SETUP, USB live counters, full dump, CLOCK and score isolation OK')
# Failure to identify the codec before any rendered block must still be
# exportable. Scratch PCM must be restored even on this early exit.
c.regs[0,0x60]=0
cpu.mem_write(symbols['pcm_data'],b'ABCD')
key(30)
key(3)
assert not c.dma.run and cpu.mem_read(symbols['pcm_data'],4)==b'ABCD'
assert get(symbols['perf_payload']+16)==4 and get(symbols['perf_payload']+24)==7
key(1)
assert request(0,9,1)==b''
r=perf.decode(perf.download(None))
assert r['state']=='ERROR' and r['fault']==7 and not r['summary']['count']
key(24)
print('ARM PERF: early CODEC fault, kit restore and empty report readback OK')

# Unarmed sessions may not initiate tests. Only the fixed commands
# are accepted while configured, with no OUT payload.
key(30)
key(1)
assert request(0,9,1)==b''
assert request(64,0x54,1) is None
assert request(192,0x52,0,64) is None
put(symbols['automatic'],5)
put(symbols['trace_enabled'],1)
put(symbols['trace_ok'],1)
import diagnose
diagnose.packet=perf.packet
assert diagnose.status(None)['phase']=='DONE'
# The PERF payload download must also work in an AUTO (diagnostic)
# session, not only in a PERF-page session: this is the session type
# that failed with a broken pipe on real hardware.
r=perf.decode(perf.download(None))
assert r['state']=='ERROR' and r['fault']==7
print('AUTO session PERF download OK')
put(0x800440c0,0x820)
assert request(192,0x56,0,64)[:4]==b"BPW1"
assert request(192,0x56,0,64)[8:12]==bytes.fromhex("20080000")
assert request(192,0x56,1,64) is None
import keyscan, power
keyscan.packet=power.packet=perf.packet
assert power.snapshot(None)["chrgsts"]
assert power.snapshot(None)["samples"]==0
assert power.details(None)["width"]==0
assert power.eco(None)["rests"]==0
assert request(192,0x5b,1,64) is None
assert request(192,0x5b,0,63) is None
assert power.candidates(None)["adc6"] is None
assert request(192,0x59,1,64) is None
assert request(192,0x59,0,63) is None
assert request(192,0x58,0,63) is None
assert next(keyscan.scan(None))["seq"]==0
assert len(request(192,0x52,3,64))==64
assert request(192,0x52,6,64) is None
assert request(192,0x53,31,512)==bytes(512)
assert request(192,0x53,32,512) is None
assert request(64,0x54,12) is None
assert request(64,0x54,4,1) is None
assert request(64,0x54,4)==b'' and get(symbols['queued_test'])==4
assert request(64,0x54,2) is None
assert request(64,0x54,5)==b'' and get(symbols['queued_test'])==5
print('USB diagnostic gate, status, bounded log, command and stop OK')
