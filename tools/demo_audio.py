"""Preview the firmware's dual-mono render with fixed gain. No DSP or resampling."""
from array import array
from pathlib import Path
import sys
import wave

for name in ('SET','PRESS','RIVET','BREACH','SPLIT'):
    raw = Path('build/demos') / (name+'.raw')
    assert sys.byteorder == 'little'
    assert raw.stat().st_size == (96 if name=='SET' else 32)*75600*4
    with raw.open('rb') as src, wave.open(str(raw.with_suffix('.wav')), 'wb') as dst:
        dst.setparams((1,2,44100,0,'NONE','not compressed'))
        while block := src.read(4*75600):
            mono = array('h', block)[::2]
            assert max(mono)>0 and min(mono)<0
            dst.writeframesraw(array('h',(v*24 for v in mono)).tobytes())
    raw.unlink()
