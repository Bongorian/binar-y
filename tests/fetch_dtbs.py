"""Fetch the pinned test fixtures only if absent and check before saving."""
import hashlib
from zipfile import ZipFile
from pathlib import Path
from urllib.request import urlopen

commit = '46c53ffe9ba81277b90f904e4576414cc68a37f7'
url = f'https://raw.githubusercontent.com/kitazaki/brainux-audio/{commit}/testing/common-test3/boot'
root = Path('.cache/brainux-audio/testing/common-test3/boot')
root.mkdir(parents=True, exist_ok=True)
for model, expected in [
    (4,'15ab3e43f91a24b4aa1f0cff1642f441d9633cf26eeff82cda4117ad71c6623f'),
    (5,'8e26274bdc81ba83edd8db5cc51be063ad2247a5aecbe53ab43d05eb00d6121b')
]:
    path = root/f'imx28-pwsh{model}.dtb'
    if path.exists():
        data = path.read_bytes()
    elif Path("vendor/boot.zip").exists():
        with ZipFile("vendor/boot.zip") as z:
            data = z.read(path.name)
    else:
        with urlopen(f'{url}/{path.name}',timeout=30) as res:
            data = res.read(1024*1024)
    if hashlib.sha256(data).hexdigest()!=expected:
        raise SystemExit(f'Unexpected DTB hash for {path}')
    if not path.exists():
        path.write_bytes(data)
    print(f'{path.name} OK')
