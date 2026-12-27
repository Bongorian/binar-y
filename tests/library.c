// Run against a private RAM copy of the generated card, never a device.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/storage.c"
static unsigned char disk[68157440];
static unsigned writes,cut,allowed;
int sd_ready(void) { return 1; }
int sd_read(uint32_t block,Sector *s) {
    assert(block<sizeof(disk)/512);
    memcpy(s,disk+block*512,512); return 1;
}
int sd_write(uint32_t block,const Sector *s) {
    unsigned hit=0;
    if (allowed==9) {
        for (unsigned i=mic_offset(0,0);i<mic_offset(1,0);++i) hit|=mic_lba[i]==block;
    } else if (allowed==10) {
        for (unsigned i=0;i<mic_offset(2,0);++i) hit|=take_lba[i]==block;
    } else for (unsigned i=0;i<count_pages(allowed);i++) hit|=book_lba[allowed][i]==block;
    assert(hit);
    memcpy(disk+block*512,s,++writes==cut?132:512);
    return 1;
}
static Machine m;
static void scan_files(void) {
    m.home=1;
    library=(Library){.page=FILES_VIEW,.action=LIB_SCAN};
    library_io(&m,1);
    for (unsigned i=0;i<8;i++) assert(library.file[i].ready);
    assert(library.patch_ready);
}
static void key(int k) { library_key(&m,1ull<<k); }
static void save(void) {
    key(X); key(V); key(KEY_B); key(B_OR_M); key(P);
    assert(!strcmp(library.text,"VBMP"));
    key(ENTER);
    assert(!library.action && library.mode==LIB_REPLACE);
    key(ENTER);
    assert(library.action==LIB_WRITE);
    library_io(&m,1);
}
int main(int argc,char **argv) {
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");
    assert(f && fread(disk,1,sizeof disk,f)==sizeof disk); fclose(f);
    machine_init(&m); storage_load(&m); m.model=5; m.column5=1;
    scan_files();
    Machine factory={0};
    machine_init(&factory);
    if (!m.song.length) assert(!memcmp(m.waves,factory.waves,sizeof m.waves));
    for(unsigned i=0;i<8;i++)assert(library.file[i].ready && !library.file[i].name[0]);
    const char *titles[DEMO_COUNT]={"PRESS","RIVET","BREACH","SPLIT","CINDER","BASALT","SHIVER","VOLTAGE"};
    for(unsigned i=0;i<DEMO_COUNT;i++) {
        scan_files();key(LEFT);assert(library.page==DEMO_VIEW);
        assert(library_touch(&m,LIB_X+8,LIB_TAB_Y+8,1) && library.page==DEMO_VIEW);
        assert(library_touch(&m,LIB_X+8,LIB_LIST_Y+10+i*LIB_ROW_H,1) && library.index==i);
        assert(!strcmp(library.file[DEMO_FIRST+i].name,titles[i]));
        assert(library.file[DEMO_FIRST+i].bars>=80);
        key(X);assert(!library.mode);
        library.action=LIB_WRITE;library_io(&m,1);assert(!writes && library.message==LIB_LOCKED);
        scan_files();key(LEFT);library.index=i;key(ENTER);key(ENTER);library_io(&m,1);
        assert(!m.home && m.song.length==12 && m.scenes.used==255 && !writes);
        if (i==0) assert(factory_match(m.bank[0][0].live)==0 && factory_match(m.bank[4][0].live)==1);
        assert(complete(demo_cache,0) && complete(demo_cache+BANK_SIDE,1));
    }
    scan_files(); key(LEFT); library.index=DEMO_COUNT-1;
    unsigned last_demo=DEMO_FIRST+DEMO_COUNT-1;
    unsigned byte=512*book_lba[last_demo][34]+71;
    disk[byte]^=1;
    key(ENTER); key(ENTER); library_io(&m,1);
    assert(m.home && !writes && library.message==LIB_ERROR);
    disk[byte]^=1;
    m.home=1;library=(Library){.page=FILES_VIEW,.quick=1,.action=LIB_SCAN};
    library_io(&m,1);assert(library.mode==LIB_NAME && library.index==0);
    key(BACK);scan_files();
    assert(!library.file[7].name[0] && !writes);
    key(X); key(T_OR_U); key(SPACE5); key(Q); key(W); key(ENTER);
    assert(!strcmp(library.text,"U QW") && library.mode==LIB_REPLACE);
    key(BACK);
    assert(!library.action && library.mode==LIB_BROWSE);
    key(C); key(BACK);
    assert(!library.action && !writes && !m.playing && library.mode==LIB_BROWSE);
    m.device.calibrated=1; m.device.xy[2]=1337;
    m.bpm=165; current(&m)->note[2]=9;
    allowed=library.index=7;
    save();
    assert(writes==48 && library.message==LIB_SAVED);
    m.bpm=145;
    scan_files(); library.index=7;
    assert(!strcmp(library.file[7].name,"VBMP"));
    cut=96;
    save();
    assert(library.message==LIB_ERROR);
    scan_files();
    library.index=7;
    assert(library.file[7].bpm==165);
    unsigned prior_writes=writes;
    m.home=1;
    library.page=0;
    assert(!panel_key(&m,1ull<<C,1) && library.mode==LIB_NEW && !library.action);
    key(BACK);
    assert(!library.page && m.home && m.bpm==145 && writes==prior_writes);
    scan_files();
    assert(library_touch(&m,LIB_NEW_X+8,LIB_NEW_Y-8,1) && library.mode==LIB_NEW);
    assert(!library_touch(&m,40,445,1) && !library.action);
    mic_slots=2;
    mic_pcm[1][542]=1637;
    key(ENTER); library_io(&m,1);
    assert(!m.home && !m.song.length && m.bpm==120 && m.changed);
    assert(writes==prior_writes && mic_slots==2 && mic_pcm[1][542]==1637);
    scan_files(); library.index=7;
    key(ENTER); key(ENTER); library_io(&m,1);
    assert(m.bpm==165 && m.device.xy[2]==1337 && m.column5 && current(&m)->note[2]==9);
    scan_files(); key(LEFT); key(LEFT); key(ENTER);
    assert(!m.home && current(&m)->live.tone==DEEP);
    scan_files(); key(RIGHT); allowed=8;
    key(UP); assert(library.index==15);
    current(&m)->live=(Patch){WTAB,1,5,0,0,11,3,0x65};
    m.waves[3][11]=-87;
    current(&m)->motion.filter=2;
    current(&m)->motion.mod[CUTOFF][m.cursor]=77;
    current(&m)->motion.mod[RESONANCE][m.cursor]=49;
    save();
    assert(library.message==LIB_SAVED && writes==98);
    cut=writes+2;
    current(&m)->live.shape=0x99;
    save(); assert(library.message==LIB_ERROR);
    cut=0;
    unsigned preset_writes=writes;
    scan_files(); key(RIGHT);
    key(UP);
    assert(!strcmp(library.user[15].name,"VBMP"));
    current(&m)->live.tone=SYNC;
    current(&m)->motion.filter=0;
    m.waves[3][11]=0;
    key(ENTER);
    Patch saved=current(&m)->live;
    assert(saved.tone==WTAB && saved.decay==11 && saved.shape==0x65 && m.waves[saved.color][11]==-87);
    assert(m.waves[3][11]==0 && current(&m)->motion.filter==2 &&
           current(&m)->motion.mod[CUTOFF][m.cursor]==77 && current(&m)->motion.mod[RESONANCE][m.cursor]==49);
    scan_files(); key(RIGHT);
    library.action=LIB_WRITE; m.playing=1;
    library_io(&m,1); assert(writes==preset_writes && library.message==LIB_LOCKED);
    m.playing=0; scan_files(); library.index=7;
    disk[512*book_lba[7][4]+53]^=1;
    save(); assert(writes==preset_writes && library.message==LIB_ERROR);
    for (unsigned i=0;i<PAGES;i++) assert(!memcmp(disk+512*address[i],&original[i/BANK_SIDE][i%BANK_SIDE],512));
    static WorkTransfer w;
    m.cursor=13; m.changed=1;
    mic_slots=2;mic_pcm[1][542]=1637;
    assert(stage_work(&m,&w));
    static Machine copy;
    copy.model=5; copy.storage=SD_OK;
    mic_slots=1;mic_pcm[0][470]=143;mic_pcm[1][542]=0;
    assert(resume_work(&copy,&w));
    assert(copy.changed && copy.cursor==13 && copy.bpm==m.bpm && copy.model==5);
    assert(mic_slots==3 && mic_pcm[0][470]==143 && mic_pcm[1][542]==1637 && writes==preset_writes);
    assert(!memcmp(m.bank,copy.bank,sizeof m.bank));
    w.bank[7].data[77]^=1;
    assert(!resume_work(&copy,&w) && copy.cursor==13);
    allowed=9;
    unsigned prior=writes;
    for (unsigned i=0;i<PCM_POINTS;++i) take_pcm[i]=i%503;
    assert(storage_mic(0,take_pcm)==1 && writes==prior+MIC_SIDE);
    mic_slots=0;
    read_mics();
    assert(mic_slots==1 && !memcmp(take_pcm,mic_pcm[0],sizeof take_pcm));
    take_pcm[80]=-2048;
    cut=writes+1;
    assert(storage_mic(0,take_pcm)==-1);
    read_mics();
    assert(mic_pcm[0][80]==80);
    cut=writes+MIC_SIDE;
    assert(storage_mic(0,take_pcm)==-1);
    read_mics();
    assert(mic_pcm[0][80]==80);
    cut=0;
    assert(storage_mic(0,take_pcm)==1);
    read_mics();
    assert(mic_pcm[0][80]==-2048 && !memcmp(take_pcm,mic_pcm[0],sizeof take_pcm));
    puts("MIC.BIN: save, reboot, torn data/header recovery and isolated writes OK");
    allowed=10;
    const char knock[9]="KNOCK",snap[9]="SNAP",broken[9]="BROKEN";
    assert(storage_list_takes()==1 && named_takes[0].ready && !named_takes[0].name[0]);
    assert(storage_save_take(0,knock,take_pcm)==1);
    take_pcm[80]=896;
    assert(storage_save_take(1,snap,take_pcm)==1);
    cut=writes+MIC_SIDE;
    assert(storage_save_take(1,broken,take_pcm)==-1);
    cut=0;
    assert(storage_list_takes()==1 && !strcmp(named_takes[0].name,"KNOCK") &&
           !strcmp(named_takes[1].name,"SNAP"));
    m.home=1;
    library=(Library){.page=SAMPLES_VIEW,.index=1};
    key(ENTER);
    assert(library.mode==LIB_CHOOSE_PC && !library.action);
    assert(library_touch(&m,470,270,1) && library.pc_slot==0);
    key(ENTER);
    allowed=9;
    library_io(&m,1);
    assert(!library.page && m.sound_page && current(&m)->live.tone==TONES);
    assert((m.cuts[0].flags&MIC_CUT) && mic_pcm[0][80]==896 && !strcmp(mic_name[0],"SNAP"));
    memset(mic_name,0,sizeof mic_name);
    read_mics();
    assert(!strcmp(mic_name[0],"SNAP"));
    puts("TAKES.BIN: multiple names, incomplete replacement recovery, PC selection and persisted name OK");
    puts("Eight protected demos, quick name, RAM-only handoff and damaged transfer rejection OK");
    puts("Library: named song, torn commit, new/load, device calibration, preset reuse, stale media and work file isolation OK");
}
