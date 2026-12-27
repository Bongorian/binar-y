"""Exercise linked ARM EHCI code with a synthetic USB MIDI device, no hardware."""
import struct
import sys
from unicorn import UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from codec import fixture, load_symbols

symbols=load_symbols(sys.argv[1])
machine=symbols['m']
USB=0x80080000
def check(hs=False,rx=True,tx=True,bad='',size=64):
    c=fixture(symbols)
    cpu=c.cpu
    regs={}
    requests=[]
    configured=False
    size=512 if hs else size
    device=bytes([18,1,0,2,0,0,0,64 if hs else 8]+[0]*9+[1])
    # Include an unrelated audio bulk endpoint before the MIDI interface.
    conf=bytearray([9,2,0,0,2,4,0,128,50, 9,4,0,0,1,1,2,0,0,
                    7,5,7,2,64,0,0, 9,4,1,0,rx+tx,1,3,0,0, 7,36,1,0,1,7,0])
    for ep in ([0x83] if rx else [])+([2] if tx else []):
        conf.extend([9,5,ep,2,size&255,size>>8,0,0,0,5,37,1,1,1])
    conf[2]=len(conf)
    if bad=='length': conf[25]=0
    if bad=='class': conf[31]=2
    if bad=='size': conf[45:47]=bytes([0,8])
    if bad=='long': conf[3]=5
    def get(addr):
        return int.from_bytes(cpu.mem_read(addr,4),'little')
    def put(addr,v):
        cpu.mem_write(addr,struct.pack('<I',v))
    def descriptor(addr):
        assert not addr%32
        return struct.unpack('<8I',cpu.mem_read(addr,32))
    def complete(td,data=None):
        nxt,alt,token,p,*_=descriptor(td)
        assert token&128
        n=(token>>16)&32767
        if data is not None:
            assert len(data)<=n
            cpu.mem_write(p,bytes(data))
            n-=len(data)
        else: n=0
        put(td+8,(token&0x8000ff7f)|(n<<16))
    def control(h):
        nonlocal configured
        assert not h%64 and get(h)==h|2
        ch=get(h+4)
        assert (ch>>12)&3==(2 if hs else 0) and (ch>>14)&3==3
        assert (ch&127)==(1 if len(requests)>1 else 0)
        assert bool(ch&(1<<27))!=hs
        d=get(h+16)
        nxt,alt,token,p,*_=descriptor(d)
        assert token==0x80e80
        typ,req,value,index,n=struct.unpack('<BBHHH',cpu.mem_read(p,8))
        requests.append((typ,req,value,n))
        if bad=='timeout': return
        if bad=='stall':
            put(h+24,64)
            return
        complete(d)
        if n:
            more,short,token,buf,*_=descriptor(nxt)
            assert more==short and token==0x80000d80|(n<<16)
            data=device if value==256 else conf
            complete(nxt,data[:n])
            nxt=more
        assert descriptor(nxt)[2]==(0x80000c80 if n else 0x80000d80)
        complete(nxt)
        if req==9: configured=True
    def read(uc,access,addr,n,v,user):
        put(addr,regs.get(addr-USB,0))
    def write(uc,access,addr,n,v,user):
        if not USB<=addr<USB+0x200:
            # No charger, host power GPIO or PLL retuning.
            assert addr in (0x80040004,0x8001c008,0x8007c034,0x8007c038,0x8007c000),hex(addr)
            return
        r=addr-USB
        if r==0x140:
            regs[r]=v&~2
            regs[0x144]=32768 if v&32 else 0
            if v&32 and not configured: control(regs[0x158])
        elif r==0x184:
            regs[r]=4096 if bad=='unplugged' else 4097
            if v&256: regs[r]|=4|(int(hs)<<27)
        elif r!=0x144: regs[r]=v
    cpu.hook_add(UC_HOOK_MEM_READ,read,begin=USB,end=USB+0x1ff)
    cpu.hook_add(UC_HOOK_MEM_WRITE,write,begin=0x80000000,end=0x800fffff)
    def state(): return cpu.mem_read(machine+15,1)[0]
    def poll(): return c.call('usb_midi_poll',machine)
    def key(k):
        assert not c.call('stage_input',machine,keys=1<<k)
    c.call('machine_init',machine)
    c.call('usb_midi_toggle',machine)
    assert not regs and state()==3
    c.call('usb_midi_toggle',machine)
    put(0x80040010,1<<31)
    c.call('usb_midi_toggle',machine)
    if bad:
        assert state()==3 and not regs[0x140] and not poll(),bad
        return
    assert configured and state()==2 and regs[0x1a8]==3
    assert requests==[(128,6,256,8),(0,5,1,0),(128,6,256,18),
                      (128,6,512,9),(128,6,512,len(conf)),(0,9,4,0)]
    base=regs[0x158]
    def bulk(inp,data=None):
        h=base+(64 if inp and tx else 0)
        ch=get(h+4)
        assert (ch&127)==1 and (ch>>8)&15==(3 if inp else 2)
        assert (ch>>16)&2047==size and not (ch&16384)
        assert get(h)==(base+64 if not inp and rx else base)|2
        d=get(h+16)
        nxt,alt,token,p,*_=descriptor(d)
        assert nxt==alt==1 and (token>>8)&3==inp
        n=(token>>16)&32767
        assert 0<n<=size
        result=bytes(cpu.mem_read(p,n))
        put(h+16,1)
        complete(d,data)
        return result
    if rx:
        bulk(1,bytes([11,0xb7,91,127,11,0xb0,22,127]))
        assert poll() and cpu.mem_read(machine,6)==bytes([3,4,8,0,0,128])
        bulk(1,bytes(size))
        assert not poll()
    if tx:
        # Route T1, trigger a single diagnostic key via the actual editor.
        key(36);key(11);key(24)
        c.call('edit',machine,1<<2)
        c.call('edit',machine,1<<3)
        c.call('frame',machine)
        assert not poll()
        assert bulk(0)==bytes([9,144,36,127])
        c.call('edit',machine,1<<3)
        assert not poll()
        assert bulk(0)==bytes([8,128,36,0])
        assert not poll()
        if rx:
            key(34);key(19);key(16)  # motion -> CC A -> learn
            bulk(1,bytes([11,177,85,2]))
            assert poll()
            key(2);key(24)  # set manually and exit
            c.call('edit',machine,1<<3)
            c.call('frame',machine)
            assert not poll()
            assert bulk(0)==bytes([11,176,85,64,9,144,36,127])
            c.call('edit',machine,1<<3)
            assert not poll()
            assert bulk(0)==bytes([8,128,36,0])
            assert not poll()
        c.call('midi_panic',machine)
        raw=b''
        while len(raw)<132:
            assert not poll()
            raw+=bulk(0)
        assert raw[:4]==bytes([15,252,0,0]) and raw[-4:]==bytes([11,191,123,0])
        assert not poll()
        if hs:
            c.call('midi_panic',machine)
            assert not poll()
            for _ in range(800):
                if poll(): break
            assert state()==3 and not regs[0x140]
            return
    if tx and rx:
        regs[0x184]=0
        assert poll() and state()==3 and not regs[0x140]
    else:
        c.call('usb_midi_toggle',machine)
        assert not state() and not regs[0x140]

check()
check(size=8,rx=False)
check(tx=False)
check(hs=True)
for bad in ('unplugged','stall','timeout','length','class','size','long'):
    check(bad=bad)
print('ARM USB host: FS/HS, control, OUT/IN, CC, note on/off, panic, NAK timeout, malformed descriptors and detach OK')
