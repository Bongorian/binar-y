"""Small ARM CE PE32 builder for BYTRACE, with DLL exports and HIGHLOW relocations."""
from pathlib import Path
from struct import pack_into,pack
from subprocess import check_output,run
import sys,zipfile
prefix=sys.argv[1]
b=Path('build')
app=b/'BYTRACE'
app.mkdir(exist_ok=True)

def compile_ce(dll):
    name='ce_trace_driver' if dll else 'ce_trace'
    base=0x10000000 if dll else 0x10000
    names=('LoadLibraryW GetProcAddressW FreeLibrary LocalAlloc LocalFree GetTickCount' if dll else
           'GetModuleFileNameW CreateFileW WriteFile CloseHandle GetTickCount Sleep CreateWindowExW RegisterDevice DeregisterDevice GetLastError TerminateProcess UpdateWindow SetWindowTextW ReadFile LocalAlloc CreateThread GetSystemPowerStatusEx2 WaitForSingleObject').split()
    ld=b/(name+'.ld')
    ld.write_text('ENTRY(entry) imports = %d; SECTIONS { . = %d; .text : { *(.start) *(.text*) *(.rodata*) } /DISCARD/ : { *(.ARM.exidx*) } }'%(base+0x20a0,base+4096))
    elf=b/(name+'.elf')
    raw=b/(name+'.bin')
    run([prefix+'gcc','-mcpu=arm926ej-s','-marm','-Os','-Wall','-Werror','-fshort-wchar','-ffreestanding','-nostdlib','-fno-builtin','-Wl,--emit-relocs','-T'+str(ld),'tools/'+name+'.c','-lgcc','-o',elf],check=True)
    run([prefix+'objcopy','-O','binary',elf,raw],check=True)
    code=raw.read_bytes()
    assert len(code)<=4096
    pe=bytearray(512)
    dat=bytearray(2048)
    pack_into('<5I',dat,0,0x2040,0,0,0x2100,0x20a0)
    dat[256:268]=b'COREDLL.dll\0'
    off=272
    for i,s in enumerate(names):
        for start in (64,160):pack_into('<I',dat,start+4*i,8192+off)
        st=s.encode()+b'\0'
        dat[off+2:off+2+len(st)]=st
        off+=(len(st)+3)&~1
    assert off<=1024 and len(names)<24
    if dll:
        exports={}
        for line in check_output([prefix+'nm',elf],text=True).splitlines():
            if ' T BYP_' in line:
                addr,_,sym=line.split()
                exports[sym]=int(addr,16)-base
        n=len(exports)
        assert n==10
        pack_into('<IIHH7I',dat,1024,0,0,0,0,0x24c0,1,n,n,0x2440,0x2480,0x24b0)
        dat[1216:1228]=b'ByTrace.dll\0'
        off=1232
        for i,s in enumerate(sorted(exports)):
            pack_into('<I',dat,1088+i*4,exports[s])
            pack_into('<I',dat,1152+i*4,8192+off)
            pack_into('<H',dat,1200+i*2,i)
            st=s.encode()+b'\0'
            dat[off:off+len(st)]=st
            off+=len(st)
        assert off<1536
        pack_into('<II',pe,248,0x2400,off-1024)
        rel=[]
        for line in check_output([prefix+'readelf','-Wr',elf],text=True).splitlines():
            if 'R_ARM_ABS32' in line:
                a=int(line.split()[0],16)-base
                assert 4096<=a<8192 and a%4==0
                rel.append(0x3000|(a&4095))
        assert 0<len(rel)<250 and len(rel)==len(set(rel))
        if len(rel)%2:rel.append(0)
        size=8+2*len(rel)
        pack_into('<II%dH'%len(rel),dat,1536,4096,size,*sorted(rel))
        pack_into('<II',pe,288,0x2600,size)
    pe[:2]=b'MZ'
    pack_into('<I',pe,60,128)
    pack_into('<4sHHIIIHH',pe,128,b'PE\0\0',0x1c0,2,0,0,0,224,0x210e if dll else 0x10f)
    size=(len(code)+511)&~511
    pack_into('<HBB9I6H4I2H6I',pe,152,267,2,34,size,len(dat),0,4096,4096,8192,base,4096,512,4,0,1,0,3,0,0,12288,512,0,9,0,2097152,4096,1048576,4096,0,16)
    pack_into('<II',pe,256,8192,40)
    pack_into('<II',pe,344,0x20a0,4*(len(names)+1))
    pack_into('<8s4I12xI',pe,376,b'.text',len(code),4096,size,512,0x60000020)
    pack_into('<8s4I12xI',pe,416,b'.idata',len(dat),8192,len(dat),512+size,0xc0000040)
    (app/('ByTrace.dll' if dll else 'AppMain_.exe')).write_bytes(pe+code.ljust(size,b'\0')+dat)
compile_ce(True)
compile_ce(False)
with zipfile.ZipFile('vendor/boot.zip') as z:
    for name in ['AppMain.exe','AppMain.cfg','index.din']:
        (app/name).write_bytes(z.read('アプリ/binar-y/'+name))
    (app/'opener.txt').write_bytes(z.read('licenses/opener.txt'))
