"""Maintainer tool. Freeze the pinned boot components from the local research checkout."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from subprocess import check_output
import gzip, hashlib, io
cache=Path('.cache')
src=cache/'sd-src'
def archived(repo):
    return check_output(['git','-C',cache/repo,'archive','--format=tar.gz',f'--prefix={repo}/','HEAD'])
def digest(data):
    return hashlib.sha256(data).hexdigest()
lilo=cache/'brainlilo-4.1.0.zip'
assert digest(lilo.read_bytes())=='afda64c293e2e9680bd0a2d908efa16a7773f1a39ac57af14a3f4e880c9bbcd5'
assert digest((cache/'buildbrain/image/exeopener.exe.gz').read_bytes())=='7ae79e3508b98ba12f0a73e85ce1e8cc1e713a3d702e42d5210fd5178c286371'
data=io.BytesIO()
with ZipFile(data,'w',ZIP_DEFLATED) as z:
    z.writestr('u-boot-brain.tar.gz',(cache/'quiet17/u-boot-brain.tar.gz').read_bytes())
    z.writestr('brainlilo.tar.gz',archived('brainlilo'))
    for p in sorted((src/'dts').rglob('*')):
        if p.is_file(): z.write(p,p.relative_to(src))
    for n in (4,5):
        z.write(cache/'quiet17'/f'config{n}/.config',f'pwsh{n}.config')
    z.writestr('README.md', '# binar-y / Corresponding source\n\n'
               '[部品の出典と再ビルドの手順](binar-y/docs/boot-sources.md)\n')
with ZipFile('vendor/boot.zip','w',ZIP_DEFLATED) as z:
    app='アプリ/binar-y/'
    with ZipFile(lilo) as release:
        for item in ('BrainLILO.dll','BrainLILODrv.dll','AppMain.exe','index.din'):
            z.writestr(app+('AppMain_.exe' if item=='AppMain.exe' else item),release.read('BrainLILO/'+item))
    z.writestr(app+'AppMain.exe',gzip.decompress((cache/'buildbrain/image/exeopener.exe.gz').read_bytes()))
    z.writestr(app+'AppMain.cfg',b'')
    for n in (4,5):
        z.write(cache/'quiet17'/f'config{n}/u-boot.bin',f'loader/gen3_{n}.bin')
        dtb=f'imx28-pwsh{n}.dtb'
        assert (src/f'{n}.dtb').read_bytes()==(cache/'brainux-audio/testing/common-test3/boot'/dtb).read_bytes()
        z.write(src/f'{n}.dtb',dtb)
    z.write(cache/'buildbrain/image/LICENSE','licenses/opener.txt')
    z.write(cache/'brainlilo/LICENSE','licenses/lilo.txt')
    z.write(cache/'u-boot-brain/Licenses/gpl-2.0.txt','licenses/gpl-2.txt')
    z.writestr('SOURCES.ZIP',data.getvalue())
