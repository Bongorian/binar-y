"""Run the ARM codec routines against a banked BU26154 register model."""
from pathlib import Path
from dma_model import APBX, DEBUG, SAIF, Dma
import struct
import subprocess
import sys
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_MEM_READ
from unicorn.arm_const import (UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC,
                               UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_CPU_ARM_926)

SPK, HP = 1, 2
base = 0x42000000
timer = 0x8001c0c0
image = Path('build/brain.zImage').read_bytes()
profile = {(1,0x20):3, (1,0x82):0x21, (2,4):0x22, (2,0x20):7}

def load_symbols(nm):
    lines = subprocess.check_output([nm,'build/brain.elf'],text=True).splitlines()
    return {s[2]:int(s[0],16) for line in lines if len(s:=line.split())==3}

class Codec:
    def __init__(self, cpu, symbols, fail=0, ready=True, pcm=0x80):
        self.cpu, self.symbols = cpu, symbols
        self.bank, self.fail, self.ldo = 0, fail, None
        self.trace = []
        self.regs = {**profile,(0,0x60):pcm,(0,0x26):0x17}
        cpu.mem_write(0x80018930, struct.pack('<I',3<<24))
        self.dma=Dma(cpu)
        self.dma.stall=not ready
        for name in ('rd','wr'):
            cpu.hook_add(UC_HOOK_CODE,self.bus,begin=symbols[name],end=symbols[name])

    def bus(self,uc,a,size,user):
        r = uc.reg_read(UC_ARM_REG_R0)
        if a == self.symbols['rd']:
            rc = self.bank if r==0x1c else self.regs.get((self.bank,r),0)
        else:
            v = uc.reg_read(UC_ARM_REG_R1)
            self.trace.append((self.bank,r,v))
            rc = int(len(self.trace)!=self.fail)
            if rc and r==0x1c:
                self.bank=v
            elif rc:
                if self.bank==0:
                    if r==0x3e:
                        assert 0x6f<=v<=0xfe
                    if r==0x26 and v&2:
                        assert not self.regs.get((0,0x20),0)&0xc0
                    if r==0x20:
                        t = int.from_bytes(uc.mem_read(timer,4),'little')
                        if v&0xc0:
                            assert not self.regs[0,0x26]&2
                            assert self.ldo is not None and (t-self.ldo)%2**32>=1000
                            assert self.regs[0,0x68]&16
                        if not v&8:
                            assert not self.regs.get((0,0x20),0)&0xc0
                            self.ldo=None
                        elif self.ldo is None:
                            self.ldo=t
                self.regs[self.bank,r]=v
        uc.reg_write(UC_ARM_REG_R0,rc)
        uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR))

    def call(self,name,arg=0,arg1=0,keys=0,limit=2000000):
        # The harness stack must sit where the real stack does: BSS grew
        # past the old fixed top (FORMAT 15), so derive it from the ELF.
        end=self.symbols['stack_top']
        uc=self.cpu
        uc.reg_write(UC_ARM_REG_R0,arg)
        uc.reg_write(UC_ARM_REG_R1,arg1)
        uc.reg_write(UC_ARM_REG_R2,keys&0xffffffff)
        uc.reg_write(UC_ARM_REG_R3,keys>>32)
        uc.reg_write(UC_ARM_REG_LR,end)
        uc.reg_write(UC_ARM_REG_SP,end-16)
        uc.emu_start(self.symbols[name],end,count=limit)
        assert uc.reg_read(UC_ARM_REG_PC)==end
        return uc.reg_read(UC_ARM_REG_R0)

    def check_off(self):
        assert not self.dma.run and not self.dma.count
        assert self.bank==0 and not self.regs[0,0x26]&2
        assert self.regs[0,0x20]==0 and self.regs[0,0x12]==0
        assert self.regs[0,0x68]&16
        assert all(self.regs[k]==v for k,v in profile.items())

    def check_hp(self,level=8):
        assert self.bank==0 and self.regs[0,0x26]==4 and self.regs[0,0x20]==0xca
        assert self.regs[1,0x82]==0x11 and self.regs[1,0x20]==0
        assert self.regs[2,4]==0x26 and self.regs[2,0x20]==4
        assert self.regs[0,0x3e]==min(0xfe,0x6f+6*level) and self.regs[0,0x68]==0

def fixture(symbols,**kwargs):
    cpu=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_926)
    cpu.mem_map(0x8000,0x14000)
    cpu.mem_map(base, 4<<20)  # code, BSS and sample workspace up to USB staging
    cpu.mem_map(0x80000000,1<<20)
    cpu.mem_write(base,image)
    # Function fixtures enter below _start, so perform its code copy.
    offset=symbols['fast_load']-base
    size=symbols['fast_end']-symbols['fast_start']
    cpu.mem_write(symbols['fast_start'],image[offset:offset+size])
    now=0
    c=Codec(cpu,symbols,**kwargs)
    def read(uc,access,a,size,value,user):
        nonlocal now
        delta = 23 if getattr(c,"receiving",False) else 150
        now+=delta
        c.dma.tick(delta)
        uc.mem_write(timer,struct.pack('<I',now))
    cpu.hook_add(UC_HOOK_MEM_READ,read,begin=timer,end=timer)
    return c

def test_capture(symbols):
    for expected in (3, 4, 8):
        c=fixture(symbols)
        count=0
        def rx(uc,access,a,size,value,user):
            nonlocal count
            if a==0x80046010:
                val=0 if expected==3 else 16
            else:
                c.receiving=True
                count+=1
                val=(500+(count%96 if expected==4 else 0))<<16
            uc.mem_write(a,struct.pack('<I',val))
        c.cpu.hook_add(UC_HOOK_MEM_READ,rx,begin=0x80046010,end=0x80046020)
        result=c.call('mic_capture',limit=16000000)
        assert result==expected,(result,expected,count,c.trace[-14:])
        if expected==4:
            take=struct.unpack('<32768h',c.cpu.mem_read(symbols['take_pcm'],65536))
            assert min(take)<0<max(take) and abs(sum(take))<len(take)
        c.check_off()
    print("ARM microphone model: FIFO timeout, AC channel, DC rejection and shutdown OK")

def test(symbols):
    for route in (SPK,HP):
        good=fixture(symbols)
        assert good.call('audio_start',route)
        n=len(good.trace)
        if route==HP:
            good.check_hp()
            assert all(not v&2 for bank,r,v in good.trace if bank==0 and r==0x26)
        else:
            assert good.regs[0,0x26]==0x17 and good.regs[0,0x20]==10
            assert good.regs[1,0x84]==5 and good.regs[0,0x3e]==0xd3
        assert good.call('audio_stop')
        good.check_off()
        for i in range(1,len(good.trace)+1):
            bad=fixture(symbols,fail=i)
            assert bad.call('audio_start',route)==int(i>n)
            if i>n:
                assert bad.call('audio_stop')
            bad.check_off()
        absent=fixture(symbols,pcm=0xff)
        assert not absent.call('audio_start',route) and not absent.trace
        stalled=fixture(symbols,ready=False)
        assert not stalled.call('audio_start',route)
        stalled.check_off()
        print(f'ARM route {route}: {n} startup and {len(good.trace)-n} shutdown write failures OK')
    c=fixture(symbols,pcm=0xc0)
    assert c.call('audio_start',HP)
    for level in range(25):
        assert c.call('hp_volume',level)
        c.check_hp(level)
    assert not c.call('hp_volume',25)
    c.check_hp(24)
    assert c.call('audio_start',SPK)
    assert c.regs[1,0x82]==0x11 and c.regs[2,0x20]==4 and c.regs[0,0x3a]==7
    assert not c.call('hp_volume',8) and c.regs[0,0x3e]==0xd3
    for level in list(range(19))+list(range(18,-1,-1)):
        before=len(c.trace)
        assert c.call('speaker_volume',level)
        assert c.regs[0,0x3e]==(254 if level>=16 else 246+4*(level-14) if level>=14 else 103+6*(level+10) if level else 111)
        assert c.regs[1,0x84]==5 and c.regs[0,0x3a]==7+max(0,level-16)
        if level>16:assert all(r==0x3a for bank,r,v in c.trace[before:])
    assert not c.call('speaker_volume',19)
    assert c.call('audio_start',HP)
    c.check_hp()
    c.fail=len(c.trace)+1
    assert not c.call('hp_volume',10)
    c.check_off()
    print('ARM headphone levels 00..24, HP/SPK/HP, volume error and CE profile restore OK')

def test_dma(symbols):
    def fault(c):
        return c.dma.get(symbols['tx_stats'])
    for failures in (1,2,3):
        c=fixture(symbols)
        c.dma.init_faults=failures
        assert c.call("audio_start",HP)==int(failures<3)
        assert c.dma.resets==min(failures+1,3)
        if failures<3: assert c.call("audio_stop")
        else: assert fault(c)==3
        c.check_off()
    # If the inherited channel is stuck in READ_FLUSH, no channel reset.
    stuck=fixture(symbols)
    stuck.dma.put(DEBUG,8)
    assert not stuck.call('audio_start',HP) and fault(stuck)==1
    assert stuck.dma.resets==0
    stuck.check_off()
    for number in (2,3,4,5,6):
        c=fixture(symbols)
        assert c.call('audio_start',HP)
        assert c.dma.sent>=68 and c.dma.get(APBX+0x20)==2
        assert c.dma.get(APBX+0x10)==0xffefffef
        if number==2:
            c.dma.put(APBX+0x20,0x100012)
        if number==3:
            c.dma.put(SAIF+0x10,0x40)
        if number==4:
            c.dma.tick(40000)
        if number==5:
            c.dma.stall=True
            for _ in range(760):
                if not c.call('dma_service'):
                    break
        if number==6:
            c.dma.stall=True
            assert not c.call('audio_stop')
        else:
            # A fault while changing gain must shut down both the amp and DMA.
            assert not c.call('hp_volume',9)
        assert fault(c)==number, (number,fault(c))
        c.check_off()
        c.dma.stall=False
        assert c.call('audio_start',HP) and not fault(c)
        assert c.call('audio_stop')
        c.check_off()
    print('ARM DMA D1..D6: READ_FLUSH, bus, FIFO, starvation, stall, drain and restart OK')

def test_synth(symbols):
    # Count executed ARM instructions in one active refill, not CPU cycles.
    cases=[(1,2,False),(4,2,False)]+[(8,t,False) for t in range(17)]
    cases.extend((8,t,mode) for t in (2,12,16) for mode in ("dry","FX","MOD+FX"))
    cases.append((8,2,"RATCHET+MOD+FX"))
    cases.extend((8,2,name) for name in ("MORPH","FILTER","REVERSE","DUAL"))
    bottom,top=symbols['audio_stack_bottom'],symbols['audio_stack_top']
    assert symbols['fast_end']<=bottom<top<=0x1c000 and not (top&7)
    high_water=0
    for tracks,tone,fx in cases:
        c=fixture(symbols)
        machine=symbols['m']
        c.cpu.mem_write(bottom,b'\xa5'*(top-bottom))
        if tone==16:
            # Fixed data words in simulated RAM only. Use a fractional source
            # position so the benchmark includes both reads and interpolation.
            c.cpu.mem_write(symbols['pcm_length'],struct.pack('<I',256))
            c.cpu.mem_write(symbols['pcm_data'],bytes(range(256))*2)
        c.call('machine_init',machine)
        if fx in ("FX","MOD+FX","RATCHET+MOD+FX"):
            # Effects is the first member of Machine. All eight sends full.
            assert c.cpu.mem_read(machine,6)==bytes([3,4,0,0,0,0])
            c.cpu.mem_write(machine,bytes([1,7,4,5,0,255]+[8]*8))
        c.call('edit',machine,1<<3)  # Start with all tracks empty.
        for track in range(tracks):
            if track:
                c.call('edit',machine,1<<28)
            for _ in range(tone):
                c.call('edit',machine,1<<11)
            c.call('edit',machine,1<<2)
            if tone==16:
                c.call('edit',machine,1<<2)
            if fx:
                c.call('edit',machine,1<<1)
                c.call('edit',machine,1<<2)
                if tone==16:
                    c.call('edit',machine,1<<2)
                c.call('edit',machine,1)
            for _ in range(15):
                c.call('edit',machine,(1<<13)|(1<<14))
            if fx in ("MOD+FX","RATCHET+MOD+FX"):
                # Enter studio, MOTION, MOD. Two cells of LFO depth, then
                # RATE x8 and HEAT 8. Restore the initial editor on exit.
                c.call('edit',machine,1<<24)
                burst=(1,)+(15,)*7+(0,) if fx=="RATCHET+MOD+FX" else ()
                for key in (34,11,19,19,2,1,2,0,19,19,19,2,19,2,11,11)+burst+(11,24):
                    c.call('stage_input',machine,keys=1<<key)
        assert c.call('dma_start')
        if fx:
            # Refill 45 includes the first audible echo and fresh voices.
            # Refill 49 also crosses an eight-way subdivision on all lanes.
            for _ in range(48 if fx=="RATCHET+MOD+FX" else 44):
                c.dma.tick((128000000-c.dma.phase+44099)//44100)
                assert c.call('dma_service',machine)
        if fx in ("MORPH","FILTER","REVERSE","DUAL"):
            def pad(key):
                assert c.call("instrument_key",machine,keys=1<<key)
            pad(29)  # My dictionary
            if fx=="REVERSE":
                pad(29)
                for j in range(8):
                    c.dma.tick((128000000-c.dma.phase+44099)//44100)
                    assert c.call("dma_service",machine)
                pad(16) # I
            else:
                pad(2)  # all
                if fx=="DUAL": pad(23)
                if fx=="FILTER": pad(4)  # SH5 D
                c.call("instrument_touch",machine,110 if fx=="MORPH" else 192,keys=(1<<32)|96)
        c.dma.tick((128000000-c.dma.phase+44099)//44100)
        assert c.dma.count==7
        instructions=0
        def count(uc,addr,size,user):
            nonlocal instructions
            instructions+=1
        h=c.cpu.hook_add(UC_HOOK_CODE,count)
        assert c.call('dma_service',machine)
        c.cpu.hook_del(h)
        assert c.cpu.reg_read(UC_ARM_REG_SP)==c.symbols['stack_top']-16
        used=len(bytes(c.cpu.mem_read(bottom,top-bottom)).lstrip(b'\xa5'))
        assert 0<used<top-bottom-1024
        high_water=max(high_water,used)
        assert c.dma.count==8
        samples=[a for a,b in struct.iter_unpack('<hh',c.dma.history[-1][1]) if a==b]
        assert len(samples)==128 and any(samples) and max(map(abs,samples))<=1024
        print(f'ARM {tracks} tracks, tone {tone+1}{" "+fx if fx else ""}: {instructions} instructions/128 frames')
        assert c.call('dma_stop')

    print('ARM DMA audio stack watermark',high_water,'of',top-bottom)

if __name__=='__main__':
    symbols=load_symbols(sys.argv[1])
    test(symbols)
    test_capture(symbols)
    test_dma(symbols)
    test_synth(symbols)
