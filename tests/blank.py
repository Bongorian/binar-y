"""Generate an empty, two-copy BINAR-Y.BIN template under build/ only."""
import struct, sys, zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from migrate16 import FACTORY_WAVES, NEW_SIDE, TRACKS

FORMAT = 17

def sector(side):
    b=bytearray(512)
    struct.pack_into('<2s6xBB', b, 0, b'BY',FORMAT,side)
    page = side % NEW_SIDE
    if page < TRACKS:
        b[4]=3|(4<<3)
        b[6]=3|(page<<4)
        b[10]=120
        b[11]=16<<3
        for i in range(8):
            struct.pack_into('<H10x16H', b, 16+i*44, (6<<2)|(2<<6), *([65535]*16))
    elif page >= 5 * TRACKS:
        shape = bytes(value & 255 for wave in FACTORY_WAVES for value in wave)
        b[16:16 + len(shape)] = shape
    struct.pack_into('<I', b, 508, zlib.crc32(b[:508]))
    return b

if __name__=='__main__':
    Path('build/BINAR-Y.BIN').write_bytes(b''.join(sector(i) for i in range(2 * NEW_SIDE)))
