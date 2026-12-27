"""SSP1 register model with a synthetic 4 KiB-cluster FAT32 filesystem."""
from pathlib import Path
import struct, zlib
from unicorn import UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE

BASE=0x80012000
BOOT=2048
FAT=BOOT+32
ROOT=FAT+2*1024
FILE=ROOT+8

class Card:
    def __init__(self,cpu):
        self.cpu=cpu
        self.writes=[]
        self.allowed=range(FILE+48,FILE+96)
        self.sectors={i:bytearray(512) for i in (0,BOOT,FAT,FAT+1024,ROOT,FILE,FILE+1)}
        for i in (0,BOOT):
            self.sectors[i][510:]=b'\x55\xaa'
        struct.pack_into('<B3xII',self.sectors[0],450,12,BOOT,1048576)
        b=self.sectors[BOOT]
        struct.pack_into('<HBHB',b,11,512,8,32,2)
        struct.pack_into('<II4xI',b,32,1048576,1024,2)
        for i in (FAT,FAT+1024):
            struct.pack_into('<13I',self.sectors[i],8,0xfffffff,4,5,6,7,8,9,10,11,12,13,14,0xfffffff)
        struct.pack_into('<11sB14xHI',self.sectors[ROOT],0,b'BINAR-Y BIN',32,3,49152)
        template=Path('build/BINAR-Y.BIN').read_bytes()
        for i in range(96):
            self.sectors[FILE+i]=bytearray(template[i*512:(i+1)*512])
        self.put(0,0x400000)
        self.put(0x80,0x2273)
        self.put(0x100,0xa0000020)
        self.pos=512
        cpu.hook_add(UC_HOOK_MEM_READ,self.read,begin=BASE,end=BASE+0x100)
        cpu.hook_add(UC_HOOK_MEM_WRITE,self.write,begin=BASE,end=BASE+0x100)
        cpu.hook_add(UC_HOOK_MEM_WRITE,self.forbid,begin=0x80010000,end=0x80011fff)

    def sh5_handoff(self):
        # CTRL0, CTRL1 and STATUS observed before the first SD access.
        self.put(0,0x03630000)
        self.put(0x80,0x154122f3)
        self.put(0x100,0xe0140020)

    def forbid(self,*args):
        raise AssertionError("SSP0/eMMC touched")

    def get(self,off):
        return int.from_bytes(self.cpu.mem_read(BASE+off,4),'little')

    def put(self,off,v):
        self.cpu.mem_write(BASE+off,struct.pack('<I',v))

    def advance(self):
        self.pos+=4
        if self.pos==512:
            self.put(0,0x400000)
            self.put(0x100,0xa0000020)
            self.put(0xa0,0x900)

    def read(self,uc,access,a,size,value,user):
        if a==BASE+0x90:
            assert self.reading and self.pos<512 and size==4
            uc.mem_write(a,bytes(self.sectors[self.block][self.pos:self.pos+4]))
            self.advance()

    def write(self,uc,access,a,size,v,user):
        if a==BASE:
            assert self.pos==512 and self.get(0x30)==512 and self.get(0x40)==9
            assert self.get(0x80)==0x273 and self.get(0x70)==0xffff4000
            self.block=self.get(0x20)
            self.reading=bool(v&(1<<25))
            assert self.get(0x10)==(17 if self.reading else 24)
            assert v==(0x23630000 if self.reading else 0x21630000)
            if not self.reading:
                assert self.block in self.allowed
                self.writes.append(self.block)
            self.put(0x100,0xa0000005)
            self.pos=0
        elif a==BASE+0x90:
            assert not self.reading and self.pos<512 and size==4
            struct.pack_into('<I',self.sectors[self.block],self.pos,v)
            self.advance()

    def saved_header(self):
        assert self.writes==list(range(FILE+95,FILE+47,-1))
        data=self.sectors[FILE+48]
        assert zlib.crc32(data[:508])==int.from_bytes(data[508:],'little')
        assert data[8]==17
        return data

    def check(self):
        data=self.saved_header()
        assert list(data[368:374])==[2,1,4,255,4,253] and data[7]==16
        motion=self.sectors[FILE+56]
        assert motion[8]==17 and motion[16]==96 and motion[32]==65 and motion[64]==75
        assert motion[16:138]==motion[138:260]
        rhythm=self.sectors[FILE+72]
        assert rhythm[16:22]==bytes([13,13,0,0,0,1])
        assert rhythm[16:67]==rhythm[67:118]
        assert data[11]==129 and data[12]==1
        assert data[16:60]==data[60:104] and data[18:20]==bytes(2) and data[28:30]!=bytes([255,255]) and data[20]&15==1
