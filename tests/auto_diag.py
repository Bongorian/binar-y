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

def run(model):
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
    wide=model==5
    strobes=[]
    if wide:
        cpu.mem_write(pin+0x150,struct.pack('<I',3<<10))
        cpu.mem_write(pin+0xb20,struct.pack('<I',1<<21))
    card=Card(cpu)
    # U=up (copy), !=Enter, .=wait one screen for write verification
    if model==5:card.sh5_handoff()
    from trace import create,decode
    disk=memoryview(bytearray(Path('binar-y-DEMO.img').read_bytes()))
    start=disk.obj.index(create())
    assert start%512==0
    disk[start:start+16384]=create(True)
    card.allowed=range(start//512,start//512+32)
    class Sectors:
        def __getitem__(self,k):return disk[512*k:512*k+512]
    card.sectors=Sectors()
    dma=Dma(cpu)
    now, frames, log = 0xffffe000, [], bytearray()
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
        nonlocal now
        if a == timer:
            delta=40 if dma.run else 100
            dma.tick(delta)
            now=(now+delta)&0xffffffff
            uc.mem_write(a,struct.pack('<I',now))
        elif a == pin+0x930:
            uc.mem_write(a,struct.pack('<I',codec.sample()))
        elif a == pin+0x940:
            uc.mem_write(a,bytes(4))
        elif a == lcd and reset:
            uc.mem_write(a,struct.pack('<I',reg(a)&~1))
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
            frames.append(now)
            if len(card.writes)>=8:
                uc.emu_stop()
        elif a==0x80012000 and v&(1<<29):
            assert not dma.run, "SD access during DMA"
    cpu.hook_add(UC_HOOK_MEM_READ,read,begin=0x80000000,end=0x800fffff)
    cpu.hook_add(UC_HOOK_MEM_WRITE,write,begin=0x80000000,end=0x800fffff)
    cpu.emu_start(base,base+(1<<20), count=500000000)
    rows=decode(disk[start:start+16384])
    print([(r['event'],r['dma_fault'] if 'dma_fault' in r else '-') for r in rows],flush=True)
    assert [r['event'] for r in rows]==['ARM','BOOT','MUTE_START','MUTE_END','HP_INIT','HP_READY','PLAY_START','PLAY_END','DONE'],rows
    assert not dma.run and dma.nonzero and rows[-2]['pcm_peak']>0
    assert rows[-2]['pcm_peak']<=16384 and rows[-2]['pcm_peak']%16==0
    assert rows[-2]['codec']=='CA046F00' and rows[-2]['low_water']>0
    assert rows[-2]['scan_count']>0 and rows[-2]['frame_gap']>0
    assert rows[-2]['scans5']>0 and rows[-2]['fault5']==0
    assert rows[-2]['retries']==0 and rows[-2]['start_status']==0
    assert all(v==0x6f for b,r,v in codec.trace if b==0 and r==0x3e)
    assert not codec.regs[0,0x20]
    print('ARM trace automation, SD bounds and digital mute OK')
run(5)
