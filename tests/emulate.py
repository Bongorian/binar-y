"""Smoke-test the real ARM image. GPIO, timer and LCD handshakes are synthetic."""
from pathlib import Path
from wire import Wire
from sd_model import Card
from dma_model import Dma
from codec import profile
import struct
import sys
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_R1, UC_ARM_REG_R2, UC_CPU_ARM_926

base = 0x42000000
lcd = 0x80030000
timer = 0x8001c0c0
uart = 0x80074000
pin = 0x80018000
image = Path('build/brain.zImage').read_bytes()

def surface(frame):
    # Shared black title bar. Sample the unoccupied left margin of the editor.
    p=2*854*100
    return frame[p:p+2]

def run(model, slow=False, library=False, mic=False):
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_926)
    cpu.mem_map(0x8000,0x14000)
    cpu.mem_map(base, 4<<20)  # code, BSS and sample workspace up to USB staging
    cpu.mem_map(0x80000000, 1<<20)
    dt = 0x47b65000
    cpu.mem_map(dt, 1<<20)
    cpu.mem_write(base, image)
    cpu.mem_write(dt, (Path(sys.argv[1])/f'imx28-pwsh{model}.dtb').read_bytes())
    cpu.reg_write(UC_ARM_REG_R1, 2531)
    cpu.reg_write(UC_ARM_REG_R2, dt)
    def reg(addr):
        return int.from_bytes(cpu.mem_read(addr,4),'little')
    codec=Wire()
    # Each key replaces the previous one after repainting. V starts playback.
    wide=model==5 and not slow
    strobes=[]
    if wide:
        cpu.mem_write(pin+0x150,struct.pack('<I',3<<10))
        cpu.mem_write(pin+0xb20,struct.pack('<I',1<<21))
    card=Card(cpu)
    if model==5:card.sh5_handoff()
    # U=up (copy), !=Enter, .=wait one screen for write verification
    sequence='CY^ARIEJL#A~_C>C#L^GRU#_U-?-]C%Q%X%W~K[@CRCXZ^XC~!.P@?@V><8W8KQKQ!Z]Z?A]Z#P!~%Q%R%W~V#ZRU@'
    if slow:sequence="CPV.P"
    if model==5 and not slow:
        sequence=sequence.replace("-?-","-U_-").replace("~_C","~MC").replace("#_U-","#_O-").replace("~!.P","~h!.P").replace("V#ZRU@","Vh#ZR!@")
    submitted=[]
    def phase():return len(frames)==sequence.index("V")+1
    keypad={
        4: dict(MODE=0x43,U=0x53,Y=0x14,A=0x20,E=0x12,R=0x41,J=0x34,L=0x36,I=0x16,C=0x32,P=0x26,V=0x50,W=0x11,Q=0x10),
        5: dict(MODE=0x46,U=0x33,Y=0x14,A=0x54,E=0x53,R=0x16,J=0x22,L=0x20,I=0x12,C=0x63,P=0x10,V=0x36,W=0x52,Q=0x51)
    }[model]
    keypad.update(dict(zip('<>!', (0x64,0x54,0x56) if model==4 else (0x43,0x41,0x40))))
    keypad.update(dict(zip('^~-?',(0x40,0x63,0x46,0x51) if model==4 else (0x60,0x44,0x31,0x66))))
    keypad.update(dict(zip('[]%',(0x00,0x02,0x04) if model==4 else (0x00,0x06,0x04))))
    keypad['_']=0x52 if model==4 else 0x42
    keypad.update(h=0x50,M=0x32,O=0x11)
    keypad['#']=0x66 if model==4 else 0x30  # BS, insert a linked song row
    keypad['8']=0x26 if model==4 else 0x11
    keypad['K']=0x42 if model==4 else 0x21
    keypad['G']=0x23 if model==4 else 0x24
    chord_scans=0
    if wide:
        # SH5 full matrix: visit the new origins with their physical keys.
        sequence=(
            'C>!e'           # Enter two notes and change the second pitch.
            'F*I/'           # VOICE, SHIFT+H, octave, SHIFT+UP.
            'F^U!U!dR!'      # Picker, PCM/WAVE, move the field, edit and assign a table.
            'mSCTgH!.'       # MOD, SONG, insert row, PARTS, GRID, save from HOME.
            'PV+....qFlb!'   # Output, play, volume, mute pad, live VOICE and FX.
            'l~VP'           # Pad page, back to LIVE, stop and mute.
        )
        keypad.update(e=0x53,F=0x05,I=0x12,m=0x04,S=0x03,T=0x02,g=0x06,
                      H=0x50,V=0x45,P=0x66,q=0x51,l=0x01,b=0x00,d=0x42)
        keypad.update({'+':0x64,'>':0x41})
    keypad['@']=keypad['MODE']
    keypad['X'],keypad['Z']=(0x31,0x30) if model==4 else (0x62,0x61)
    mic_words=0
    release_frame=release=0
    if mic:
        sequence='Fpp..'
        keypad['p']=0x10
    if library:
        # Model the contiguous files on the generated standard image. Only
        # SONG01 and the boot trace may change, in this private copy.
        disk=memoryview(bytearray(Path('binar-y-SD.img').read_bytes()))
        class Sectors:
            def __getitem__(self,k): return disk[512*k:512*k+512]
        card.sectors=Sectors()
        boot=card.sectors[2048]
        data=2048+int.from_bytes(boot[14:16],'little')+boot[16]*int.from_bytes(boot[36:40],'little')
        def extent(name,raw):
            # FAT32 root may span non-contiguous clusters. The binary itself
            # can contain the short name before the actual directory entry.
            fat=2048+int.from_bytes(boot[14:16],'little')
            root=int.from_bytes(boot[44:48],'little')
            seen=set()
            while 2<=root<0xffffff8 and root not in seen:
                seen.add(root)
                pos=(data+(root-2)*boot[13])*512
                entry=next((disk[j:j+32] for j in range(pos,pos+boot[13]*512,32)
                            if disk[j:j+11]==name and not disk[j+11]&0x18),None)
                if entry is not None: break
                off=fat*512+root*4
                root=int.from_bytes(disk[off:off+4],'little')&0xfffffff
            else: raise AssertionError(name)
            cluster=int.from_bytes(entry[26:28],'little')+65536*int.from_bytes(entry[20:22],'little')
            first=data+(cluster-2)*boot[13]
            assert disk[first*512:first*512+len(raw)]==raw
            return set(range(first,first+len(raw)//512))
        song=extent(b'SONG01  BIN',Path('build/BINAR-Y.BIN').read_bytes())
        trace=extent(b'TRACE   BIN',Path('build/TRACE.BIN').read_bytes())
        card.allowed=song|trace
        sequence='CPb.XvAMp!!.~' if '--resume' in sys.argv else 'Cb.XvAMp!!.'
        keypad.update(b=0x00,v=0x36,p=0x10)
        release=0
    dma=Dma(cpu)
    now, frames, log = 0xffffe000, [], bytearray()
    scans=[]
    splash=[]
    commands=[]
    pwm=0x80064000
    cpu.mem_write(pwm,struct.pack('<I',3))
    cpu.mem_write(pwm+0x10,struct.pack('<I',90<<16))
    cpu.mem_write(pwm+0x20,struct.pack('<I',0x1b01f3))
    pwm_latches=[]
    cpu.mem_write(0x80040120,struct.pack('<I',0x80000005 if model==4 else 5))
    # SH5 inherits RUN stuck high until the block is reset.
    cpu.mem_write(lcd,struct.pack('<I',0xc0000000 if model==4 else 0x50021))
    reset=[]
    def read(uc,access,a,size,value,user):
        nonlocal now, release, release_frame, chord_scans, mic_words
        if a == timer:
            delta=23 if mic else 3 if dma.run or (not library and len(frames)>=sequence.index("P")+1) else 25
            # Delay the full-screen repaint, then miss one DMA deadline
            # after LCD submission. Both faults used to hide behind HP 08.
            if slow and phase():delta=80
            if slow and len(submitted)==1:
                delta=40000
                submitted.append(now)
            dma.tick(delta)
            now=(now+delta)&0xffffffff
            uc.mem_write(a,struct.pack('<I',now))
        elif a == pin+0x930:
            uc.mem_write(a,struct.pack('<I',codec.sample()))
        elif a == pin+0x940:
            # No input before the first interactive screen.
            key=sequence[len(frames)-1] if 0<len(frames)<=len(sequence) else '.'
            # A stuck high row would suppress all dispatch without filtering.
            if model==5 and len(frames)==1 and len(scans)<12:
                scans.append(a)
                uc.mem_write(a,struct.pack('<I',0xdf))
                return
            if library and len(frames)==sequence.index('!!')+2:
                # Release ENTER for four complete matrix scans before confirming.
                release+=1
                if release<=56: key='.'
            if mic and key=='p':
                if release_frame!=len(frames):
                    release_frame,release=len(frames),0
                release+=1
                if release<=56: key='.'
            if key=='.':
                uc.mem_write(a,bytes(4))
                return
            if wide and key=='^':
                # SHIFT alone is a tap, dispatched on a stable release.
                chord_scans+=1
                switches=(0x60,) if chord_scans<112 else ()
            elif key in ('*','/'):
                chord_scans+=1
                # Deliberately press SHIFT well before H. H is also a
                # LIVE pad, so it must be admitted only as a tempo chord.
                switches=(0x60,0x23 if key=='*' else 0x33) if chord_scans>=112 else (0x60,)
            else:
                chord_scans=0
                switches=(keypad[key],)
            raw=0
            for rc in switches:
                row,col=divmod(rc,16)
                active=(reg(pin+0x740)&256 if col==6 else reg(pin+0x720)&(1<<(16+col)))
                if active: raw|=1<<(row+(row>=5))
            if not library and not mic and model==5 and len(frames)==1:raw|=0x5f  # C is on GPIO4_7
            uc.mem_write(a,struct.pack('<I',raw))
        elif a == lcd and reset:
            if submitted and (now-submitted[0])&0xffffffff<10000:return
            uc.mem_write(a,struct.pack('<I',reg(a)&~1))
        elif mic and a==0x80046010:
            uc.mem_write(a,struct.pack('<I',16))
        elif mic and a==0x80046020:
            mic_words+=1
            uc.mem_write(a,struct.pack('<I',(400+(mic_words%191)*75)<<16))
    def write(uc,access,a,size,v,user):
        if a==0x80012000 and v&(1<<29):
            assert not reg(pin+0x720)&(1<<21)
        if a == uart:
            log.append(v&255)
        elif a in (pin+0xb34,pin+0xb38):
            codec.change(v,a==pin+0xb38)
        elif a in (pin+0xb24,pin+0xb28,pin+0xb44,pin+0xb48):
            b=a&~15
            assert not reg(pin+0x720)&0x3f0000 and not reg(pin+0x740)&256
            uc.mem_write(b,struct.pack('<I',reg(b)|v if a&4 else reg(b)&~v))
        elif a in (pin+0x724,pin+0x728,pin+0x744,pin+0x748):
            if wide and (reg(pin+0xb20)&0x3f0000)!=0x3f0000 and a&4 and (v&0x3f0000 if a<pin+0x740 else v&256):
                # Only one column can source or sink current during a strobe.
                assert reg(pin+0xb20)&0x3f0000==(v if a<pin+0x740 else 0)
                assert reg(pin+0xb40)&256==(v if a>pin+0x740 else 0)
            if a<pin+0x740 and v&(1<<21):
                assert wide and card.pos==512
                uc.mem_write(pin+0x920,struct.pack('<I',v if a&4 else 0))
                if a&4:strobes.append(now)
                else:assert (now-strobes[-1])&0xffffffff>=100
            b=a&~15
            uc.mem_write(b,struct.pack('<I',reg(b)|v if a&4 else reg(b)&~v))
        elif a==pwm+0x20:
            assert v==0x1b01f3
            pwm_latches.append(reg(pwm+0x10))
        elif a==0x80004004:
            assert v==1<<13
            uc.mem_write(a-4,struct.pack('<I',v))
        elif a==lcd and v&1:
            raise AssertionError('RUN must be separate from DATA_SELECT')
        elif a in (lcd+4,lcd+8):
            old=reg(lcd)
            if a==lcd+4 and v==1<<31:
                assert reg(0x80004000)==1<<13 and not old&0xc0000000
                if model==5:assert old&1
                reset.append(now)
                uc.mem_write(lcd,struct.pack('<I',0xc0000000))
                return
            uc.mem_write(lcd,struct.pack('<I',old|v if a==lcd+4 else old&~v))
            if a!=lcd+4 or v!=1: return
            assert len(reset)==1 and reg(0x80040120)==5 and old&32
            if reg(lcd+0x30)==0x10001:
                assert reg(lcd+0x10)==3<<16
                addr=reg(lcd+0x40)
                assert addr==reg(lcd+0x50) and addr%64==0
                commands.append(reg(addr)|((old>>8)&256))
                return
            assert old==0x10020 and reg(lcd+0x10)==15<<16
            assert not pwm_latches
            assert commands==[58,341,54,289,41,42,256,256,259,342,43,256,256,257,480,44]
            assert reg(lcd+0x30)==(480<<16)|854
            fb=reg(lcd+0x40)
            assert fb==reg(lcd+0x50)
            pixels=bytes(uc.mem_read(fb,854*480*2))
            if not splash:
                splash.append((now,pixels))
                return
            if slow and phase():submitted.append(now)
            frames.append(pixels)
            if slow and len(frames)==5:
                assert not dma.run and not dma.count and codec.regs[0,0x20]==0
                assert b'DMA D4' in log and b'LCD busy' not in log,log
                assert surface(pixels)==surface(frames[0])!=surface(frames[3])
                assert pixels[-854*50*2:]!=frames[0][-854*50*2:]
                return
            if slow and len(frames)==6:
                assert dma.run and codec.regs[0,0x20]==0xca
                uc.emu_stop()
                return
            if library:
                if '--resume' in sys.argv:
                    active=len(frames) in (3,len(sequence)+1)
                    assert bool(dma.run)==active,(len(frames),dma.run,log)
                    if active: assert codec.regs[0,0x20]==0xca and codec.regs[0,0x3e]==0x6f+6*8
                else: assert not codec.trace
                if len(frames)>len(sequence): uc.emu_stop()
                return
            if mic:
                if mic_words:
                    assert mic_words==65536 and not dma.run and codec.regs[0,0x20]==0
                    expected=Path('build/mic-ready.rgb565').read_bytes()
                    for y in range(26,45):
                        area=slice(2*(y*854+246),2*(y*854+414))
                        assert pixels[area]==expected[area],y
                    uc.emu_stop()
                return
            if len(frames)<=sequence.index("P")+1:
                assert not codec.trace
            elif len(frames)<=len(sequence):
                level=9 if (len(frames)>=sequence.index("+")+2 if wide else len(frames)==sequence.index("V")+3) else 8
                assert codec.bank==0 and codec.regs[0,0x3e]==0x6f+6*level
                assert codec.regs[0,0x20]==0xca and codec.regs[0,0x26]==4
                assert codec.regs[1,0x82]==0x11 and codec.regs[2,4]==0x26
            else:
                assert codec.bank==0 and codec.regs[0,0x20]==0
                assert all(codec.regs[k]==v for k,v in profile.items())
                uc.emu_stop()
        elif a==lcd+0x180:
            raise AssertionError("PIO write during DMA boot")
        elif not mic and 0x80042000<=a<0x80044000:
            assert len(frames)>=sequence.index("P")+1
    cpu.hook_add(UC_HOOK_MEM_READ,read,begin=0x80000000,end=0x800fffff)
    cpu.hook_add(UC_HOOK_MEM_WRITE,write,begin=0x80000000,end=0x800fffff)
    cpu.emu_start(base,base+(1<<20), count=500000000)
    if mic:
        assert mic_words==65536 and len(frames)>=5,(mic_words,len(frames),log)
        print('SH5 ARM926: VOICE to SAMPLE, single-press recording, mic capture and DMA shutdown OK')
        return
    if library:
        writes=[k for k in card.writes if k not in trace]
        assert len(frames)==len(sequence)+1 and len(set(writes))==len(writes)==48
        assert set(writes)<=song
        assert card.sectors[writes[-1]+24][502:506]==b'VAMP'
        output='output restored on exit' if '--resume' in sys.argv else 'muted output preserved'
        print(f'SH5 ARM926: Brain English, SAVE AS VAMP, two ENTER presses, SONG01 only, {output} OK')
        return
    assert f'SH{model}'.encode() in log and len(frames)==len(sequence)+1 and dma.nonzero, (log,len(frames),sequence[:len(frames)],dma.nonzero)
    if slow:
        assert len(submitted)==2
        print("Slow live paint, D4 auto-stop, HP retry OK")
        return
    assert not dma.run and not dma.count and dma.sent>=80
    if model==5:
        assert len(scans)==12
        assert splash[0][1]==Path("build/boot.rgb565").read_bytes()
        assert frames[0]==Path("build/ready.rgb565").read_bytes()
    if wide:assert len(strobes)>100
    def region(f,x,y,w,h):
        return b"".join(f[2*(i*854+x):2*(i*854+x+w)] for i in range(y,y+h))
    if wide:
        bank=card.saved_header()
        assert bank[10]==126 and bank[368]==1, (bank[10],bank[368])
        assert b'bank saved' in log
        def header(frame):
            return region(frame,24,16,116,39)
        for key,fixture in [('e','grid5'),('F','voice5'),('d','wave'),('T','parts'),('l','fx')]:
            expected=Path(f'build/{fixture}.rgb565').read_bytes()
            if key=='e':
                # The GRID icon also contains the current step highlight.
                assert region(frames[sequence.index(key)+1],75,16,60,43)==region(expected,75,16,60,43)
            else:
                assert header(frames[sequence.index(key)+1])==header(expected), key
        for event in ('*','/'):
            n=sequence.index(event)
            assert header(frames[n])==header(frames[n+1])
            assert region(frames[n],550,16,110,42)!=region(frames[n+1],550,16,110,42)
        print(f'SH5 ARM926: origin navigation, isolated SHIFT chord, FORMAT 17 save, {dma.sent} DMA periods and mute OK')
        return
    card.check()
    assert b'bank saved' in log
    assert region(frames[0],24,158,91,35)!=region(frames[1],24,158,91,35)
    assert region(frames[1],96,143,9,9)!=region(frames[2],96,143,9,9)
    for i,key in enumerate(sequence[:sequence.index('~')],1):
        if key in 'AERI':
            assert region(frames[i-1],24,143,378,81)!=region(frames[i],24,143,378,81),key
    i=sequence.index(']')+1
    assert region(frames[i-1],426,19,76,32)!=region(frames[i],426,19,76,32)
    # Opening the instrument page keeps the selected track in the same badge.
    assert region(frames[i],426,19,76,32)==region(frames[i+2],426,19,76,32)
    i=sequence.index('@')+1
    assert region(frames[i-1],24,20,130,32)!=region(frames[i],24,20,130,32)
    assert region(frames[i],24,117,379,35)!=region(frames[i+1],24,117,379,35)
    i=sequence.index('^XC')+3
    assert region(frames[i-1],499,127,43,57)!=region(frames[i],499,127,43,57)
    i=sequence.index('V')+1
    assert surface(frames[i-1])!=surface(frames[i])==surface(frames[-1])
    start=sequence.index('%',i)
    end=sequence.index('~',start)
    # The instrument pages have a compact HP readout. It stays constant
    # while TOUCH, ALTER and BIT replace each other. BACK restores the stage.
    assert len({region(f,730,12,100,40) for f in frames[start+1:end+1]})==1
    assert len({region(frames[start+j],24,10,117,35) for j in (1,3,5)})==3
    hp=[region(f,730,12,100,50) for f in frames[i:start+1]+frames[end+1:sequence.index("V",i)+1]+[frames[-1]]]
    assert hp[0]==hp[2] and len(set(hp))==3
    # Q/W and the far right pad must never touch the headphone codec.
    for event,y,t in [('8',307,7),('W',307,1),('K',339,3 if model==4 else 7),('Q',307,0)]:
        n=sequence.index(event,i)+1
        x=92+91*t+12*(t//4)
        assert region(frames[n-1],x,y,34,28)!=region(frames[n],x,y,34,28),(event,model,n)
    # Capture scene Z, change selected track, recall Z with just one press.
    n=sequence.index('!Z',i)+2
    assert region(frames[n-1],92,430,86,39)!=region(frames[n],92,430,86,39)
    assert region(frames[n+1],92,430,86,39)!=region(frames[n+2],92,430,86,39)
    # FX page: send 1, its amount, time, compressor, model-specific
    # drive key, master bypass, physical V (feedback), return. None of these may touch the codec.
    n=sequence.index('?A',i)+1
    for j,(x,y,w,h) in enumerate([(124,111,34,28),(185,111,216,28),
                                  (448,111,293,60),(448,342,293,60),
                                  (72,365,34,28) if model==4 else (448,276,293,60),
                                  (457,432,228,38)]+([(448,177,293,60)] if wide else [])+[(24,432,806,38)]):
        assert region(frames[n+j],x,y,w,h)!=region(frames[n+j+1],x,y,w,h),(model,j)
    n=sequence.index('#Z')+1
    # Open the stopped picker, select S1, increment BARS and start from this row.
    assert region(frames[n-1],451,124,378,275)!=region(frames[n],451,124,378,275)
    assert region(frames[n+1],690,125,64,60)!=region(frames[n+2],690,125,64,60)
    assert surface(frames[n+2])!=surface(frames[n+3])==surface(frames[i])
    assert region(frames[n+3],20,85,160,145)!=region(frames[i],20,85,160,145)
    assert b'max_render_us=' in log
    print(f'SH{model} ARM926: relocated DTB, UART, {sequence}, LCD, GPIO I2C, {dma.sent} DMA periods, dual mono and mute OK')
if '--mic' in sys.argv:
    run(5,mic=True)
elif '--library' in sys.argv:
    run(5,library=True)
elif len(sys.argv)>2:
    run(int(sys.argv[2]))
else:
    run(5,slow=True)
    for model in (4,5):
        run(model)
