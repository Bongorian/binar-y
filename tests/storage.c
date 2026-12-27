#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/storage.c"

// Sparse, synthetic FAT32. Intentionally fragment both root and save file.
enum { BOOT=2048, FAT=BOOT+32, MIRROR=FAT+1024, ROOT=MIRROR+1024,
       DIR=ROOT+9, A0=ROOT+17, B1=A0+2*BANK_SIDE, LAST=A0+2*(PAGES-1) };
static Sector media[LAST+1], blank[PAGES];
static int writes, partial, bad_read, cut_page;
int sd_ready(void) { return 1; }
int sd_read(uint32_t block,Sector *s) {
    assert(block<=LAST);
    *s=media[block];
    if (bad_read && writes && block==B1) s->data[19]^=4;
    return 1;
}
int sd_write(uint32_t block,const Sector *s) {
    assert(block>=A0 && block<=LAST && !((block-A0)&1));
    ++writes;
    memcpy(media[block].data,s->data,partial && writes==cut_page?partial:512);
    return 1; // reported success even for an interrupted transfer
}

static void setup(void) {
    partial=bad_read=writes=0;
    cut_page=1;
    memset(media,0,sizeof media);
    uint8_t *b=media[0].data;
    put16(b+510,0xaa55);
    b[450]=11;
    put32(b+454,BOOT);
    put32(b+458,131072);
    b=media[BOOT].data;
    put16(b+510,0xaa55);
    put16(b+11,512);
    b[13]=1; b[16]=2;
    put16(b+14,32);
    put32(b+32,131072);
    put32(b+36,1024);
    put32(b+44,2);
    memset(media[ROOT].data,0xe5,512);
    b=media[DIR].data;
    memcpy(b,"BINAR-Y BIN",11);
    b[11]=32;
    put16(b+26,19);
    put32(b+28,PAGES*512);
    b=media[FAT].data;
    put32(b+8,11);
    put32(b+44,0x0fffffff);
    for (unsigned i=0;i<PAGES;++i) {
        unsigned offset=76+8*i;
        put32(media[FAT+offset/512].data+offset%512,i+1==PAGES?0x0fffffff:21+2*i);
        media[A0+2*i]=blank[i];
    }
    media[MIRROR]=media[FAT];
    media[MIRROR+1]=media[FAT+1];
}

static Machine boot(void) {
    Machine m={0};
    machine_init(&m);
    storage_load(&m);
    return m;
}

static void save(Machine *m) {
    assert(request_save(m,1));
    storage_save(m);
}

int main(void) {
    FILE *f=fopen("build/BINAR-Y.BIN","rb");
    assert(f && fread(blank,sizeof blank,1,f)==1 && fgetc(f)==EOF);
    fclose(f);
    setup();
    Machine a=boot();
    assert(a.storage==SD_OK && !a.playing && !a.tracks[0].slot && a.bpm==120);
    a.playing=1;
    assert(!request_save(&a,1) && a.notice==STOP_FIRST);
    a.playing=0;
    assert(!request_save(&a,0) && a.notice==MUTE_FIRST && !writes);
    for (int i=0;i<SLOTS;++i) {
        Pattern *p=&a.bank[0][i];
        p->live=(Patch){i+8,i%3,15-i,i,7-i,i%16,(i*3)%16,0};
        p->locks=i%2?0xa55a:0x5aa5;
        for (int j=0;j<16;++j) {
            if (p->locks&(1u<<j)) p->stored[j]=(Patch){j,j%3,j,15-j,(j+i)%8,(j+i)%16,(j*5+i)%16,0};
            p->note[j]=(i+j)%12+1;
        }
    }
    a.song.length=64;
    a.song.loop=1;
    a.device.unit=a.device.calibrated=1;
    for (unsigned i=0;i<6;++i) a.device.xy[i]=132+i*517;
    for (unsigned i=0;i<SLOTS;++i)
        for (unsigned j=0;j<16;++j) a.bank[0][i].motion.dual[j]=(i+j)&15;
    a.song.mode=1;
    a.song.pos=63;
    for (unsigned t=0;t<TRACKS;++t) {
        if (t) {
            memcpy(a.bank[t],a.bank[0],sizeof a.bank[0]);
            a.bank[t][7].live.drive=t;
        }
        for (unsigned i=0;i<64;++i) {
            Entry *e=&a.song.row[i];
            e->bars=i%16+1;
            e->silent=i*7;
            e->part[t]=(Part){(i+t)%4,i+t};
        }
        a.tracks[t].slot=a.tracks[t].next=side_at(&a.song.row[63],t,0);
        a.tracks[t].level=16-t;
    }
    a.scenes.used=255;
    for (unsigned i=0;i<SCENES;++i) {
        for (unsigned t=0;t<TRACKS;++t) a.scenes.bank[i].slot[t]=(i+t*3)&7;
        a.scenes.bank[i].muted=(i*37)^0x5a;
        Effects *fx=&a.scenes.bank[i].fx;
        *fx=(Effects){1+i%4,i,8-i,i,i&1,i*37,{0}};
        for (unsigned t=0;t<TRACKS;++t) fx->send[t]=1+((i+t)%8);
    }
    for (unsigned i=1;i<SONG_ROWS;i+=2)
        a.song.row[i]=(Entry){.scene=1+(i/2)%8,.bars=i%16+1};
    for (unsigned t=0;t<TRACKS;++t)
        a.tracks[t].slot=a.tracks[t].next=row_slot(&a,&a.song.row[63],t,0);
    a.track=7;
    a.muted=255;
    a.bpm=195;
    a.fx=(Effects){4,7,8,5,1,0xa5,{8,7,6,5,4,3,2,1}};
    a.cuts[0]=(SampleCut){.gain=90,.start=2,.end=100,.flags=DRAW_CUT|HAS_POINTS,.points={17,99}};
    a.cuts[7].flags=MIC_CUT;
    for (int i=0;i<64;i++) for (int j=0;j<16;j++) {
        a.song.row[i].shift[j]=(i+j)%16-8;
        Motion *v=&a.bank[i/8][i%8].motion;
        v->send[j]=(i+j)%10;
        v->rhythm.step[j]=(Trigger){100,39,7};
    }
    save(&a);
    assert(writes==BANK_SIDE && a.storage==SD_SAVED && !a.changed);
    assert(!memcmp(&media[A0],blank,512));
    Machine b=boot();
    assert(!memcmp(a.cuts,b.cuts,sizeof a.cuts) && !pcm_length[7]);
    assert(!memcmp(&a.device,&b.device,sizeof a.device));
    assert(!memcmp(&a.fx,&b.fx,sizeof a.fx) && !b.fx_page && !b.bus.left);
    assert(!memcmp(a.bank,b.bank,sizeof a.bank) && b.track==7 && !b.muted && !memcmp(a.tracks,b.tracks,sizeof a.tracks) && b.bpm==195);
    assert(!memcmp(&a.song,&b.song,sizeof a.song) && !b.playing);
    assert(b.scenes.used==255 && !memcmp(a.scenes.bank,b.scenes.bank,sizeof a.scenes.bank));
    assert(!b.scenes.pending && !b.scenes.armed && !b.scenes.current);
    b.bpm=126;
    save(&b);
    assert(writes==2*BANK_SIDE && boot().bpm==126);
    media[A0].data[66]^=0x80;
    b=boot();
    assert(b.storage==SD_RECOVER && b.bpm==195);
    b.bpm=100;
    save(&b);
    assert(boot().bpm==100 && boot().storage==SD_OK);
    puts("8 tracks, 64 patterns, 1024 steps, patches, locks, BPM, selected slot, alternate copies and recovery OK");
    // The model page round-trips live patches and locked steps. A dirty
    // tail, an unknown ID or a stale version invalidates only its own side.
    for (int mode=0;mode<3;++mode) {
        setup();
        a=boot();
        Pattern *p=&a.bank[3][5];
        p->live=(Patch){DEEP,1,6,0,0,9,8,0};
        p->note[9]=4; p->locks=1u<<9;
        p->stored[9]=(Patch){GRIT,0,4,8,0,2,15,0};
        save(&a);
        b=boot();
        assert(b.storage==SD_OK && !memcmp(p,&b.bank[3][5],sizeof *p));
        uint8_t *x=media[A0+2*(BANK_SIDE+4*TRACKS+3)].data;
        if (mode==0) x[8]=16;
        if (mode==1) x[490]=1;
        if (mode==2) x[HEADER+5*META_STRIDE+10*PATCH_META]=MODELS;
        put32(x+508,checksum(x));
        b=boot();
        assert(b.storage==SD_RECOVER && !b.bank[3][5].live.decay);
    }
    puts("Drum and logic models, locked steps and model page recovery OK");
    // The wave bank round-trips, and a dirty wave tail rejects
    // only its own generation.
    for (int mode=0;mode<2;++mode) {
        setup();
        a=boot();
        a.waves[3][7]=-55; a.waves[7][31]=123;
        save(&a);
        b=boot();
        assert(b.storage==SD_OK && b.waves[3][7]==-55 && b.waves[7][31]==123);
        uint8_t *x=media[A0+2*(BANK_SIDE+5*TRACKS)].data;
        if (mode) x[400]=1; else x[8]=15;
        put32(x+508,checksum(x));
        b=boot();
        assert(b.storage==SD_RECOVER && b.waves[3][7]!=-55);
    }
    puts("Wave bank round trip and generation rejection OK");

    for (int cut=1;cut<512;++cut) {
        setup();
        a=boot();
        edit(&a,1<<C);
        partial=cut;
        cut_page=BANK_SIDE;
        save(&a);
        b=boot();
        // Some prefixes can already equal the whole record, including CRC.
        assert(!memcmp(&media[A0],blank,512));
        if (a.storage==SD_FAILED) assert(a.changed && !b.bank[0][0].note[0]);
        else assert(a.storage==SD_SAVED && b.bank[0][0].note[0]);
    }
    for (cut_page=1;cut_page<=BANK_SIDE;) {
        int at=cut_page;
        setup();
        cut_page=at;
        a=boot();
        edit(&a,1<<C);
        partial=256;
        save(&a);
        b=boot();
        assert(a.storage==SD_FAILED && b.bpm==120 && b.storage==SD_RECOVER);
        ++cut_page;
    }
    setup();
    a=boot();
    bad_read=1;
    edit(&a,1<<C);
    save(&a);
    assert(a.storage==SD_FAILED && a.changed && writes==BANK_SIDE);
    setup();
    a=boot();
    media[B1].data[1]^=1;
    save(&a);
    assert(!writes && a.storage==SD_FAILED);
    setup();
    media[MIRROR].data[76]^=1;
    assert(boot().storage==SD_FAILED && !writes);
    setup();
    media[DIR].data[11]|=1;
    assert(boot().storage==SD_FAILED);
    setup();
    media[DIR].data[0]=0;
    assert(boot().storage==RAM_ONLY);
    setup();
    media[BOOT].data[13]=0;
    assert(boot().storage==SD_FAILED);
    setup();
    for (int i=0;i<2;++i) {
        uint8_t *b=media[i?B1:A0].data;
        b[20]=13;
        put32(b+508,checksum(b));
    }
    a=boot();
    assert(a.storage==SD_FAILED && !request_save(&a,1) && !writes);
    setup();
    a=boot();
    for (int i=0;i<BANK_SIDE;++i) encode(&a,&media[A0+2*i],i,0xffffffff);
    a.bpm=200;
    for (int i=0;i<BANK_SIDE;++i) encode(&a,&media[B1+2*i],BANK_SIDE+i,0);
    assert(boot().bpm==200);
    for (unsigned f=0;f<5;++f) {
        setup();
        a=boot();
        edit(&a,1<<SYMBOL);
        edit(&a,1<<C);
        save(&a);
        uint8_t *b=media[B1].data;
        const unsigned invalid[]={65,1,128,32,7};
        b[(unsigned[]){ORDER,ORDER+1,ORDER+2,7,11}[f]]=invalid[f];
        put32(b+508,checksum(b));
        Machine safe=boot();
        assert(safe.storage==SD_RECOVER && !safe.song.length && !safe.song.mode);
    }
    setup();
    a=boot();
    a.scenes.used=255;
    save(&a);
    uint8_t *mask=media[B1+2].data;
    mask[2]^=128;
    put32(mask+508,checksum(mask));
    assert(boot().storage==SD_RECOVER && !boot().scenes.used);
    puts("8 scene slots, independent mutes, generation consistency OK");
    for (unsigned f=0;f<6;++f) {
        setup();
        a=boot();
        a.scenes.used=3;
        a.song.length=1;
        a.song.row[0]=(Entry){.scene=1,.bars=16};
        save(&a);
        assert(boot().song.row[0].scene==1);
        uint8_t *p=media[B1+2].data;
        if (f<4) p[ORDER+3]=(unsigned[]){0,2,3,9}[f];
        else if (f==4) p[ORDER+2]|=64;
        else p[ORDER+2]&=127;
        put32(p+508,checksum(p));
        Machine fallback=boot();
        assert(fallback.storage==SD_RECOVER && !fallback.song.length);
    }
    puts("Linked scene references: invalid, unused and mismatched track pages rejected");
    // 0xffff denotes an unlocked step. Octave 3 is invalid in every model.
    for (unsigned bad=0;bad<3;++bad) {
        setup();
        a=boot();
        save(&a);
        uint8_t *b=media[B1].data;
        if (bad==0) put16(b+16,UNLOCKED);
        if (bad==1) { b[20]=1; put16(b+28,3); }
        if (bad==2) put16(b+28,0); // locked rest
        put32(b+508,checksum(b));
        assert(boot().storage==SD_RECOVER);
    }
    // CRC-valid, but invalid or inconsistent effect settings.
    for (unsigned f=0;f<8;++f) {
        setup();
        a=boot();
        save(&a);
        uint8_t *b=media[B1+2].data;
        b[(unsigned[]){4,4,4,5,5,7,SCENE,5}[f]]=(unsigned[]){0,5,64,9,144,96,9,3}[f];
        put32(b+508,checksum(b));
        assert(boot().storage==SD_RECOVER);
    }
    puts("FX settings, eight send amounts and switches, corrupt and mismatched FX headers OK");
    for (unsigned f=0;f<3;++f) {
        setup();
        a=boot();
        a.scenes.used=128;
        save(&a);
        uint8_t *b=media[B1+14].data;
        b[SCENE+(f==2)]=(unsigned[]){0,64,0x99}[f];
        put32(b+508,checksum(b));
        assert(boot().storage==SD_RECOVER && !boot().scenes.used);
    }
    for (int field=0;field<20;++field) {
        setup();
        a=boot();
        a.bank[7][7].motion.program=128;
        save(&a);
        uint8_t *b=media[A0+2*(BANK_SIDE+2*TRACKS+7)].data;
        unsigned off=(unsigned[]){0,16,32,48,50,51,51,52,68,84,100,101,102,103,
                                   116,117,118,119,120,121}[field];
        b[16+AUTOMATION*3+off]=(unsigned[]){128,129,129,121,129,25,231,129,129,129,
                                              32,13,19,96,4,4,7,16,17,8}[field];
        put32(b+508,checksum(b));
        a=boot();
        assert(a.storage==SD_RECOVER && !a.bank[7][7].motion.program);
    }
    setup();
    a=boot();
    save(&a);
    uint8_t *stale=media[B1+16].data;
    put32(stale+12,0);
    put32(stale+508,checksum(stale));
    assert(boot().storage==SD_RECOVER);
    puts("MOTION: out-of-range fields and mismatched generations rejected");
    for (unsigned field=0;field<6;++field) {
        setup();
        a=boot();
        a.bank[7][7].motion.rhythm.seed=99;
        save(&a);
        uint8_t *b=media[LAST].data;
        b[HEADER+7*sizeof(Rhythm)+field]=(unsigned[]){16,16,100,101,40,80}[field];
        put32(b+508,checksum(b));
        a=boot();
        assert(a.storage==SD_RECOVER && !a.bank[7][7].motion.rhythm.seed);
    }
    // Unknown layouts must not be decoded or overwritten.
    setup();
    for (unsigned i=0;i<2;++i) {
        uint8_t *b=media[i?B1:A0].data;
        b[8]=11;
        put32(b+508,checksum(b));
    }
    a=boot();
    assert(a.storage==SD_FAILED && !request_save(&a,1) && !writes);
    for (unsigned tone=0;tone<MODELS;++tone)
        for (unsigned n=0;n<8192;++n) {
            uint8_t model[]={tone,0x9c,0x74};
            Patch p=unpack(n,model);
            assert(p.tone==tone && p.decay==9 && p.color==12 && p.shape==0x74 && patch_controls(p)==n);
            assert(valid_patch(n,model)==(p.octave<3 && p.crush<=max_crush(tone)));
        }
    puts("FORMAT 17 model IDs, patch controls and incompatible format rejection OK");
    puts("All 64 song rows round-trip and malformed orders rejected");
    puts("511 torn prefixes, readback failure, replaced media, FAT mismatch, bounds and sequence wrap OK");
}
