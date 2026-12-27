from pathlib import Path
import struct
import sys
data = Path(sys.argv[1]).read_bytes()
branch, = struct.unpack_from('<I', data)
assert branch == 0xea00000a
magic, start, end = struct.unpack_from('<III', data, 36)
assert magic == 0x016f2818 and start == 0x42000000 and end-start == len(data)
print(f'bootz header OK, {len(data)} bytes @ {start:#x}')
