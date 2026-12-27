"""Create a regular disk image, without privileges, loop mounts, or device access."""
from pathlib import Path
from song_files import files as library_files
from mic import bank as mic_bank
import argparse
import hashlib, os, struct, subprocess, tempfile, zipfile
os.environ.update(LC_ALL='C.UTF-8',TZ='UTC')
parser=argparse.ArgumentParser()
parser.add_argument('--demo',action='store_true')
parser.add_argument('--dev',action='store_true')
args=parser.parse_args()
demo=args.demo
if args.dev and demo:parser.error('choose --dev or --demo')
program=Path('build/trial.zImage' if args.dev else 'build/brain.zImage')
out=Path('binar-y-DEV.img' if args.dev else 'binar-y-DEMO.img' if demo else 'binar-y-SD.img')
bank=Path('build/demos/SET.BIN' if demo else 'build/BINAR-Y.BIN')
start,length=2048,131072
def run(*args):
    subprocess.run(args,check=True)
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
def program_sources():
    for pattern in ('Makefile','LICENSE','NOTICE','docs/images/*.png','README.md','uEnv.txt','src/*','tests/*.c','tests/*.py',
                    'tools/*.py','tools/*.sh','tools/*.c','docs/*.md','docs/font-license.txt'):
        yield from sorted(p for p in Path('.').glob(pattern) if p.is_file())

ce_files=('AppMain.exe','AppMain_.exe','AppMain.cfg','index.din','opener.txt')

trace_files=ce_files+('ByTrace.dll',)

def verify(root):
    assert (root/'MIC.BIN').read_bytes()==mic_bank()
    assert (root/'TAKES.BIN').read_bytes()==mic_bank(archive=True)
    if args.dev:
        for f in trace_files:
            assert (root/'アプリ/BYTRACE'/f).read_bytes()==(Path('build/BYTRACE')/f).read_bytes()
        assert not list((root/'アプリ/BYTRACE').glob('REG*.BIN'))
    for f in ce_files:
        assert (root/'アプリ/BYPOWER'/f).read_bytes()==(Path('build/BYPOWER')/f).read_bytes()
    assert not list((root/'アプリ/BYPOWER').glob('BAT*.BIN'))
    app=root/'アプリ/binar-y'
    assert (app/'index.din').is_file() and (app/'AppMain.cfg').is_file()
    for f in ('AppMain.exe','AppMain_.exe','BrainLILO.dll','BrainLILODrv.dll'):
        assert (app/f).read_bytes()[:2]==b'MZ'
    drv=(app/'BrainLILODrv.dll').read_bytes()
    for n in (4,5):
        name=f'gen3_{n}.bin'
        dtb=f'imx28-pwsh{n}.dtb'
        assert all(x.encode('utf-16le') in drv for x in (name,f'ED-SH{n}'))
        loader=(root/'loader'/name).read_bytes()
        assert b'stdout=serial\0' in loader and b'serial,vga' not in loader
        assert dtb.encode()+b'\0' in loader and b'bootz ' in loader and b'uEnv.txt' in loader
        assert f'sharp,pw-sh{n}'.encode()+b'\0' in (root/dtb).read_bytes()
    cfg=dict(line.split('=',1) for line in (root/'uEnv.txt').read_text().splitlines())
    assert cfg['bootorder']=='sd' and cfg['image']=='brain.zImage'
    assert (root/cfg['image']).read_bytes()==program.read_bytes()
    assert (root/'PERF.BIN').read_bytes()==Path('build/PERF.BIN').read_bytes()
    assert (root/'TRACE.BIN').read_bytes()==Path('build/TRACE.BIN').read_bytes()
    for name,data in library_files(demo):
        assert (root/name).read_bytes()==data
    save=(root/'BINAR-Y.BIN').read_bytes()
    assert len(save)==49152 and save==bank.read_bytes()
    assert save[8::512]==bytes([16]*96)
    with zipfile.ZipFile(root/'SOURCES.ZIP') as z:
        assert z.testzip() is None
        assert 'u-boot-brain.tar.gz' in z.namelist()
        for p in program_sources():
            assert z.read('binar-y/'+p.as_posix())==p.read_bytes(),p

with tempfile.TemporaryDirectory(dir='build') as tmp:
    tmp=Path(tmp)
    root=tmp/'card'
    with zipfile.ZipFile('vendor/boot.zip') as z:
        z.extractall(root)
    if args.dev:
        (root/'アプリ/BYTRACE').mkdir()
        for f in trace_files:
            (root/'アプリ/BYTRACE'/f).write_bytes((Path('build/BYTRACE')/f).read_bytes())
    (root/'アプリ/BYPOWER').mkdir()
    for f in ce_files:
        (root/'アプリ/BYPOWER'/f).write_bytes((Path('build/BYPOWER')/f).read_bytes())
    (root/'brain.zImage').write_bytes(program.read_bytes())
    for f in ('build/BINAR-Y.BIN','build/PERF.BIN','build/TRACE.BIN','uEnv.txt'):
        (root/Path(f).name).write_bytes(Path(f).read_bytes())
    for name,data in library_files(demo):
        (root/name).write_bytes(data)
    (root/'MIC.BIN').write_bytes(mic_bank())
    (root/'TAKES.BIN').write_bytes(mic_bank(archive=True))
    if demo:
        directory=root/'DEMOS'
        directory.mkdir()
        (directory/'EMPTY.BIN').write_bytes((root/'BINAR-Y.BIN').read_bytes())
        for name in ('SET','PRESS','RIVET','BREACH','SPLIT'):
            (directory/(name+'.BIN')).write_bytes((bank.parent/(name+'.BIN')).read_bytes())
        (root/'BINAR-Y.BIN').write_bytes(bank.read_bytes())
        (directory/'README.TXT').write_bytes(Path('docs/demos.md').read_bytes())
    (root/'licenses/font.txt').write_bytes(Path('docs/font-license.txt').read_bytes())
    (root/'licenses/binar-y.txt').write_bytes(Path('LICENSE').read_bytes())
    (root/'licenses/notice.txt').write_bytes(Path('NOTICE').read_bytes())
    # Include the matching firmware and host converter, without nesting
    # the original vendor archive or adding any user data.
    with zipfile.ZipFile(root/'SOURCES.ZIP','a',zipfile.ZIP_DEFLATED) as z:
        for p in program_sources():
            z.write(p,'binar-y/'+p.as_posix())
    fs=tmp/'boot.fat'
    with fs.open('wb') as f: f.truncate(length*512)
    run('mkfs.fat','--invariant','-F32','-h',str(start),'-n','BINAR-Y',fs)
    # Save file first. Keep the same card layout across builds.
    run('mcopy','-s','-i',fs,*sorted(root.iterdir()),'::/')
    run('fsck.fat','-n',fs)
    mbr=bytearray(512)
    struct.pack_into('<I',mbr,440,0x42594e52)
    def chs(lba):
        c,r=divmod(lba,255*63)
        h,s=divmod(r,63)
        return bytes((h,(s+1)|((c>>2)&192),c&255))
    struct.pack_into('<B3sB3sII',mbr,446,0,chs(start),11,chs(start+length-1),start,length)
    mbr[510:]=b'\x55\xaa'
    img=tmp/out.name
    with img.open('wb') as f:
        f.write(mbr)
        f.seek(512*start)
        f.write(fs.read_bytes())
    readback=tmp/'check'
    readback.mkdir()
    run('mcopy','-s','-i',f'{img}@@{start*512}','::/*',readback)
    for p in root.rglob('*'):
        if p.is_file():
            q=readback/p.relative_to(root)
            assert q.is_file() and digest(p)==digest(q),p
    verify(readback)
    run("build/library-test",img)
    if demo: run('build/demo',img)
    else: run('python3','tests/fat.py',img)
    img.replace(out)
    Path(str(out)+'.sha256').write_text(f'{digest(out)}  {out}\n')
    print(f'{out} verified, {out.stat().st_size} bytes')
