"""Read debounced key edges while the device is waiting at LOG DONE."""
import argparse
import json
import time
import struct
from perf import packet, find_device

KEYS = ('Z X C V D G H N P Q W A E R J L I Y LEFT RIGHT UP ENTER SYMBOL SHIFT '
        'BACK DASH AUDIO TRACK- TRACK+ MY U O K M DOWN ERASE TEMPO- VOL+ HOME LIST '
        'TOOLS RESERVED EIWA T F B SPACE S VOL-').split()


def scan(dev):
    last = None
    while True:
        magic, timer, seq, profile, raw, *history = struct.unpack(
            '<4I7sx5Q', packet(dev, 0x57, 0, 64))
        if magic != 0x31594b42:
            raise ValueError('Unexpected matrix snapshot')
        if seq != last:
            start = max(seq-5, last or 0)
            edges = [[name for k, name in enumerate(KEYS) if history[i%5] >> k & 1]
                     for i in range(start, seq)]
            yield dict(us=timer, seq=seq, profile=profile>>8, col5=profile&1,
                       raw=raw.hex(), edges=edges, lost=max(0, start-(last or 0)))
            last = seq
        time.sleep(.04)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port')
    opt = parser.parse_args()
    try:
        with open(find_device(opt.port), 'rb+', buffering=0) as dev:
            for event in scan(dev):
                print(json.dumps(event), flush=True)
    except (OSError, ValueError) as exc:
        parser.exit(1, f'USB (v27 LOG DONE): {exc}\n')
