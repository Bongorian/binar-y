"""Preview the firmware's dual-mono render with fixed gain. No DSP or resampling."""
from array import array
from io import BytesIO
from pathlib import Path
import sys
import wave
from zipfile import ZipFile, ZIP_DEFLATED

root = Path('build/demos')
manifest=(root / 'index.txt').read_text()
for line in manifest.splitlines():
    name, bpm, bars, frames = line.split()
    raw = Path('build/demos') / (name+'.raw')
    assert sys.byteorder == 'little'
    assert raw.stat().st_size == int(frames)*4
    with raw.open('rb') as src, wave.open(str(raw.with_suffix('.wav')), 'wb') as dst:
        dst.setparams((1,2,44100,0,'NONE','not compressed'))
        while block := src.read(4*75600):
            mono = array('h', block)[::2]
            assert all(-1024<=sample<=1024 for sample in mono)
            dst.writeframesraw(array('h',(v*24 for v in mono)).tobytes())
    raw.unlink()

with ZipFile(root / 'binar-y-demos-wav.zip', 'w', ZIP_DEFLATED) as tracks:
    tracks.writestr('index.txt', 'Title BPM Bars Frames at 44100 Hz\n'+manifest)
    for line in manifest.splitlines():
        name=line.split()[0]
        tracks.write(root / (name+'.wav'), name+'.wav')

with ZipFile(root / 'binar-y-one-shots.zip', 'w', ZIP_DEFLATED) as kit:
    index = (root / 'kit-index.txt').read_text()
    kit.writestr('README.txt', 'binar-y factory one-shots. Original synthesis from the firmware.\n'
                'The numbered WAV files correspond to PC1 through PC8.\n\n' + index)
    for slot, row in enumerate(index.splitlines(), 1):
        raw = root / f'PC{slot}.raw'
        audio = BytesIO()
        with wave.open(audio, 'wb') as wav:
            wav.setparams((1,2,22050,0,'NONE','not compressed'))
            wav.writeframes(raw.read_bytes())
        kit.writestr(row.split()[0], audio.getvalue())
        raw.unlink()
