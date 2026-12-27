"""Package the two verified disk images and their checksums, without local logs."""
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

images = [Path('binar-y-SD.img'), Path('binar-y-DEMO.img')]
files = [Path('README.md'), Path('LICENSE'), Path('NOTICE'), *sorted(Path('docs').rglob('*'))]
for image in images:
    files.extend([image, image.with_suffix('.img.sha256')])
tmp = Path('build/release.zip')
with ZipFile(tmp, 'w', ZIP_DEFLATED) as archive:
    for path in files:
        if path.is_file():
            archive.write(path)
with ZipFile(tmp) as archive:
    assert archive.testzip() is None
    for image in images:
        digest, name = archive.read(image.name+'.sha256').decode().split()
        assert image.name == name
        assert sha256(archive.read(name)).hexdigest() == digest
tmp.replace('binar-y.zip')
