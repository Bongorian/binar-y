"""ARM bench loop with synthetic card, timer, USB jobs and GPIO levels."""
from pathlib import Path
import subprocess,sys
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE,UC_HOOK_MEM_READ,UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC,UC_ARM_REG_R0,UC_CPU_ARM_926
from sd_model import Card
syms={row[2]:int(row[0],16) for line in subprocess.check_output([sys.argv[1],'build/column.elf'],text=True).splitlines() if len(row:=line.split())==3}
def run(case):
    c=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    c.ctl_set_cpu_model(UC_CPU_ARM_926)
    for addr,size in [(0x8000,0x14000),(0x42000000,4<<20),(0x80000000,1<<20)]:c.mem_map(addr,size)
    c.mem_write(0x42000000,Path('build/column.zImage').read_bytes())
    c.mem_write(0x8000,bytes(c.mem_read(syms['fast_load'],syms['fast_end']-0x8000)))
    c.reg_write(UC_ARM_REG_SP,syms['stack_top'])
    card=Card(c)
    card.sh5_handoff()
    def put(a,v):c.mem_write(a,(v&0xffffffff).to_bytes(4,'little'))
    def get(a):return int.from_bytes(c.mem_read(a,4),'little')
    p=0x80018000
    t=0x8001c0c0
    bit=1<<21
    put(syms['model'],5)
    put(p+0x150,3<<10)
    put(p+0xb20,bit if case!='input' else 0)
    pulses=[]
    def gpio(uc,access,a,size,v,user):
        if a in (p+0x724,p+0x728):
            old=get(p+0x720)
            new=old|v if a&4 else old&~v
            put(p+0x720,new)
            if v&bit:
                assert card.pos==512
                if new&bit:pulses.append(get(t))
                else:
                    pulses[-1]=(get(t)-pulses[-1])&0xffffffff
                    if case=='loss': card.sectors[0][0]^=1
    c.hook_add(UC_HOOK_MEM_WRITE,gpio,begin=p,end=p+0xfff)
    def clock(*args):put(t,get(t)+100)
    c.hook_add(UC_HOOK_MEM_READ,clock,begin=t,end=t)
    done=[]
    def hook(cpu,a,*_):
        if a==syms['probe_poll']:
            stage=get(syms['step5'])
            if not get(syms['job']):
                if get(syms['fail5']) or stage==4:
                    done.append(stage);cpu.emu_stop();return
                put(syms['job'],21+stage)
        cpu.reg_write(UC_ARM_REG_R0,1)
        cpu.reg_write(UC_ARM_REG_PC,cpu.reg_read(UC_ARM_REG_LR))
    for name in ('boot_frame','ui_trace','ui_draw','probe_open','probe_poll'):
        c.hook_add(UC_HOOK_CODE,hook,begin=syms[name],end=syms[name])
    c.emu_start(syms['bench_run'],0,count=20000000)
    assert not card.writes and not get(p+0x720)&bit
    assert done==[dict(input=0,loss=1,good=4)[case]],done
    if case=='good':assert len(pulses)==1002 and pulses[1]>=100000 and get(syms['reads5'])==8
    else:assert len(pulses)==int(case=='loss') and get(syms['fail5'])
    print('ARM column interlock OK',case,len(pulses))
for mode in ('input','loss','good'):run(mode)
