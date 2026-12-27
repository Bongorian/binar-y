# Model each closed contact as joining its row to a shared column.
# Count drive conflicts; no assumptions about voltages during contention.
from codec import fixture,load_symbols
from sd_model import Card
from unicorn import UC_HOOK_MEM_READ,UC_HOOK_MEM_WRITE
import sys
c=fixture(load_symbols(sys.argv[1]))
cpu=c.cpu
Card(cpu).sh5_handoff()
p=0x80018000
def put(a,v):cpu.mem_write(p+a,v.to_bytes(4,'little'))
def get(a):return int.from_bytes(cpu.mem_read(p+a,4),'little')
put(0x150,3<<10)
put(0xb20,0x3f0000)
put(0xb40,256)
def gpio(uc,access,a,size,v,user):
 off=a-p
 if off in [0x724,0x728,0x744,0x748,0xb24,0xb28,0xb44,0xb48]:
  put(off&~15,(get(off&~15)|v) if off&4 else get(off&~15)&~v)
 if off==0x920:put(off,get(0x720))
 if off==0x940:
  driven=(get(0xb20)>>16)|((get(0xb40)&256)>>2)
  high=(get(0x720)>>16)|((get(0x740)&256)>>2)
  assert driven.bit_count()==1 and high in (0,driven)
  put(off,0xdf & ~sum(1<<r for r,cols in rows.items() if cols&driven and not high))
cpu.hook_add(UC_HOOK_MEM_WRITE,gpio,begin=p,end=p+4095)
cpu.hook_add(UC_HOOK_MEM_READ,gpio,begin=p,end=p+4095)
buf=0x421ff000
for chord,rows in [('QWE',{6:14}),('ASD',{6:48,2:64}),('TF',{1:32,2:32})]:
 assert c.call('sd_matrix_scan',buf,buf+16)
 cols=list(cpu.mem_read(buf,7))
 assert cols==[sum(1<<r for r,mask in rows.items() if mask>>i&1) for i in range(7)]
 assert get(0xb20)==0x3f0000 and get(0xb40)==256
 print(chord,cols,'v20 conflicted rows',sum(m.bit_count()>1 for m in rows.values()),'v22 0')
