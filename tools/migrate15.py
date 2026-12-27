"""Migrate a FORMAT 14 BINAR-Y.BIN work file to FORMAT 15.

Body pages are copied with only the format byte changed (14 -> 15), the
page index rewritten for the second generation, and a fresh CRC. One zero
extension page per track is appended to each generation carrying that
generation's sequence number, so generation selection is unchanged.
Extension bytes are all zero, which FORMAT 15 reads as the legacy sound:
DECAY 0 (absolute-tick curves) and COLOR 0 (no patch colour).

Usage: python3 tools/migrate15.py INPUT.bin OUTPUT.bin
The conversion is verified in memory before anything is written.
"""
from pathlib import Path
import struct, sys, zlib

OLD_PAGES, NEW_SIDE, TRACKS = 64, 40, 8
OLD_SIDE = 32


def crc(b, pos):
    struct.pack_into('<I', b, pos + 508, zlib.crc32(b[pos:pos + 508]))


def check_sector(data, pos, fmt, index):
    assert data[pos:pos + 2] == b'BY', f'sector {index}: bad magic'
    assert data[pos + 8] == fmt, f'sector {index}: format {data[pos + 8]} != {fmt}'
    assert data[pos + 9] == index, f'sector {index}: page byte {data[pos + 9]}'
    stored = struct.unpack_from('<I', data, pos + 508)[0]
    assert zlib.crc32(data[pos:pos + 508]) == stored, f'sector {index}: CRC'


def migrate(data):
    assert len(data) == OLD_PAGES * 512, 'input must be a 32768-byte FORMAT 14 file'
    for i in range(OLD_PAGES):
        check_sector(data, i * 512, 14, i)
    out = bytearray(NEW_SIDE * 2 * 512)
    for gen in range(2):
        seq = data[gen * OLD_SIDE * 512 + 12:gen * OLD_SIDE * 512 + 16]
        for j in range(OLD_SIDE):
            src = (gen * OLD_SIDE + j) * 512
            dst = (gen * NEW_SIDE + j) * 512
            out[dst:dst + 512] = data[src:src + 512]
            out[dst + 8] = 15
            out[dst + 9] = gen * NEW_SIDE + j
            crc(out, dst)
        for t in range(TRACKS):
            dst = (gen * NEW_SIDE + 4 * TRACKS + t) * 512
            out[dst:dst + 2] = b'BY'
            out[dst + 8] = 15
            out[dst + 9] = gen * NEW_SIDE + 4 * TRACKS + t
            out[dst + 12:dst + 16] = seq
            crc(out, dst)
    verify(data, bytes(out))
    return bytes(out)


def verify(old, new):
    assert len(new) == NEW_SIDE * 2 * 512
    for i in range(NEW_SIDE * 2):
        check_sector(new, i * 512, 15, i)
    for gen in range(2):
        for j in range(OLD_SIDE):
            src = (gen * OLD_SIDE + j) * 512
            dst = (gen * NEW_SIDE + j) * 512
            a, b = bytearray(old[src:src + 512]), bytearray(new[dst:dst + 512])
            # Only the format byte, the page byte and the CRC may differ.
            for off in (8, 9, 508, 509, 510, 511):
                a[off] = b[off] = 0
            assert a == b, f'generation {gen} page {j}: body changed'
        for t in range(TRACKS):
            dst = (gen * NEW_SIDE + 4 * TRACKS + t) * 512
            body = new[dst + 16:dst + 508]
            assert not any(body), f'generation {gen} ext {t}: not zero'
            assert new[dst + 12:dst + 16] == old[gen * OLD_SIDE * 512 + 12:
                                             gen * OLD_SIDE * 512 + 16], 'seq'


if __name__ == '__main__':
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    result = migrate(src.read_bytes())
    dst.write_bytes(result)
    print(f'{src} -> {dst}: FORMAT 14 -> 15, {len(result)} bytes, verified')
