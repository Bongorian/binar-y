"""Round-trip a diagnostic event through the shared decoder and SMF writer."""
from pathlib import Path
from tempfile import TemporaryDirectory
import struct
import subprocess
import zlib

def parse(data):
    assert data[:18]==b'MThd'+struct.pack('>I3H',6,0,1,1764)+b'MTrk'
    assert len(data)==22+int.from_bytes(data[18:22],'big')
    assert data[22:29]==bytes.fromhex('00 ff 51 03 07 a1 20')
    i,at=29,0
    events=[]
    while i<len(data):
        n=0
        while True:
            v=data[i]; i+=1
            n=(n<<7)+(v&127)
            if v<128: break
        at+=n
        if data[i]==255:
            assert data[i:]==bytes.fromhex('ff 2f 00')
            return at,events
        size=2 if data[i]>>4==12 else 3
        events.append((at,data[i:i+size].hex()))
        i+=size
    raise AssertionError('missing end')

with TemporaryDirectory() as tmp:
    src=Path(tmp)/'source.bin'
    out=Path(tmp)/'test.mid'
    def run(*args,ok=True):
        p=subprocess.run(['build/binar-y-midi',src,out,*args],capture_output=True)
        assert (not p.returncode)==ok,(p.stdout,p.stderr)
        if ok: return parse(out.read_bytes())
    def write():
        for j in range(96):
            p=512*j
            struct.pack_into('<I',data,p+508,zlib.crc32(data[p:p+508]))
        src.write_bytes(data)
    data=bytearray(Path('build/BINAR-Y.BIN').read_bytes())
    for p in (0,24576):
        data[p+20]=1
        data[p+4112]=85
        data[p+4128]=1
        data[p+4160:p+4164]=bytes([75,0,128,12])
    write()
    assert run()==(7056,[(0,'902455'),(400,'802400')])
    before=out.read_bytes()
    run(ok=False)
    assert out.read_bytes()==before and src.read_bytes()==data
    out.unlink()
    assert run('--external-only')==(7056,[])
    out.unlink()
    # Per-step offsets and swing are 9 SMF ticks per micro-unit. A tie
    # over a rest sustains, then a slide sends its destination pitch.
    plain=data[:]
    for p in (0,24576):
        data[p+21]=2
        motion=p+4112
        data[motion+100:motion+103]=bytes([3,32|2,64|31])
        data[motion+120]=12
    write()
    assert run()==(7056,[(27,'902455'),(873,'802400'),(873,'90257f'),(1273,'802500')])
    out.unlink()
    # A 5-cell loop continues across the bar. The first cell plays a
    # triplet on even passes, with exactly one probability roll per group.
    data=plain[:]
    for p in (0,24576):
        data[p+12304:p+12310]=bytes([5,0,2,0,6,2])
    write()
    run('--bars','0',ok=False)
    at,events=run('--bars','2')
    assert at==14112
    assert [t for t,w in events if w=='902455']==[i*441+j*147 for i in (5,15,25) for j in range(3)]
    assert sum(w=='802400' for t,w in events)==9
    out.unlink()
    data=plain
    # Scene 1 mutes T1, then the A/B row restores it. LOOP must end after one pass.
    for j in range(16):
        p=j*512
        if j%16<8:
            data[p+2]=1
            data[p+7]=24|(32 if j==0 else 0)
            data[p+368:p+374]=bytes([2,0,132,1,0,0])
            if j==0:
                data[p+498]=1
                data[p+500]=8
    write()
    run('--bars','2',ok=False)
    result=run('--external-only')
    assert result==(3*7056,[(14112,'c07f'),(14112,'b04a00'),(14112,'903055'),(14512,'803000')]),result
    out.unlink()
    data[24584]^=1
    src.write_bytes(data)
    assert run()==result
    out.unlink()
    data[8]^=1
    src.write_bytes(data)
    run(ok=False)
    assert not out.exists()
    src.write_bytes(data[:24576])
    run(ok=False)
print("SMF: internal/external, pitch, velocity, gate, scene mutes, length, CC/PC, recovery, no overwrite OK")
