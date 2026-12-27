"""Serialize the driver's native framebuffer as an unscaled RGB PNG."""
from pathlib import Path
import struct, zlib

def chunk(tag, data):
    return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))

def encode(name):
    data=Path(f'build/{name}.rgb565').read_bytes()
    assert len(data)==854*480*2
    raw=bytearray()
    for i,(px,) in enumerate(struct.iter_unpack('<H',data)):
        if i%854==0:
            raw.append(0)
        raw.extend(((px>>11)*255//31,((px>>5)&63)*255//63,(px&31)*255//31))
    png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',854,480,8,2,0,0,0))
    Path(f'build/{name}.png').write_bytes(png+chunk(b'IDAT',zlib.compress(raw,9))+chunk(b'IEND',b''))
for screen in ('demos','fine','beat','grid5','parts','pen','take','files','factory','sample','draw','prep','home','home-dirty','touch','alter','ghost','dual','bit-live','unit-one','keytest','boot','perf','perf-ready','perf-result','motion','mod','groove','trig','poly','route','chain','picker','chain-live','scene','screen','empty','song','end','ready','edit','order','outro','voice','voice-filt','voice5','wave','tones','pcm','fx','fx-stop','bits','take-confirm'):
    encode(screen)
for screen in ('mic-record','mic-ready','new-song','voice-engine','voice-presets','sample-long'):
    encode(screen)
