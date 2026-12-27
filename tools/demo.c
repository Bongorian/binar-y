// Original binar-y scores. Compile on the host only. Use firmware encoding,
// playback and FAT routines, with all writes confined to a private RAM disk.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "../src/storage.c"

typedef struct { Patch patch; const char *a,*b; } Line;
// Chromatic C..B = 0..B, '.' = rest. Rows are T1..T8.
static const Line scores[][8]={
 { // PRESS / four-on-the-floor, short sub replies and a dry logic lead
  {{DEEP,1,6,0,0,0,8,0},"0...0...0...0...","0...0...0..00..."},
  {{SUB,1,3,0,4,0,9,0}, "..0...3..0....7.","..0..5.3..7..31."},
  {{HAT,2,3,0,2,0,0,0}, "..7...5...7...5.","..7.5.5...7..75."},
  {{CLAP,1,6,0,4,0,0,0},"....0.......0...","....0.......0.2."},
  {{GRIT,1,6,0,4,2,10,0x05},".0...3.5.0...7..",".0.3...5.8..73.."},
  {{WIRE,2,3,0,2,0,2,0},".......7......3.","...3...7...5..7."},
  {{BEND,1,4,0,3,0,0,0},"...7......5.....","...7...5...3...."},
  {{PLUK,2,4,0,2,0,0,0},"...........7..3.","...3..57...7..3."}},
 { // RIVET / uneven heavy strikes, a five-step hat and a thirteen-step pluck
  {{DEEP,1,12,0,0,0,6,0},"1...1..1..1.1...","1..1..1...1.1..1"},
  {{GRIT,0,5,0,4,0,11,0},".1...1..1...4.1.",".1..14..8..41.1."},
  {{HAT,2,4,1,2,0,1,0}, "7.1......4.1....","7.1.8..........."},
  {{SNAR,1,6,1,4,0,0,0},"....1.......1..4","....1..4....1.41"},
  {{BELL,1,5,0,3,0,0,0},"..1..8.1...4....","1....8.1..41.8.."},
  {{PLUK,2,5,0,3,0,0,0},"..8.....4.....1.","..8..1..4....81."},
  {{KICK,2,3,0,2,0,0,0},"......4..4.....1","...8..4..4.8.1.."},
  {{ZAP,1,6,1,3,0,0,0}, "...........8....","1......4...8..1."}},
 { // BREACH / broken kick pattern, shifting logic stabs and a folded reply
  {{DEEP,1,13,0,0,0,7,0},"0..00..0..0.0...","0.0.0..00...0.0."},
  {{GRIT,0,7,1,5,2,14,0x05},".0...3..0..60..3","0.0..3..6..60..3"},
  {{HAT,2,5,0,3,0,3,0}, ".36..36..36..36.","3.6.336.3.6.3366"},
  {{CLAP,1,7,1,5,0,0,0},"....3.......3...","3...3..6....3.33"},
  {{FOLD,1,7,2,4,0,0,0},"0..3..6.0..3..6.","0.33..6.07.3..60"},
  {{SYNC,1,6,1,4,0,0,0},"....6...3......0","0...67..3..0..60"},
  {{SNAR,1,6,1,2,0,0,0},"...3.......3..3.","3..3.3..3..3.33."},
  {{ACID,2,6,1,3,0,0,0},".......0......3.","0.....03...6..30"}},
 { // SPLIT / sparse sub kick with room for bell and a dub delay
  {{DEEP,1,4,0,0,0,12,0},"0.....0...0.....","0..0....0....0.."},
  {{SUB,1,4,0,0,0,10,0},"..0..3..7..5....","..5...70...3..5."},
  {{HAT,2,3,0,2,0,0,0}, ".0..5.0..5..0.57","..5....7.0....5."},
  {{SNAR,1,4,0,4,0,0,0},"....0.......0...","....0..5....0.5."},
  {{BELL,1,4,0,7,0,0,0},"0...7..5...3..7.","..5..7...3.0...7"},
  {{VOW,1,4,0,6,0,0,0}, ".......3.....7..",".5...7.....3...."},
  {{GRIT,1,3,0,3,1,3,0},"...7..........5.",".....5..3......."},
  {{WIRE,1,4,1,3,0,0,0},"..........0....7","...0......7..5.."}},
 { // CINDER / sampled percussion against alternating acid and logic
  {{TONES,1,1,0,0,0,0,0},"0...0..0..0.0...","0..00..00..00.0."},
  {{ACID,0,8,0,4,2,11,0x02},".0.0..3.0.03.6.0","030..6.30306.5.0"},
  {{TONES+3,1,2,0,2,0,0,0},"..0...0...0...0.","0.0...00..0..000"},
  {{TONES+2,1,3,0,5,0,0,0},"....0...2...0...","...00..2....0.20"},
  {{GRIT,1,6,1,3,2,9,0x07},"...6.3...0...6..","0..6..30...6.430"},
  {{RUST,1,5,1,2,2,0,0},"......6......6..","..6..3..6...3.6."},
  {{PING,2,5,0,2,3,0,0},".....0....3.....","..7..0.6..3..0.."},
  {{BITE,1,6,0,5,0,8,0},"....3...6......3","3..6...3...6...0"}},
 { // BASALT / long distorted sub and hard-reset metal
  {{DEEP,1,10,0,0,0,12,0},"0.....0.0....0..","0....00.0..0.0.."},
  {{REES,0,7,0,0,1,8,0x24},".0..0..1...3..0.",".0.1...3..0.1..."},
  {{RUST,1,6,2,2,1,0,0},"..2...5...2...5.","..2.5.5...2..725"},
  {{SNAR,1,8,1,5,1,0,0},"........3.......","...3....3...3..5"},
  {{WTAB,0,7,0,6,2,3,0x27},".0.....1.3....1.","0.0..1.3..13..0."},
  {{VOW,1,5,0,4,3,0,0x03},"......1....3....","....3.1.3..0..1."},
  {{TONES+4,1,1,0,0,0,0,0},"...0.......0....","...0.0....0.0..."},
  {{WIRE,2,5,0,2,3,0,0},".....3......1...",".....3...13.1..0"}},
 { // SHIVER / doubled breakbeat, falling pitch and wavetable sparks
  {{KICK,0,6,0,0,2,2,0},"2.....2..2...2..","2..22..2..2.2..2"},
  {{BEND,0,7,0,4,5,0,0x02},".2...5...2..8..5","22..5..8..5..8.2"},
  {{HAT,2,4,1,2,0,3,0}, "5.2.5.2.5.2.5.2.","5.225.2.55.25.22"},
  {{TONES+1,1,3,0,4,1,0,0},"....0.......0...","....0..0....0.00"},
  {{WTAB,1,6,1,3,4,4,0x08},"..2...8...5...8.","2.85..8...55..82"},
  {{FOLD,0,8,1,5,0,0,0x03},".2.....5.8..2...","2...5..8..5...2."},
  {{CLAP,1,5,0,4,0,0,0},"....2...5...2...","2......52...2..5"},
  {{RAZR,1,7,1,2,2,0,0},"......8......5..","..8.5.....8..5.2"}},
 { // VOLTAGE / resonant sync, custom waves and clipped downbeats
  {{DEEP,1,11,0,0,0,7,0},"1...1...1...1...","1..11..11...1.1."},
  {{SYNC,0,8,0,5,1,0,0x03},".1.1..4..1..7..4",".14..7..1..74..1"},
  {{TONES+3,1,2,0,2,0,0,0},"..0...0...0...0.","..0.0.00..0..000"},
  {{CLAP,1,7,1,4,0,0,0},"....1.......1...","1...1..1....1.41"},
  {{WTAB,1,7,0,4,2,5,0x28},".1..4.7..1.4.7..","1.7..41...7.74.."},
  {{ACID,1,6,0,5,2,11,0},"...1....4...7...","1..4.7..1..74..1"},
  {{BELL,1,6,1,5,6,0,0x02},"......7....4....","....7.4....7..41"},
  {{GRIT,0,5,0,3,3,13,0x04},"...1.....4....7.","1..4...7..4..1.7"}}
};
static const char *const names[DEMO_COUNT]={"PRESS","RIVET","BREACH","SPLIT","CINDER","BASALT","SHIVER","VOLTAGE"};
static const uint8_t tempos[DEMO_COUNT]={150,160,168,135,175,144,180,147};
_Static_assert(sizeof scores/sizeof *scores==DEMO_COUNT,"demo scores");
static Machine m,loaded;
static Sector pages[BANK_SECTORS],*disk;
static size_t sectors;
static unsigned writes;
int sd_ready(void){return disk!=NULL;}
int sd_read(uint32_t n,Sector *s){ assert(n<sectors); *s=disk[n]; return 1; }
int sd_write(uint32_t n,const Sector *s){ assert(n<sectors); disk[n]=*s; ++writes; return 1; }

// Twelve phrases per song. Each entry selects a scene or mixes its A/B
// pair by track. The signed shift applies across each bar in the phrase.
typedef struct { uint8_t bars, scene, flip, cut; int8_t shift; } Phrase;
enum { PHRASES=12, SET_PHRASES=8, SET_SONGS=4 };
static const Phrase arrangement[DEMO_COUNT][PHRASES]={
    {{.bars=4},{.bars=8,.cut=0xe0},{.bars=12,.scene=1,.flip=0x06},{.bars=8,.scene=2,.flip=0x50,.cut=0x08},{.bars=4,.scene=3,.flip=0x40,.cut=0x09,.shift=-2},{.bars=12,.scene=3},{.bars=8,.scene=4,.flip=0xa0},{.bars=8,.scene=4,.cut=0x0a},
        {.bars=12,.scene=5,.flip=0x02,.shift=3},{.bars=8,.scene=6,.flip=0x48},{.bars=8,.scene=7},{.bars=4,.scene=1,.cut=0xa8}},
    {{.bars=4},{.bars=8,.scene=1,.flip=0x24,.cut=0x80},{.bars=8,.scene=2},{.bars=12,.scene=2,.flip=0x78},{.bars=4,.scene=3,.cut=0x49},{.bars=8,.scene=3,.flip=0x23,.shift=-2},{.bars=12,.scene=4},{.bars=8,.scene=5,.flip=0x40,.cut=0x04},
        {.bars=12,.scene=6,.flip=0x12,.shift=1},{.bars=8,.scene=7},{.bars=8,.scene=6,.flip=0xc0,.cut=0x20},{.bars=4,.scene=1,.flip=0x03,.cut=0x58}},
    {{.bars=4},{.bars=8,.scene=1},{.bars=8,.scene=2,.flip=0x78,.cut=0x04},{.bars=12,.scene=3},{.bars=4,.scene=4,.flip=0x88,.cut=0x03,.shift=-3},{.bars=8,.scene=4,.flip=0x26},{.bars=12,.scene=5},{.bars=8,.scene=5,.flip=0x13,.cut=0x20},
        {.bars=12,.scene=6,.flip=0x63,.shift=2},{.bars=12,.scene=7},{.bars=8,.scene=7,.flip=0x24},{.bars=4,.scene=1,.cut=0xf4}},
    {{.bars=4},{.bars=8,.cut=0x94},{.bars=8,.scene=1,.flip=0x30},{.bars=8,.scene=2,.flip=0x04,.cut=0x08,.shift=-2},{.bars=4,.scene=2,.cut=0x49},{.bars=12,.scene=3},{.bars=8,.scene=4,.flip=0x88,.cut=0x04},
        {.bars=8,.scene=5,.flip=0x30},{.bars=8,.scene=6,.flip=0x02,.shift=3},{.bars=8,.scene=6,.cut=0x30},{.bars=8,.scene=7},{.bars=4,.scene=4,.cut=0x2d}},
    {{.bars=4},{.bars=8,.flip=0x24,.cut=0x10},{.bars=8,.scene=1},{.bars=12,.scene=2,.flip=0x16},{.bars=8,.scene=3},{.bars=4,.scene=3,.cut=0xab},{.bars=12,.scene=4,.flip=0xa0,.shift=3},
        {.bars=8,.scene=5,.flip=0x18,.cut=0x02},{.bars=8,.scene=6,.flip=0x30},{.bars=12,.scene=7},{.bars=8,.scene=7,.flip=0x09,.shift=-2},{.bars=4,.cut=0x84}},
    {{.bars=4},{.bars=8,.flip=0x12,.cut=0xc0},{.bars=8,.scene=1},{.bars=8,.scene=2,.flip=0x02},{.bars=4,.scene=2,.cut=0x49,.shift=-3},{.bars=12,.scene=3},{.bars=8,.scene=4,.flip=0x32,.shift=2},
        {.bars=8,.scene=5,.cut=0x04},{.bars=12,.scene=6},{.bars=8,.scene=6,.flip=0x24},{.bars=12,.scene=7},{.bars=4,.cut=0xf0}},
    {{.bars=4},{.bars=8,.scene=1,.flip=0x04,.cut=0x10},{.bars=12,.scene=2},{.bars=8,.scene=3,.flip=0xc0,.cut=0x02},{.bars=4,.scene=3,.flip=0x08,.cut=0x45},{.bars=12,.scene=4,.flip=0xaa},{.bars=8,.scene=5},
        {.bars=12,.scene=5,.flip=0x08,.shift=3},{.bars=12,.scene=6,.flip=0x30},{.bars=12,.scene=7},{.bars=8,.scene=7,.flip=0x24,.cut=0x09},{.bars=4,.scene=1,.cut=0x98}},
    {{.bars=4},{.bars=8,.flip=0x10,.cut=0xa0},{.bars=8,.scene=1},{.bars=12,.scene=2,.flip=0x38,.shift=2},{.bars=4,.scene=3,.flip=0x02,.cut=0x49},{.bars=12,.scene=3},{.bars=8,.scene=4,.flip=0xa8},
        {.bars=8,.scene=5,.flip=0x02,.cut=0x18},{.bars=12,.scene=6,.shift=-2},{.bars=8,.scene=7},{.bars=8,.scene=6,.flip=0x68},{.bars=4,.cut=0x9c}}
};

static void voice_line(unsigned song,unsigned t,unsigned slot,unsigned variant) {
    const Line *l=&scores[song][t];
    Pattern *p=&m.bank[t][slot];
    p->live=l->patch;
    if (song==0 && (t==0 || t==4)) p->live=factory_preset[t==4].patch;
    unsigned side=slot&1;
    Motion *v=&p->motion;
    const char *seq=side?l->b:l->a;
    assert(strlen(seq)==16);
    v->rhythm.seed=(17*song+t+slot)%100;
    if(t==2 || t==6) v->swing=(uint8_t[]){4,7,2,10,5,11,1,4}[song];
    if(song==1 && t==2) v->rhythm.length=5;
    if(song==1 && t==5) v->rhythm.pulses=13;
    if(song==6 && t==7 && variant) v->rhythm.length=7;
    if(t==4 || (t==5 && song>=2)) {
        v->filter=t==4?1:2; v->heat=side?8:3;
        v->wave=song%4; v->rate=side?3:1;
    }
    if (variant>=2 && (t==1 || t==5 || t==7) && !is_pcm(p->live.tone)) {
        p->live.shape=(p->live.shape&0xf0)|(2+variant+side+song%3);
        if (t==7 && variant==3) p->live.tone=(uint8_t[]){VOW,RAZR,WTAB,PLUK,PING,BITE,WIRE,BEND}[song];
    }
    for(unsigned i=0;i<16;++i) {
        if(v->filter) {
            v->mod[0][i]=30+(i*7+song*19+side*32+23*variant)%87;
            v->mod[1][i]=side?76:48;
            v->mod[2][i]=side?43:20;
        }
        unsigned offset=variant && t>=2 && t!=3?(variant*3+t+side)&3:0;
        char note=seq[(i+offset)%16];
        if(note=='.' || (variant==1 && t>=5 && (i&3)==3)) continue;
        p->note[i]=1+(note<='9'?note-'0':note-'A'+10);
        v->lane[0][i]=t==0?(i%4?88:123):t==2?(i%4==2?112:64):88+((i*13+t*5)%38);
        if(t==3 && i%4==0) v->time[i]=2;
        if(t==6 && i) v->time[i]=30;
        if(t==4 && i && p->note[i-1]) v->time[i]=SLIDE<<5;
        if(t==1 && song==1 && i==1) v->time[i+1]=TIE<<5;
        if(t==4 || t==7) v->dual[i]=side?(i*3+song+variant)%13:i%5;
        if(t==0 && side && i%4) {
            p->locks|=1u<<i;
            p->stored[i]=p->live;
            p->stored[i].drive=p->live.drive>2?p->live.drive-2:0;
        }
        Trigger *tr=&v->rhythm.step[i];
        if(t==7 && i>=14) tr->condition=PERIODIC+1;
        if(t==6 && i>5) tr->skip=side?20:38;
        if(side && i>=14 && (t==3 || (t==2 && variant>1))) tr->extra=1+song%3;
        if(t==6 && i==14 && variant>=2) tr->extra=5;
    }
}
static void session(unsigned bpm) {
    m=(Machine){0};
    machine_init(&m);
    m.bpm=bpm;
    m.fx=(Effects){3,3,1,1,0,0xa0,{1,1,1,2,3,4,2,5}};
    for(unsigned t=0;t<TRACKS;++t) m.tracks[t].level=(uint8_t[]){16,11,5,8,7,6,5,5}[t];
    m.song=(Song){.mode=1,.loop=1};
    m.scenes.used=255;
}
static void voice_pair(unsigned song,unsigned pair,unsigned variant) {
    for (unsigned side=0;side<2;++side) {
        unsigned slot=2*pair+side;
        Scene *scene=&m.scenes.bank[slot];
        for (unsigned t=0;t<TRACKS;++t) {
            voice_line(song,t,slot,variant);
            scene->slot[t]=slot;
        }
        scene->fx=m.fx;
        scene->fx.steps=1+(song+slot)%4;
        scene->fx.feedback=side?5:3;
        scene->fx.drive=1+side+(song==2 || song==5);
        scene->fx.comp=1+(song==2 || song==6);
        scene->fx.enabled=side?0xf0:0xa0;
    }
}
static void phrase(Phrase part) {
    Entry *e=&m.song.row[m.song.length++];
    e->bars=part.bars;
    if (!part.flip && !part.cut) e->scene=part.scene+1;
    else {
        e->silent=part.cut;
        for (unsigned t=0;t<TRACKS;++t) {
            unsigned side=part.scene&1;
            unsigned sides=side?255:0;
            if (part.flip&(1u<<t)) sides^=0xcc;
            e->part[t]=(Part){part.scene/2,sides};
        }
    }
    for (unsigned bar=0;bar<part.bars;++bar) e->shift[bar]=part.shift;
}
static void compose_song(unsigned song) {
    session(tempos[song]);
    for (unsigned i=0;i<4;++i) voice_pair(song,i,i);
    if (song==6 || song==7) {
        int8_t *table=m.waves[song==6?4:5];
        for (int i=0;i<WAVE_POINTS;++i)
            table[i]=(i&8?40:-40)+(i*7-108)/2+((i%5)-2)*13;
    }
    for (unsigned i=0;i<PHRASES;++i) phrase(arrangement[song][i]);
}
static void compose_set(void) {
    session(150);
    for (unsigned song=0;song<SET_SONGS;++song) {
        voice_pair(song,song,0);
        for (unsigned j=0;j<SET_PHRASES;++j) {
            Phrase part=arrangement[song][j];
            part.bars=4;
            part.scene=2*song+(part.scene&1);
            phrase(part);
        }
    }
}
static void write_bank(const char *path){
    for(unsigned j=0;j<BANK_SECTORS;++j)encode(&m,&pages[j],j,0);
    loaded=(Machine){0}; machine_init(&loaded);
    assert(bank_restore(&loaded,pages,pages+BANK_SIDE)==0 && loaded.storage==SD_OK);
    assert(!memcmp(m.bank,loaded.bank,sizeof m.bank));
    assert(!memcmp(&m.song,&loaded.song,sizeof m.song));
    assert(!memcmp(m.scenes.bank,loaded.scenes.bank,sizeof m.scenes.bank));
    FILE *f=fopen(path,"wb");assert(f);
    assert(fwrite(pages,1,sizeof pages,f)==sizeof pages && !fclose(f));
}
static void check_tracks(unsigned s){
    // Solo each track from the first row using the same renderer.
    for(unsigned t=0;t<8;++t){
        Machine test=loaded;
        edit(&test,1u<<UP);
        test.muted=255^(1u<<t);
        unsigned energy=0;
        for(unsigned j=0;j<550;++j){
            uint32_t buf[128];render(&test,buf,128);
            for(unsigned k=0;k<128;++k) energy+=abs((int16_t)buf[k]);
        }
        if(!energy)fprintf(stderr,"%s T%u silent\n",names[s],t+1);
        assert(energy);
    }
}
static void listen(const char *name,FILE *manifest) {
    char path[64];
    snprintf(path,sizeof path,"build/demos/%s.BIN",name);
    write_bank(path);
    snprintf(path,sizeof path,"build/demos/%s.raw",name);
    FILE *f=fopen(path,"wb");
    assert(f);
    const unsigned ticks_per_bar=16u*STEP_TICKS;
    assert(ticks_per_bar%loaded.bpm==0);
    unsigned frames_per_bar=ticks_per_bar/loaded.bpm,bars=0,peak=0,maxvoices=0;
    edit(&loaded,1u<<V);
    for (unsigned row=0;row<loaded.song.length;++row) {
        unsigned length=loaded.song.row[row].bars;
        unsigned frames=length*frames_per_bar;
        bars+=length;
        assert(loaded.song.pos==row && !loaded.song.pass);
        while (frames) {
            uint32_t out[128];
            unsigned n=frames<128?frames:128;
            render(&loaded,out,n);
            if (loaded.voices>maxvoices) maxvoices=loaded.voices;
            for (unsigned j=0;j<n;++j) {
                int a=(int16_t)out[j];
                assert(a==(int16_t)(out[j]>>16) && abs(a)<=1024);
                if ((unsigned)abs(a)>peak) peak=abs(a);
            }
            assert(fwrite(out,sizeof out[0],n,f)==n);
            frames-=n;
        }
    }
    assert(loaded.playing && !loaded.song.pos && !loaded.song.pass && !loaded.step && !loaded.tick);
    assert(bars>=80 && peak && maxvoices>=4 && !fclose(f));
    fprintf(manifest,"%s %u %u %u\n",name,loaded.bpm,bars,bars*frames_per_bar);
    printf("%s: %u bars, %u BPM, peak %u, simultaneous voices %u\n",name,bars,loaded.bpm,peak,maxvoices);
}
static void check_card(const char *path){
    FILE *f=fopen(path,"rb");assert(f);
    assert(!fseek(f,0,SEEK_END));sectors=ftell(f)/512;rewind(f);
    disk=malloc(sectors*512);assert(disk);
    assert(fread(disk,512,sectors,f)==sectors && !fclose(f));
    for(int model=4;model<=5;++model){
        loaded=(Machine){.model=model};machine_init(&loaded);storage_load(&loaded);
        assert(loaded.storage==SD_OK && loaded.song.mode && loaded.song.length==SET_SONGS*SET_PHRASES && !loaded.playing);
        for(unsigned j=0;j<SET_SONGS;++j){
            if(j)edit(&loaded,1u<<I);
            assert(loaded.song.pos==j*SET_PHRASES);
            check_tracks(j);
            edit(&loaded,1u<<UP);
            assert(loaded.scenes.current==2*j+1);
            edit(&loaded,1u<<V);
        }
        for (unsigned j=1;j<SET_SONGS;++j) edit(&loaded,1u<<Y);
        assert(!loaded.song.pos);
        unsigned expected=loaded.bpm+5;
        loaded.bpm=expected;writes=0;
        assert(request_save(&loaded,1));storage_save(&loaded);
        assert(loaded.storage==SD_SAVED && writes==48);
        Machine boot={0};machine_init(&boot);storage_load(&boot);
        assert(boot.storage==SD_OK && boot.bpm==expected);
        assert(!memcmp(loaded.bank,boot.bank,sizeof boot.bank));
        assert(!memcmp(&loaded.song,&boot.song,sizeof boot.song));
    }
    free(disk);puts("SH4/5 demo FAT reload, selection, 32 solo tracks and save/reboot OK");
}

static void export_kit(void) {
    factory_kit();
    FILE *index=fopen("build/demos/kit-index.txt","w");
    assert(index);
    for (unsigned i=0;i<PCM_COUNT;++i) {
        char path[80];
        snprintf(path,sizeof path,"build/demos/PC%u.raw",i+1);
        FILE *f=fopen(path,"wb");
        assert(f && fwrite(pcm_data[i],sizeof pcm_data[i][0],pcm_length[i],f)==pcm_length[i] && !fclose(f));
        fprintf(index,"%u.wav  %s\n",i+1,factory_sample[i]);
    }
    assert(!fclose(index));
}

int main(int argc,char **argv) {
    if (argc==2) { check_card(argv[1]); return 0; }
    factory_kit();
    source_init();
    FILE *manifest=fopen("build/demos/index.txt","w");
    assert(manifest);
    compose_set();
    listen("SET",manifest);
    for (unsigned song=0;song<DEMO_COUNT;++song) {
        compose_song(song);
        listen(names[song],manifest);
        check_tracks(song);
    }
    assert(!fclose(manifest));
    export_kit();
}
