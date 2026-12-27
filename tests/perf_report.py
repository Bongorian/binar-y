from pathlib import Path
import sys
sys.path.insert(0,'tools')
import perf
from struct import pack_into
from zlib import crc32

fixture=Path('build/perf-sim.bin').read_bytes()
clock=Path('build/clock-sim.bin').read_bytes()
r=perf.decode(fixture)
assert r['model']==5 and len(r['cases'])==23 and len(r['trend'])==23
assert r['summary']['count']==sum(p['count'] for p in r['trend'])
assert r['cases']['STRESS']['hot'] and r['cases']['BASIC']['voices']==1
assert abs(perf.decode(clock)['hz']-44088)<.001
perf.export(r,Path('build/perf-demo'),demo=True)
assert 'SIMULATION' in Path('build/perf-demo.html').read_text()
assert len(Path('build/perf-demo-cases.csv').read_text().splitlines())==24
def generation(slot,data,seq):
    g=bytearray(data)
    pack_into('<II',g,8,slot,seq)
    pack_into('<I',g,508,crc32(g[:508]))
    return g
disk=generation(0,clock,0xffffffff)+generation(1,fixture,0)
assert perf.decode(disk)['mode']=='BENCH' and perf.decode(disk,True)['mode']=='CLOCK'
for index in (65536+8,65536+508,65536+512,131071):
    disk[index]^=1
    assert perf.decode(disk)['mode']=='CLOCK'
    disk[index]^=1
for bad in (disk[:20000],Path('build/PERF.BIN').read_bytes(),b'x'*65536):
    try: perf.decode(bad)
    except ValueError: pass
    else: assert False
hz,n,_=perf.fit([(i/4+(0.03 if i%10==0 else 0),int(i*44088/512),50 if i%10==0 else 1) for i in range(1200)])
assert abs(hz-44088)<.05 and n==1080
print('PERF: C → Python, HTML/CSV, generation wrap, CRC fallback and USB clock regression OK')

# End-to-end --watch export using a deterministic monotonic clock.
import tempfile,contextlib,io
from unittest.mock import patch
class Virtual:
    now=0.
    def sleep(self,dt): self.now+=dt
    def monotonic(self): return self.now
v=Virtual()
def status(dev):
    n=int(v.now*44100/128)
    t=round(v.now*1e6)&0xffffffff
    return (0,1,5,3,1,0,n,83,2905,0,0,4,0,t,t,1),v.now,1.
with tempfile.TemporaryDirectory() as d,patch.object(perf,'time',v),patch.object(perf,'status',status),contextlib.redirect_stdout(io.StringIO()):
    prefix=Path(d)/'A'
    perf.watch(None,120,prefix)
    assert abs(perf.from_clock(Path(d)/'A-clock.csv')-44100)<0.1
print('USB CLOCK: watch CSV export, import and reference estimate OK')
