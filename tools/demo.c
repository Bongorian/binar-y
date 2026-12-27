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
  {{WIRE,1,4,1,3,0,0,0},"..........0....7","...0......7..5.."}}
};
static const char *names[]={"PRESS","RIVET","BREACH","SPLIT"};
static Machine m,loaded;
static Sector pages[BANK_SECTORS],*disk;
static size_t sectors;
static unsigned writes;
int sd_ready(void){return disk!=NULL;}
int sd_read(uint32_t n,Sector *s){ assert(n<sectors); *s=disk[n]; return 1; }
int sd_write(uint32_t n,const Sector *s){ assert(n<sectors); disk[n]=*s; ++writes; return 1; }

static void voice_line(unsigned song,unsigned t,unsigned side){
    const Line *l=&scores[song][t];
    Pattern *p=&m.bank[t][2*song+side];
    p->live=l->patch;
    Motion *v=&p->motion;
    const char *seq=side?l->b:l->a;
    assert(strlen(seq)==16);
    v->rhythm.seed=17*song+t;
    if(t==2 || t==6) v->swing=(int[]){4,7,2,10}[song];
    if(song==1 && t==2) v->rhythm.length=5;
    if(song==1 && t==5) v->rhythm.pulses=13;
    if(t==4 || (t==5 && song==2)){
        v->filter=t==4?1:2; v->heat=side?9:4;
        v->wave=song; v->rate=side?3:1;
    }
    for(unsigned i=0;i<16;++i){
        if(v->filter){
            v->mod[0][i]=36+(i*7+song*19+side*32)%81;
            v->mod[1][i]=side?84:54;
            v->mod[2][i]=side?46:24;
        }
        if(seq[i]=='.')continue;
        p->note[i]=1+(seq[i]<='9'?seq[i]-'0':seq[i]-'A'+10);
        v->lane[0][i]=t==0?((i%4)?88:127):t==2?((i%4==2)?112:64):88+((i*13+t*5)%38);
        if(t==3 && i%4==0)v->time[i]=2;
        if(t==6 && i)v->time[i]=30; // -2
        if(t==4 && i && p->note[i-1]) v->time[i]=SLIDE<<5;
        if(t==1 && song==1 && i==1)v->time[i+1]=TIE<<5;
        if(t==4 || t==7) v->dual[i]=side?(i*3+song)%13:i%5;
        if(t==0 && side && i%4) {
            p->locks|=1u<<i;
            p->stored[i]=p->live;
            p->stored[i].drive=p->live.drive>2?p->live.drive-2:0;
        }
        Trigger *tr=&v->rhythm.step[i];
        if(t==7 && i>=14)tr->condition=PERIODIC+1;
        if(t==6 && i>5)tr->skip=side?20:38;
        if(side && t==3 && i>=14)tr->extra=song+1;
        if(side && t==2 && i==4 && song==1)tr->extra=1;
        if(side && t==6 && i==14 && song==2)tr->extra=5;
    }
}
static void compose(unsigned count){
    machine_init(&m);
    m.bpm=140;
    m.fx=(Effects){3,3,1,1,0,0xa0,{1,1,1,2,3,4,2,5}};
    for(unsigned t=0;t<8;++t)m.tracks[t].level=(int[]){16,10,5,8,7,6,5,5}[t];
    m.song=(Song){.mode=1,.loop=1,.length=24};
    for(unsigned s=0;s<count;++s){
        for(unsigned side=0;side<2;++side){
            for(unsigned t=0;t<8;++t)voice_line(s,t,side);
            Scene *a=&m.scenes.bank[2*s+side];
            for(unsigned t=0;t<8;++t)a->slot[t]=s*2+side;
            a->fx=m.fx;
            a->fx.steps=(int[]){3,2,3,4,2,1,4,3}[2*s+side];
            a->fx.feedback=side?5:3;
            a->fx.drive=1+(s==2)+side;
            a->fx.comp=1+(s==2);
            a->fx.enabled=side?0xf8:0xa0;
        }
        // Each order is four bars. Hybrid rows exchange voices bit by bit.
        static const unsigned mix[4][8]={
            {0,0x04,0x50,0xb0,0xc6,0xff,0x7a,0x80},
            {0,0x61,0x2e,0xff,0x99,0x7f,0xff,0x28},
            {0,0x52,0xff,0x1b,0x68,0xff,0xf7,0x40},
            {0,0x22,0x54,0x80,0xff,0x41,0xbd,0x0c}};
        static const unsigned cuts[4][8]={
            {0,0xa0,0,0x03,0,0,0,0xb0},
            {0,0x88,0,0,0x05,0,0,0xd2},
            {0,0,0,0x83,0x02,0,0,0xf8},
            {0,0xc0,0,0x0b,0,0x20,0,0x52}};
        for(unsigned j=0;j<8;++j){
            Entry *e=&m.song.row[s*8+j];
            unsigned bits=mix[s][j];
            e->bars=4;
            if(bits==0 || bits==255) e->scene=2*s+1+(bits==255);
            else {
                e->silent=cuts[s][j];
                for(unsigned t=0;t<8;++t){
                    unsigned pattern=bits&(1<<t)?15:0;
                    if(t>=3 && j<7) pattern^=(t==4?12:8);
                    e->part[t]=(Part){s,pattern|(pattern<<4)};
                }
            }
        }
    }
    m.scenes.used=63;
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
static void listen(const char *path){
    FILE *f=fopen(path,"wb");assert(f);
    uint32_t out[128];
    unsigned frames=0,peak=0,maxvoices=0;
    edit(&loaded,1u<<V);
    // At 140 BPM every 4-bar order occupies exactly 302400 frames.
    const unsigned duration=302400u*loaded.song.length;
    while(frames<duration){
        unsigned n=128;
        assert(loaded.song.pos==frames/302400);
        render(&loaded,out,n);
        if(loaded.voices>maxvoices)maxvoices=loaded.voices;
        for(unsigned j=0;j<n;++j){
            int a=(int16_t)out[j];
            assert(a==(int16_t)(out[j]>>16) && abs(a)<=1024);
            if((unsigned)abs(a)>peak)peak=abs(a);
        }
        assert(fwrite(out,4,n,f)==n);
        frames+=n;
    }
    assert(loaded.playing && !loaded.song.pos && !loaded.song.pass && !loaded.step);
    if(loaded.song.length==24 || loaded.song.row[0].scene==5)assert(maxvoices==8);
    assert(peak && !fclose(f));
    printf("%s: loop %u frames, peak %u, simultaneous voices %u\n",path,frames,peak,maxvoices);
}
static void check_card(const char *path){
    FILE *f=fopen(path,"rb");assert(f);
    assert(!fseek(f,0,SEEK_END));sectors=ftell(f)/512;rewind(f);
    disk=malloc(sectors*512);assert(disk);
    assert(fread(disk,512,sectors,f)==sectors && !fclose(f));
    for(int model=4;model<=5;++model){
        loaded=(Machine){.model=model};machine_init(&loaded);storage_load(&loaded);
        assert(loaded.storage==SD_OK && loaded.song.mode && loaded.song.length==24 && !loaded.playing);
        for(unsigned j=0;j<3;++j){
            if(j)edit(&loaded,1u<<I);
            assert(loaded.song.pos==j*8);
            check_tracks(j);
            edit(&loaded,1u<<UP);
            assert(loaded.scenes.current==2*j+1);
            edit(&loaded,1u<<V);
        }
        edit(&loaded,1u<<Y);edit(&loaded,1u<<Y);
        unsigned expected=loaded.bpm+5;
        loaded.bpm=expected;writes=0;
        assert(request_save(&loaded,1));storage_save(&loaded);
        assert(loaded.storage==SD_SAVED && writes==48);
        Machine boot={0};machine_init(&boot);storage_load(&boot);
        assert(boot.storage==SD_OK && boot.bpm==expected);
        assert(!memcmp(loaded.bank,boot.bank,sizeof boot.bank));
        assert(!memcmp(&loaded.song,&boot.song,sizeof boot.song));
    }
    free(disk);puts("SH4/5 demo FAT reload, selection, 24 solo tracks and save/reboot OK");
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

int main(int argc,char **argv){
    if(argc==2){check_card(argv[1]);return 0;}
    compose(3);
    write_bank("build/demos/SET.BIN");
    listen("build/demos/SET.raw");
    compose(4);
    Machine full=m;
    for(unsigned s=0;s<4;++s){
        // Only one pair and two scenes per song. Leave room for variations.
        m=(Machine){0};machine_init(&m);m.bpm=140;m.fx=full.fx;
        m.scenes.used=3;
        for(unsigned t=0;t<8;t++){
            m.tracks[t].level=full.tracks[t].level;
            for(unsigned b=0;b<2;b++){
                m.bank[t][b]=full.bank[t][s*2+b];
                m.scenes.bank[b].fx=full.scenes.bank[s*2+b].fx;
                m.scenes.bank[b].slot[t]=b;
            }
        }
        char path[64];
        m.song=(Song){.mode=1,.loop=1,.length=8};
        memcpy(m.song.row,full.song.row+s*8,8*sizeof(Entry));
        for(unsigned j=0;j<8;j++){
            Entry *e=m.song.row+j;
            if(e->scene)e->scene-=2*s;
            else for(unsigned t=0;t<8;t++)e->part[t].pair=0;
        }
        snprintf(path,sizeof path,"build/demos/%s.BIN",names[s]);write_bank(path);
        check_tracks(s);
        snprintf(path,sizeof path,"build/demos/%s.raw",names[s]);listen(path);
    }
    export_kit();
}
