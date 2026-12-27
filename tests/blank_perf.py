import struct, zlib
from pathlib import Path
def blank(slot):
    body=bytes(65024)
    prefix=struct.pack('<8sIII',b'BYPERF13',slot,0,zlib.crc32(body)).ljust(508,b'\0')
    return prefix+struct.pack('<I',zlib.crc32(prefix))+body
Path('build/PERF.BIN').write_bytes(blank(0)+blank(1))
