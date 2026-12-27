"""Prepare a microphone bank or exchange its takes with standard WAV files."""
import argparse
from pathlib import Path
import struct
import wave
import zlib

from kit import POINTS, SLOTS, convert

SECTOR = 512
SIDE = SECTOR + 2 * POINTS
MAGIC = b'BYMIC01!'
TAKE_MAGIC = b'BYTAKE1!'
TAKE_SLOTS = 24


def bank(folder=None, archive=False):
    slots, magic = (TAKE_SLOTS, TAKE_MAGIC) if archive else (SLOTS, MAGIC)
    data = bytearray(slots * 2 * SIDE)
    files = sorted(folder.glob('*.wav')) if archive and folder is not None else []
    if len(files) > slots:
        raise ValueError(f'At most {slots} takes fit.')
    used = False
    for slot in range(slots):
        if archive:
            path = files[slot] if slot < len(files) else None
        else:
            path = folder / f'{slot+1}.wav' if folder is not None else None
        pcm = convert(path) if path is not None and path.is_file() else b''
        name = b''
        if archive and pcm:
            stem = path.stem
            if len(stem) > 3 and stem[:2].isdigit() and stem[2] == '-':
                stem = stem[3:]
            stem = stem.upper().replace('_', ' ').strip()
            if not 1 <= len(stem) <= 8 or any(c not in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- ' for c in stem):
                raise ValueError(f'{path}: take names need 1–8 letters, digits, spaces or dashes.')
            name = stem.encode('ascii')
        used |= bool(pcm)
        for side in range(2):
            start = (slot * 2 + side) * SIDE
            sector = memoryview(data)[start:start+SECTOR]
            sector[:8] = magic
            sector[8:10] = bytes((slot, side))
            if not side and pcm:
                payload = memoryview(data)[start+SECTOR:start+SIDE]
                payload[:len(pcm)] = pcm
                struct.pack_into('<III', sector, 12, 1, POINTS, zlib.crc32(payload))
                sector[24:24+len(name)] = name
            struct.pack_into('<I', sector, 508, zlib.crc32(sector[:508]))
    if folder is not None and not used:
        raise ValueError('No WAV recordings found.' if archive else 'No recordings. Use filenames 1.wav through 8.wav.')
    return data


def read_side(data, slot, side, magic):
    start = (slot*2+side)*SIDE
    header = data[start:start+SECTOR]
    if header[:10] != magic + bytes((slot, side)):
        return None
    if zlib.crc32(header[:508]) != struct.unpack_from('<I', header, 508)[0]:
        return None
    generation, n, crc = struct.unpack_from('<III', header, 12)
    if not n:
        return generation, b'', ''
    pcm = data[start+SECTOR:start+SIDE]
    if n != POINTS or zlib.crc32(pcm) != crc:
        return None
    name = header[24:32].split(b'\0', 1)[0].decode('ascii', errors='replace')
    if any(c not in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- ' for c in name):
        return None
    return generation, pcm, name


def recordings(data, archive):
    slots, magic = (TAKE_SLOTS, TAKE_MAGIC) if archive else (SLOTS, MAGIC)
    if len(data) != slots*2*SIDE:
        raise ValueError('Unexpected recording bank size')
    for slot in range(slots):
        a, b = (read_side(data, slot, side, magic) for side in range(2))
        if a is None and b is None:
            raise ValueError(f'Slot {slot+1}: both recording banks are damaged')
        current = a
        if a is None or b is not None and 0 < (b[0]-a[0]) % (1 << 32) < 1 << 31:
            current = b
        if current[1]:
            yield slot, current[1], current[2]


def takes(data):
    for slot, pcm, _ in recordings(data, False):
        yield slot, pcm


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='operation', required=True)
    sub.add_parser('init').add_argument('output', type=Path)
    sub.add_parser('archive-init').add_argument('output', type=Path)
    upload = sub.add_parser('pack')
    upload.add_argument('folder', type=Path)
    upload.add_argument('output', type=Path)
    archive = sub.add_parser('archive-pack')
    archive.add_argument('folder', type=Path)
    archive.add_argument('output', type=Path)
    download = sub.add_parser('export')
    download.add_argument('bank', type=Path)
    download.add_argument('folder', type=Path)
    args = parser.parse_args()
    try:
        if args.operation!='export':
            data = bank(getattr(args, 'folder', None),args.operation.startswith('archive-'))
            with args.output.open('xb') as file:
                file.write(data)
        else:
            data = args.bank.read_bytes()
            archive = len(data)==TAKE_SLOTS*2*SIDE
            recorded = list(recordings(data,archive))
            args.folder.mkdir(parents=True, exist_ok=True)
            for slot, pcm, title in recorded:
                path = args.folder / (f'{slot+1:02d}-{title or "TAKE"}.wav' if archive else f'{slot+1}.wav')
                with path.open('xb') as stream, wave.open(stream, 'wb') as wav:
                    wav.setparams((1, 2, 22050, POINTS, 'NONE', 'not compressed'))
                    wav.writeframes(pcm)
                print(path)
    except (ValueError, OSError, wave.Error, EOFError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
