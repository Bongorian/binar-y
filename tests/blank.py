"""Generate an empty, two-copy BINAR-Y.BIN template under build/ only."""
import struct, zlib
from pathlib import Path

def sector(side):
    b=bytearray(512)
    struct.pack_into('<2s6xBB', b, 0, b'BY',16,side)
    if side%48<8:
        b[4]=3|(4<<3)
        b[6]=3|((side%8)<<4)
        b[10]=120
        b[11]=16<<3
        for i in range(8):
            struct.pack_into('<HH8x16H', b, 16+i*44, (6<<2)|(2<<6), 65535, *([65535]*16))
    struct.pack_into('<I', b, 508, zlib.crc32(b[:508]))
    return b

if __name__=='__main__':
    Path('build/BINAR-Y.BIN').write_bytes(b''.join(sector(i) for i in range(96)))
