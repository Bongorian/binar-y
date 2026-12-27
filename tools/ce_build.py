"""Build a fixed-base WinCE ARM PE32 using the project's ELF cross compiler."""
from pathlib import Path
from struct import pack,pack_into
import subprocess,sys,zipfile
b=Path('build')
prefix=sys.argv[1]
names='GetModuleFileNameW CreateFileW WriteFile CloseHandle GetTickCount Sleep CreateWindowExW LoadLibraryW GetProcAddressW GetLastError TerminateProcess UpdateWindow SetWindowTextW'.split()
(b/'ce.ld').write_text('ENTRY(entry) SECTIONS { . = 0x11000; .text : { *(.start) *(.text*) *(.rodata*) } /DISCARD/ : { *(.ARM.exidx*) } }')
subprocess.run([prefix+'gcc','-mcpu=arm926ej-s','-marm','-Os','-Wall','-Werror','-fshort-wchar','-ffreestanding','-nostdlib','-fno-builtin','-Tbuild/ce.ld','tools/ce_power.c','-lgcc','-o','build/ce.elf'],check=True)
subprocess.run([prefix+'objcopy','-O','binary','build/ce.elf','build/ce.bin'],check=True)
code=(b/'ce.bin').read_bytes()
assert len(code)<=4096
imports=bytearray(512)
pack_into('<5I',imports,0,0x2040,0,0,0x20c0,0x2080)
imports[192:204]=b'COREDLL.dll\0'
off=208
for i,name in enumerate(names):
    for start in [64,128]: pack_into('<I',imports,start+4*i,8192+off)
    s=name.encode()+b'\0'
    imports[off+2:off+2+len(s)]=s
    off+=(len(s)+3)&~1
assert off<=512 and len(names)<16
pe=bytearray(512)
pe[:2]=b'MZ'
pack_into('<I',pe,60,128)
pack_into('<4sHHIIIHH',pe,128,b'PE\0\0',0x1c0,2,0,0,0,224,0x10f)
size=(len(code)+511)&~511
pack_into('<HBB9I6H4I2H6I',pe,152,267,2,34,size,512,0,4096,4096,8192,65536,4096,512,4,0,1,0,3,0,0,12288,512,0,9,0,2097152,4096,1048576,4096,0,16)
pack_into('<II',pe,256,8192,40)
pack_into('<II',pe,344,0x2080,4*(len(names)+1))
pack_into('<8s4I12xI',pe,376,b'.text',len(code),4096,size,512,0x60000020)
pack_into('<8s4I12xI',pe,416,b'.idata',512,8192,512,512+size,0xc0000040)
app=b/'BYPOWER'
app.mkdir(exist_ok=True)
(app/'AppMain_.exe').write_bytes(pe+code.ljust(size,b'\0')+imports)
with zipfile.ZipFile('vendor/boot.zip') as z:
    for name in ['AppMain.exe','AppMain.cfg','index.din']:
        (app/name).write_bytes(z.read('アプリ/binar-y/'+name))
    (app/'opener.txt').write_bytes(z.read('licenses/opener.txt'))
