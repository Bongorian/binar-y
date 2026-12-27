"""Pack the user's local one-shot WAVs for binar-y. Never access a card."""
import argparse
from pathlib import Path
import struct
import math
import wave
import zlib

POINTS = 32768
SLOTS = 8


def convert(path):
    with wave.open(str(path), 'rb') as source:
        rate = source.getframerate()
        channels = source.getnchannels()
        width = source.getsampwidth()
        frames = source.getnframes()
        if not (1 <= channels <= 2 and 1 <= width <= 4 and 8000 <= rate <= 192000):
            raise ValueError(f'{path} needs mono/stereo integer PCM, 8..192 kHz')
        count = (frames * 22050 + rate//2) // rate
        if not 0 < count <= POINTS:
            raise ValueError(f'{path} must fit 1..32768 frames at 22050 Hz (max 1.486 s)')
        raw = source.readframes(frames)
        if len(raw) != frames * width * channels:
            raise ValueError(f'{path} is truncated')

    def read(i):
        if width == 1:
            return (raw[i] - 128) << 8
        return int.from_bytes(raw[i:i+width], 'little', signed=True) >> (8*(width-2))

    mono = [(read(i) + read(i+width)) // 2 if channels == 2 else read(i)
            for i in range(0,len(raw),width*channels)]
    if rate == 22050:
        return struct.pack(f'<{count}h', *mono)

    # Hann-windowed sinc. Cache coefficients by fractional source position.
    # Filtering is entirely offline, before writing the card.
    scale = min(1, 22050/rate)
    radius = math.ceil(12/scale)
    weights = {}
    output = bytearray()
    for i in range(count):
        center, fraction = divmod(i*rate, 22050)
        if fraction not in weights:
            taps = []
            for k in range(1-radius, radius+1):
                x = (k-fraction/22050)*math.pi
                y = x*scale
                taps.append((math.sin(y)/y if y else 1)*(1+math.cos(x/radius)))
            total = sum(taps)
            weights[fraction] = [v/total for v in taps]
        left = center+1-radius
        value = sum(mono[left+j]*w for j,w in enumerate(weights[fraction])
                    if 0 <= left+j < frames)
        output.extend(struct.pack('<h', max(-32768,min(32767,round(value)))))
    return output


def pack(folder):
    kit = bytearray(512 + SLOTS * POINTS * 2)
    kit[:8] = b'BYKIT01!'
    used = 0
    for i in range(SLOTS):
        path = folder / f'{i+1}.wav'
        if not path.is_file():
            continue
        data = convert(path)
        start = 512 + 2 * i * POINTS
        kit[start:start+len(data)] = data
        struct.pack_into('<II', kit, 8+i*8, len(data)//2, zlib.crc32(data))
        print(f'PC{i+1}  {len(data)*500/22050:.1f} ms  {path}')
        used += 1
    if not used:
        raise ValueError('No input WAVs. Name the files 1.wav through 8.wav.')
    struct.pack_into('<I', kit, 508, zlib.crc32(kit[:508]))
    return kit


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path, help='folder with 1.wav ... 8.wav')
    args = parser.parse_args()
    try:
        data = pack(args.folder)
    except (OSError, ValueError, wave.Error, EOFError) as error:
        parser.error(str(error))
    out = Path('build/KIT.BIN')
    out.parent.mkdir(exist_ok=True)
    out.write_bytes(data)
    print(f'{out}  {len(data)} bytes')
