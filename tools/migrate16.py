"""Migrate a FORMAT 15 BINAR-Y.BIN work file to FORMAT 16.

Body pages are copied with the format byte changed (15 -> 16) and the page
index rewritten for the wider side. Extra-model patch codes are re-encoded:
FORMAT 15 packed tone (2 bits) and octave (2 bits) separately, FORMAT 16
packs (tone-EXTRA)*3+octave into 4 bits so a fifth extra model (WAVE) fits.
One wave page per track is appended to each generation carrying that
generation's sequence number and the factory wavetable bank (FORMAT 15
songs cannot contain WAVE patches, so the factory bank is the right seed).

Usage: python3 tools/migrate16.py INPUT.bin OUTPUT.bin
The conversion is verified in memory before anything is written.
"""
from pathlib import Path
import struct, sys, zlib

OLD_PAGES, OLD_SIDE, NEW_SIDE, TRACKS = 80, 40, 48, 8
HEADER, STRIDE, SLOTS, UNLOCKED = 16, 44, 8, 0x1FFFF

FACTORY_WAVES = [
    [0,25,49,71,90,106,117,125,127,125,117,106,90,71,49,25,0,-25,-49,-71,-90,-106,-117,-125,-127,-125,-117,-106,-90,-71,-49,-25],
    [-127,-119,-111,-102,-94,-86,-78,-70,-61,-53,-45,-37,-29,-20,-12,-4,4,12,20,29,37,45,53,61,70,78,86,94,102,111,119,127],
    [100]*16 + [-100]*16,
    [-127,-111,-95,-79,-64,-48,-32,-16,0,16,32,48,64,79,95,111,127,110,93,76,59,42,25,8,-8,-25,-42,-59,-76,-93,-110,-127],
    [110]*8 + [-110]*24,
    [127,119,111,102,94,86,78,70,61,53,45,37,29,20,12,4,-4,-12,-20,-29,-37,-45,-53,-61,-70,-78,-86,-94,-102,-111,-119,-127],
    [0,45,82,106,114,108,93,73,55,42,36,34,34,32,25,14,0,-14,-25,-32,-34,-34,-36,-42,-55,-73,-93,-108,-114,-106,-82,-45],
    [-38]*4 + [-82]*4 + [-19]*4 + [46]*4 + [-108]*4 + [-102]*4 + [90]*4 + [17]*4,
]


def crc(b, pos):
    struct.pack_into('<I', b, pos + 508, zlib.crc32(b[pos:pos + 508]))


def check_sector(data, pos, fmt, index):
    assert data[pos:pos + 2] == b'BY', f'sector {index}: bad magic'
    assert data[pos + 8] == fmt, f'sector {index}: format {data[pos + 8]} != {fmt}'
    assert data[pos + 9] == index, f'sector {index}: page byte {data[pos + 9]}'
    stored = struct.unpack_from('<I', data, pos + 508)[0]
    assert zlib.crc32(data[pos:pos + 508]) == stored, f'sector {index}: CRC'


def reenc(code):
    """FORMAT 15 extra-model code -> FORMAT 16 (same patch, new packing)."""
    if code == UNLOCKED or (code & 0x18003) != 0x18003:
        return code
    tone, octave = (code >> 2) & 3, (code >> 4) & 3
    assert octave <= 2, f'extra code {code:#x}: octave tag 3 is not a valid FORMAT 15 patch'
    return (code & ~0x3C) | ((tone * 3 + octave) << 2)


def reenc_page(b):
    """Re-encode every patch code in a main (pattern) page in place."""
    for i in range(SLOTS):
        r = HEADER + STRIDE * i
        live = b[r] | (b[r + 1] << 8) | (((b[3] >> i) & 1) << 16)
        new = reenc(live)
        b[r], b[r + 1] = new & 0xFF, (new >> 8) & 0xFF
        b[3] = (b[3] & ~(1 << i)) | (((new >> 16) & 1) << i)
        banks = b[r + 2] | (b[r + 3] << 8)
        for j in range(16):
            off = r + 12 + 2 * j
            code = b[off] | (b[off + 1] << 8) | (((banks >> j) & 1) << 16)
            new = reenc(code)
            b[off], b[off + 1] = new & 0xFF, (new >> 8) & 0xFF
            banks = (banks & ~(1 << j)) | (((new >> 16) & 1) << j)
        b[r + 2], b[r + 3] = banks & 0xFF, (banks >> 8) & 0xFF


def code_offsets():
    offs = {3}
    for i in range(SLOTS):
        r = HEADER + STRIDE * i
        offs |= {r, r + 1, r + 2, r + 3}
        for j in range(16):
            offs |= {r + 12 + 2 * j, r + 13 + 2 * j}
    return offs


def migrate(data):
    assert len(data) == OLD_PAGES * 512, 'input must be a 40960-byte FORMAT 15 file'
    for i in range(OLD_PAGES):
        check_sector(data, i * 512, 15, i)
    out = bytearray(NEW_SIDE * 2 * 512)
    for gen in range(2):
        seq = data[gen * OLD_SIDE * 512 + 12:gen * OLD_SIDE * 512 + 16]
        for j in range(OLD_SIDE):
            src = (gen * OLD_SIDE + j) * 512
            dst = (gen * NEW_SIDE + j) * 512
            out[dst:dst + 512] = data[src:src + 512]
            if j < TRACKS:
                page = bytearray(out[dst:dst + 512])
                reenc_page(page)
                out[dst:dst + 512] = page
            out[dst + 8] = 16
            out[dst + 9] = gen * NEW_SIDE + j
            crc(out, dst)
        for t in range(TRACKS):
            dst = (gen * NEW_SIDE + 5 * TRACKS + t) * 512
            out[dst:dst + 2] = b'BY'
            out[dst + 8] = 16
            out[dst + 9] = gen * NEW_SIDE + 5 * TRACKS + t
            out[dst + 12:dst + 16] = seq
            flat = [v for wave in FACTORY_WAVES for v in wave]
            out[dst + 16:dst + 16 + 256] = bytes(v & 0xFF for v in flat)
            crc(out, dst)
    verify(data, bytes(out))
    return bytes(out)


def verify(old, new):
    assert len(new) == NEW_SIDE * 2 * 512
    for i in range(NEW_SIDE * 2):
        check_sector(new, i * 512, 16, i)
    masked = code_offsets() | {8, 9, 508, 509, 510, 511}
    for gen in range(2):
        for j in range(OLD_SIDE):
            src = (gen * OLD_SIDE + j) * 512
            dst = (gen * NEW_SIDE + j) * 512
            a, b = bytearray(old[src:src + 512]), bytearray(new[dst:dst + 512])
            if j < TRACKS:
                for off in masked:
                    a[off] = b[off] = 0
            else:
                for off in (8, 9, 508, 509, 510, 511):
                    a[off] = b[off] = 0
            assert a == b, f'generation {gen} page {j}: body changed'
        for t in range(TRACKS):
            dst = (gen * NEW_SIDE + 5 * TRACKS + t) * 512
            body = new[dst + 16:dst + 508]
            flat = bytes(v & 0xFF for wave in FACTORY_WAVES for v in wave)
            assert body[:256] == flat and not any(body[256:]), \
                f'generation {gen} wave {t}: not the factory bank'
            assert new[dst + 12:dst + 16] == old[gen * OLD_SIDE * 512 + 12:
                                                 gen * OLD_SIDE * 512 + 16], 'seq'


if __name__ == '__main__':
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    result = migrate(src.read_bytes())
    dst.write_bytes(result)
    print(f'{src} -> {dst}: FORMAT 15 -> 16, {len(result)} bytes, verified')
