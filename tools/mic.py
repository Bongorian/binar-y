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
SIZE = SLOTS * 2 * SIDE


def bank(folder=None):
    data = bytearray(SIZE)
    used = False
    for slot in range(SLOTS):
        path = folder / f'{slot+1}.wav' if folder is not None else None
        pcm = convert(path) if path is not None and path.is_file() else b''
        used |= bool(pcm)
        for side in range(2):
            start = (slot * 2 + side) * SIDE
            sector = memoryview(data)[start:start+SECTOR]
            sector[:8] = MAGIC
            sector[8:10] = bytes((slot, side))
            if not side and pcm:
                payload = memoryview(data)[start+SECTOR:start+SIDE]
                payload[:len(pcm)] = pcm
                struct.pack_into('<III', sector, 12, 1, POINTS, zlib.crc32(payload))
            struct.pack_into('<I', sector, 508, zlib.crc32(sector[:508]))
    if folder is not None and not used:
        raise ValueError('No recordings. Use filenames 1.wav through 8.wav.')
    return data


def read_side(data, slot, side):
    start = (slot*2+side)*SIDE
    header = data[start:start+SECTOR]
    if header[:10] != MAGIC + bytes((slot, side)):
        return None
    if zlib.crc32(header[:508]) != struct.unpack_from('<I', header, 508)[0]:
        return None
    generation, n, crc = struct.unpack_from('<III', header, 12)
    if not n:
        return generation, b''
    pcm = data[start+SECTOR:start+SIDE]
    if n != POINTS or zlib.crc32(pcm) != crc:
        return None
    return generation, pcm


def takes(data):
    if len(data) != SIZE:
        raise ValueError('Unexpected MIC.BIN size')
    for slot in range(SLOTS):
        a, b = (read_side(data, slot, side) for side in range(2))
        if a is None and b is None:
            raise ValueError(f'PC{slot+1}: both recording banks are damaged')
        current = a
        if a is None or b is not None and 0 < (b[0]-a[0]) % (1 << 32) < 1 << 31:
            current = b
        if current[1]:
            yield slot, current[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='operation', required=True)
    sub.add_parser('init').add_argument('output', type=Path)
    upload = sub.add_parser('pack')
    upload.add_argument('folder', type=Path)
    upload.add_argument('output', type=Path)
    download = sub.add_parser('export')
    download.add_argument('bank', type=Path)
    download.add_argument('folder', type=Path)
    args = parser.parse_args()
    try:
        if args.operation in ('init', 'pack'):
            data = bank(getattr(args, 'folder', None))
            with args.output.open('xb') as file:
                file.write(data)
        else:
            recorded = list(takes(args.bank.read_bytes()))
            args.folder.mkdir(parents=True, exist_ok=True)
            for slot, pcm in recorded:
                path = args.folder / f'{slot+1}.wav'
                with path.open('xb') as stream, wave.open(stream, 'wb') as wav:
                    wav.setparams((1, 2, 22050, POINTS, 'NONE', 'not compressed'))
                    wav.writeframes(pcm)
                print(path)
    except (ValueError, OSError, wave.Error, EOFError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
