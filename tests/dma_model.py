"""APBX4 model for Unicorn. Follow descriptors in the ARM image, not ELF names."""
import struct
from unicorn import UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE

APBX, SAIF = 0x80024000, 0x80042000
NEXT, SEMA, DEBUG = APBX+0x2d0, APBX+0x300, APBX+0x310
CHANNEL = APBX+0x30

class Dma:
    def __init__(self,cpu):
        self.cpu=cpu
        self.run=False
        self.stall=False
        self.count=self.sent=self.time=self.phase=self.resets=0
        self.init_faults=0
        self.nonzero=False
        self.desc=0
        self.blocks={}
        self.history=[]
        self.put(APBX,0xc0000000)
        self.put(SAIF,0xc0000000)
        self.put(APBX+0x10,0xffffffff)
        self.put(APBX+0x20,0x12)  # stale ch4 flag plus unrelated ch1
        for begin,end in ((APBX,APBX+0x1fff),(SAIF,SAIF+0x1fff)):
            cpu.hook_add(UC_HOOK_MEM_WRITE,self.write,begin=begin,end=end)
        cpu.hook_add(UC_HOOK_MEM_READ,self.read,begin=SEMA,end=SEMA)

    def get(self,a):
        return int.from_bytes(self.cpu.mem_read(a,4),'little')

    def put(self,a,v):
        self.cpu.mem_write(a,struct.pack('<I',v))

    def read(self,uc,access,a,size,value,user):
        self.put(SEMA,self.count<<16)

    def write(self,uc,access,a,size,v,user):
        assert size==4 and a!=SAIF+0x20, 'CPU FIFO write in DMA mode'
        if a==NEXT:
            assert not self.count and not self.run and not self.get(APBX)&0xc0000000
            assert not self.get(CHANNEL)&16
            self.desc=v
            self.blocks={}
            self.history=[]
            for _ in range(8):
                assert v%16==0 and v not in self.blocks
                nxt,cmd,buf=struct.unpack('<III',uc.mem_read(v,12))
                assert cmd==0x02000046 and not buf%32
                self.blocks[v]=(nxt,buf)
                v=nxt
            assert v==self.desc
            bufs=sorted(buf for _,buf in self.blocks.values())
            assert all(b-a>=512 for a,b in zip(bufs,bufs[1:]))
            return
        if a==SEMA:
            assert v in (1,8) and self.count+v<=8
            if v==8:
                assert self.run and not self.count
                self.phase=0
                if self.init_faults:
                    self.init_faults-=1
                    self.put(SAIF+0x10,0x40)
            else:
                assert self.run and 0<self.count<8
            for _ in range(v):
                future=self.desc if not self.count else self.blocks[self.history[-1][0]][0]
                buf=self.blocks[future][1]
                data=bytes(uc.mem_read(buf,512))
                if v==8:
                    assert not any(data)
                self.history.append((future,data))
                self.count+=1
            return
        if a in (APBX+8,APBX+0x18,APBX+0x28,CHANNEL+4,CHANNEL+8,
                  SAIF+4,SAIF+8,SAIF+0x18):
            b=a&~15
            value=self.get(b)|v if a&4 else self.get(b)&~v
            if b==CHANNEL:
                assert not v&~0x100010
                if value&0x100000:
                    assert (self.get(DEBUG)&31)!=8
                    self.count=0
                    self.resets+=1
                    value&=~0x100000
            if b==SAIF and v==1:
                self.run=bool(value&1)
                if self.run:
                    assert value==0x801 and self.count==0
                else:
                    assert not self.count or self.get(CHANNEL)&16
            self.put(b,value)
            return
        assert a==SAIF and v==0x800, (hex(a),hex(v))

    def tick(self,delta):
        self.time+=delta
        if not self.run or self.stall or not self.count:
            return
        self.phase+=delta*44100
        while self.phase>=128000000 and self.count:
            self.phase-=128000000
            d,data=self.history.pop(0)
            assert d==self.desc
            self.desc,buf=self.blocks[d]
            assert data==bytes(self.cpu.mem_read(buf,512)), 'DMA-owned block overwritten'
            if any(data):
                assert all(left==right for left,right in struct.iter_unpack('<hh',data))
                self.nonzero=True
            self.count-=1
            self.sent+=1
