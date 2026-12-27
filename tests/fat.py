"""Optional integration test. Use a temporary regular file, never a real device."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run
import ctypes as c
import struct, sys, zlib, wave

# Same 64 MiB first partition and MBR type as buildbrain/image/build_image.sh.
start=2048
length=131072
with TemporaryDirectory() as d:
    tmp=Path(d)
    fs=tmp/'boot.fat'
    if len(sys.argv)==1:
        with fs.open('wb') as f:
            f.truncate(length*512)
        run(['mkfs.fat','-F32','-n','boot',str(fs)],check=True)
        run(['mcopy','-i',str(fs),'build/brain.zImage','build/BINAR-Y.BIN','build/PERF.BIN','::'],check=True)
        # Exercise real host conversion with silence in a temporary folder.
        for slot, rate, channels in [(1,22050,1), (8,44100,2)]:
            with wave.open(str(tmp/f'{slot}.wav'), 'wb') as f:
                f.setparams((channels, 2, rate, 0, 'NONE', ''))
                f.writeframes(bytes(rate*channels*2))
        packer=Path('tools/kit.py').resolve()
        run([sys.executable,packer,tmp],cwd=tmp,check=True)
        kit=tmp/'build/KIT.BIN'
        assert kit.stat().st_size==512+8*65536
        run(['mcopy','-i',str(fs),kit,'::'],check=True)
    run(['cc','-std=c11','-O2','-Isrc','-shared','-fPIC','-Wall','-Wextra','-Werror',
         '-x','c','-','src/storage.c','src/machine.c','src/midi.c','src/synth.c','-o',str(tmp/'test.so')],
        input=b"""
#include "storage.h"
#include <string.h>
#include <assert.h>
static uint8_t *disk;
static unsigned written,writes,diagnostic,cut;
int sd_ready(void) { return 1; }
int sd_read(uint32_t block,Sector *s) {
    assert(block<2048+131072);
    memcpy(s,disk+512*block,512);
    return 1;
}
int sd_write(uint32_t block,const Sector *s) {
    assert(block>=2048 && block<2048+131072 && writes<(diagnostic?PERF_SIDE:BANK_SIDE) && (!written || block+1==written));
    written=block; ++writes;
    if (writes==cut) return 0;
    memcpy(disk+512*block,s,512);
    return 1;
}
void check_kit(uint8_t *image,int bad) {
    disk=image;
    Machine m={0};
    machine_init(&m);
    storage_load(&m);
    assert(m.storage==SD_OK && !writes && kit_error==bad);
    for (unsigned i=0;i<PCM_COUNT;++i)
        assert(pcm_length[i]==(!bad && (i==0 || i==7)?22050:0));
}
unsigned diagnostic_save(uint8_t *image,unsigned abort_at,unsigned model) {
    disk=image;
    written=writes=0;
    diagnostic=1;
    cut=abort_at;
    Machine m={0};
    machine_init(&m);
    storage_load(&m);
    assert(m.storage==SD_OK);
    Payload p={0};
    p.data.state=RUNNING;
    assert(!storage_perf(&p) && !writes);
    p.data.model=model;
    p.data.state=STOPPED;
    assert(storage_perf(&p)==!abort_at);
    assert(writes==(abort_at?abort_at:PERF_SIDE));
    return written;
}
int test(uint8_t *image) {
    disk=image;
    Machine m={0},reboot={0};
    machine_init(&m);
    storage_load(&m);
    assert(m.storage==SD_OK && m.tracks[0].slot==0 && !written);
    m.fx=(Effects){1,7,4,8,0,129,{2,4,6,8,1,3,5,7}};
    m.routing.clock=1;
    for (unsigned t=0;t<8;++t) {
        assert(m.routing.channel[t]==t && !m.routing.route[t]);
        m.routing.channel[t]=15-t;
        m.routing.route[t]=t%3;
        for (unsigned i=0;i<8;++i) {
            Motion *v=&m.bank[t][i].motion;
            v->program=128-i;
            v->transpose=(int)t*6-24;
            v->cc[0]=1; v->cc[1]=120;
            v->filter=i%4; v->wave=t%4; v->rate=i%7; v->heat=8+t;
            v->swing=16-i; v->glide=t;
            v->rhythm=(Rhythm){.length=t,.pulses=i,.seed=i*8+t};
            for (unsigned j=0;j<16;++j) {
                v->lane[0][j]=(j+t*16)&127;
                v->lane[1][j]=128-t*16-j;
                v->lane[2][j]=j+i*16;
                v->rhythm.step[j]=(Trigger){(i*16+j)%101,(j+4*t)%CONDITIONS,j%8};
                v->mod[0][j]=j+t*16+1;
                v->mod[1][j]=128-j-i*16;
                v->mod[2][j]=t*j;
                v->time[j]=j?((j%3)<<5)|((j-8)&31):t;
            }
        }
    }
    edit(&m,1<<RIGHT);
    edit(&m,1<<C);
    current(&m)->live=(Patch){TONES+7,2,15,7,7,0,0,0};
    edit(&m,1<<Y);
    current(&m)->stored[0]=(Patch){ACID,1,15,14,7,0,0,0};
    m.bpm=125; // was edit(H) for tempo +5; tempo is a SHIFT macro now
    edit(&m,1u<<NEXT_TRACK);
    edit(&m,1u<<R);
    edit(&m,1u<<PREV_TRACK);
    edit(&m,1<<SYMBOL);
    edit(&m,1<<C);
    edit(&m,1<<R);
    edit(&m,1<<A);
    edit(&m,1u<<V);
    stage_input(&m,1ull<<Q);
    stage_input(&m,1ull<<ENTER);
    stage_input(&m,1ull<<ERASE);
    edit(&m,1u<<V);
    assert(m.scenes.used==128 && m.scenes.bank[7].muted==1);
    m.fx=(Effects){4,1,0,0,1,0,{1,1,1,1,1,1,1,1}};
    assert(!stage_input(&m,1ull<<ERASE) && m.scene_pick);
    assert(!stage_input(&m,1ull<<ERASE) && !m.scene_pick);
    edit(&m,1u<<R);
    assert(request_save(&m,1));
    storage_save(&m);
    assert(m.storage==SD_SAVED && writes==BANK_SIDE);
    machine_init(&reboot);
    storage_load(&reboot);
    assert(reboot.storage==SD_OK && reboot.bpm==125 && reboot.tracks[0].slot==1);
    assert(!memcmp(&m.routing,&reboot.routing,sizeof m.routing));
    assert(!memcmp(&m.fx,&reboot.fx,sizeof m.fx));
    assert(!memcmp(m.bank,reboot.bank,sizeof m.bank));
    assert(reboot.scenes.used==128 && !memcmp(m.scenes.bank,reboot.scenes.bank,sizeof m.scenes.bank));
    assert(!memcmp(&m.song,&reboot.song,sizeof m.song));
    assert(reboot.song.mode && reboot.song.length==2 && reboot.song.row[0].bars==2);
    assert(reboot.song.row[1].scene==8 && reboot.song.row[1].bars==3);
    edit(&reboot,1u<<UP);
    assert(reboot.scenes.current==8 && reboot.muted==1);
    assert(!memcmp(&reboot.fx,&m.scenes.bank[7].fx,sizeof m.fx));
    edit(&reboot,1u<<V);
    assert(!memcmp(&reboot.fx,&m.fx,sizeof m.fx));
    return written;
}
""",check=True)
    if len(sys.argv)>1:
        # Exercise storage.c on a private RAM copy of the final image.
        disk=bytearray(Path(sys.argv[1]).read_bytes())
        assert len(disk)==512*(start+length)
        assert disk[510:512]==b'\x55\xaa'
        assert struct.unpack_from('<B3xII',disk,450)==(11,start,length)
        before=bytes(disk)
    else:
        disk=bytearray(start*512)
        struct.pack_into('<B3xII',disk,450,11,start,length)
        disk[510:512]=b'\x55\xaa'
        disk.extend(fs.read_bytes())
    lib=c.CDLL(str(tmp/'test.so'))
    lib.test.argtypes=[c.c_void_p]
    buffer=(c.c_uint8*len(disk)).from_buffer(disk)
    if len(sys.argv)==1:
        lib.check_kit.argtypes=[c.c_void_p,c.c_int]
        lib.check_kit(buffer,0)
        pos=disk.index(kit.read_bytes())
        for off in (508,512+7*65536+200):
            disk[pos+off]^=1
            lib.check_kit(buffer,1)
            disk[pos+off]^=1
        print('Optional WAV kit: two source formats, empty slots, header and data CRC rejection OK')
    written=lib.test(buffer)
    if len(sys.argv)>1:
        assert disk[:written*512]==before[:written*512]
        assert disk[(written+48)*512:]==before[(written+48)*512:]
    lib.diagnostic_save.argtypes=[c.c_void_p,c.c_uint,c.c_uint]
    sys.path.insert(0,'tools')
    from perf import decode
    pre=bytes(disk)
    addr=lib.diagnostic_save(buffer,0,4)
    assert pre[:addr*512]==disk[:addr*512] and pre[(addr+128)*512:]==disk[(addr+128)*512:]
    base=(addr-128)*512
    def log(): return disk[base:base+131072]
    assert decode(log())['model']==4
    lib.diagnostic_save(buffer,128,5)
    assert decode(log())['model']==4
    assert lib.diagnostic_save(buffer,0,5)==addr-128
    assert decode(log())['model']==5 and decode(log(),True)['model']==4
    assert pre[:base]==disk[:base] and pre[base+131072:]==disk[base+131072:]
    fs.write_bytes(disk[start*512:])
    run(['mcopy','-i',str(fs),'::PERF.BIN',str(tmp/'perf')],check=True)
    assert (tmp/'perf').read_bytes()==log()
    print('PERF.BIN FAT32 readback, active DMA guard, interrupted commit, reboot, recovery and song isolation OK')
    run(['fsck.fat','-n',str(fs)],check=True)
    run(['mcopy','-i',str(fs),'::BINAR-Y.BIN',str(tmp/'saved')],check=True)
    data=(tmp/'saved').read_bytes()
    assert data[24576:]==disk[written*512:written*512+24576]
    assert data[:24576]==Path('build/BINAR-Y.BIN').read_bytes()[:24576]
    for i in range(96):
        page=data[i*512:i*512+512]
        assert zlib.crc32(page[:-4])==int.from_bytes(page[-4:],'little')
    print(f'FAT32 round trip OK, only the inactive 48 sectors written (LBA {written})')
