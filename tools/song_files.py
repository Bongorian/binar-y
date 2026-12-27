"""Prepare named song slots without touching the current work file."""
from pathlib import Path
import struct,zlib

def crc(b,k):
    struct.pack_into('<I',b,k+508,zlib.crc32(b[k:k+508]))

def named(data,title):
    b=bytearray(data)
    assert len(b)==49152 and b[8::512]==bytes([17])*96
    for n in range(96):
        pos=n*512
        if zlib.crc32(b[pos:pos+508])!=struct.unpack_from('<I',b,pos+508)[0]:
            raise ValueError('damaged source sector')
    for base in (0,len(b)//(2*512)):
        for j in range(2):
            k=(base+24+j)*512
            b[k+502:k+506]=title.encode('ascii').ljust(8,b'\0')[4*j:4*j+4]
            crc(b,k)
    return b

def demo_names():
    return tuple(line.split()[0] for line in Path('build/demos/index.txt').read_text().splitlines())

def files(demos=False):
    blank=Path('build/BINAR-Y.BIN').read_bytes()
    for i in range(8):
        yield f'SONG{i+1:02}.BIN',named(blank,'')
    for i,name in enumerate(demo_names()[1:]):
        yield f'DEMO{i+1:02}.BIN',named(Path('build/demos',name+'.BIN').read_bytes(),name)
    p=bytearray(2048)
    for side in range(4):
        k=512*side
        p[k:k+8]=b'BYTONE02'
        p[k+8]=side
        crc(p,k)
    yield 'PATCHES.BIN',p

if __name__=='__main__':
    root=Path('build/library')
    root.mkdir(exist_ok=True)
    for name,raw in files(True):
        (root/name).write_bytes(raw)
