// The host allocates files. Opening the library pins their sector chains
// and contents. Recheck before writing, and commit the inactive copy last.
#ifdef __arm__
#define LIB_RAM __attribute__((section(".samples"),aligned(32)))
#else
#define LIB_RAM
#endif
enum { PRESETS_PER_SECTOR=8, PRESET_STRIDE=52, PRESET_SIDE=USER_PRESETS/PRESETS_PER_SECTOR };
_Static_assert(sizeof(Patch)==8 && 16+PRESETS_PER_SECTOR*PRESET_STRIDE<508,"preset sector");
static Sector songs[DEMO_FIRST-1][PAGES] LIB_RAM, patches[2*PRESET_SIDE] LIB_RAM;
static Sector demo_cache[PAGES] LIB_RAM;
static uint32_t book_lba[LIB_FILES][PAGES] LIB_RAM;
static int best[LIB_FILES];
static uint32_t demo_crc[DEMO_COUNT];

static unsigned count_pages(unsigned i) { return i==8?2*PRESET_SIDE:PAGES; }
static Sector *book_image(unsigned i) { return i>=DEMO_FIRST?demo_cache:i==8?patches:songs[i]; }
static uint32_t demo_checksum(void) { return crc32((const uint8_t *)demo_cache,sizeof demo_cache); }
static int book_map(unsigned i,uint32_t *map) {
    char name[]="SONG01  BIN";
    if (i>=DEMO_FIRST) {
        char demo[]="DEMO01  BIN";
        demo[5]='1'+i-DEMO_FIRST;
        return locate(demo,PAGES,map)==1;
    }
    name[5]='1'+i;
    return locate(i==8?"PATCHES BIN":name,count_pages(i),map)==1;
}
static const uint8_t *preset_record(const Sector *side,unsigned slot) {
    return side[slot/PRESETS_PER_SECTOR].data+16+(slot%PRESETS_PER_SECTOR)*PRESET_STRIDE;
}
static int presets_valid(const Sector *s,unsigned side) {
    for (unsigned j=0;j<PRESET_SIDE;++j) {
        const uint8_t *p=s[j].data;
        if (!same(p,"BYTONE02",8) || p[8]!=side*PRESET_SIDE+j ||
            s[j].words[3]!=s[0].words[3] || checksum(p)!=s[j].words[127]) return 0;
    }
    for (unsigned i=0;i<USER_PRESETS;++i) {
        const uint8_t *r=preset_record(s,i);
        if (!title_valid(r) || r[8]>=MODELS || r[9]>2 || r[10]>15 ||
            r[11]>max_crush(r[8]) || r[12]>7 || r[13]>15 || r[14]>15 ||
            r[16]>3 || r[17]>128 || r[18]>128) return 0;
    }
    return 1;
}
static void book_index(unsigned i) {
    Sector *s=book_image(i);
    unsigned half=count_pages(i)/2;
    int a=i==8?presets_valid(s,0):complete(s,0);
    int b=i==8?presets_valid(s+half,1):complete(s+half,1);
    unsigned diff=s[half].words[3]-s->words[3];
    best[i]=-1;
    if (!a && !b) return;
    best[i]=!a || (b && diff && diff<0x80000000u);
    if (i>=DEMO_FIRST) demo_crc[i-DEMO_FIRST]=demo_checksum();
    s+=best[i]*half;
    if (i==8) {
        for (unsigned j=0;j<USER_PRESETS;++j) {
            const uint8_t *r=preset_record(s,j);
            Preset *p=&library.user[j];
            __builtin_memcpy(p->name,r,8);
            p->name[8]=0;
            __builtin_memcpy(&p->patch,r+8,sizeof p->patch);
            p->filter=r[16]; p->cutoff=r[17]; p->resonance=r[18];
            __builtin_memcpy(p->wave,r+20,WAVE_POINTS);
        }
        library.patch_ready=1;
        return;
    }
    SongFile *f=&library.file[i];
    *f=(SongFile){.ready=1,.rows=s->data[ORDER],.bpm=s->data[10],.scenes=s->data[2]};
    for (unsigned j=0;j<8;j++) f->name[j]=s[24+j/4].data[502+j%4];
    for (unsigned j=0;j<f->rows;++j) f->bars+=1+((s->data[ORDER+2+2*j]>>2)&15);
    if (!title_valid((uint8_t *)f->name)) f->ready=0;
}
static void book_scan(void) {
    unsigned present=0,conflict=0;
    for (unsigned i=0;i<LIB_FILES;i++) {
        best[i]=-1;
        if (!book_map(i,book_lba[i])) continue;
        present|=1u<<i;
        for (unsigned k=0;k<count_pages(i);k++) {
            uint32_t x=book_lba[i][k];
            for (unsigned j=0;j<PAGES;j++) if (address[j]==x) conflict|=1u<<i;
            for (unsigned j=0;j<i;j++) if (present&(1u<<j))
                for (unsigned n=0;n<count_pages(j);n++)
                    if (book_lba[j][n]==x) conflict|=(1u<<i)|(1u<<j);
        }
    }
    for (unsigned i=0;i<LIB_FILES;i++) if ((present&~conflict)&(1u<<i)) {
        Sector *s=book_image(i);
        unsigned j=0;
        while (j<count_pages(i) && sd_read(book_lba[i][j],s+j)) ++j;
        if (j==count_pages(i)) book_index(i);
    }
}
static int unchanged(unsigned i) {
    uint32_t map[PAGES];
    Sector tmp;
    Sector *s=book_image(i);
    if (best[i]<0 || !book_map(i,map)) return 0;
    if (i>=DEMO_FIRST) {
        for (unsigned j=0;j<PAGES;++j)
            if (map[j]!=book_lba[i][j] || !sd_read(map[j],&s[j])) return 0;
        return demo_checksum()==demo_crc[i-DEMO_FIRST] && complete(s+best[i]*BANK_SIDE,best[i]);
    }
    for (unsigned j=0;j<count_pages(i);j++)
        if (map[j]!=book_lba[i][j] || !sd_read(map[j],&tmp) || !same(s+j,&tmp,512)) return 0;
    return 1;
}
static int book_write(Machine *m,unsigned i) {
    if (i>8) return 0;
    unsigned slot=library.index,side=1-best[i],half=count_pages(i)/2;
    Sector *s=book_image(i);
    unsigned seq=s[best[i]*half].words[3]+1;
    if (i==8) {
        Sector *dst=patches+side*half;
        for (unsigned j=0;j<half;++j) {
            dst[j]=patches[best[i]*half+j];
            dst[j].data[8]=side*half+j;
            dst[j].words[3]=seq;
        }
        uint8_t *r=dst[slot/PRESETS_PER_SECTOR].data+16+(slot%PRESETS_PER_SECTOR)*PRESET_STRIDE;
        const Pattern *pattern=current(m);
        const Patch *patch=patch_at(current(m),m->cursor);
        __builtin_memset(r,0,PRESET_STRIDE);
        __builtin_memcpy(r,library.text,8);
        __builtin_memcpy(r+8,patch,sizeof *patch);
        r[16]=pattern->motion.filter;
        r[17]=pattern->motion.mod[CUTOFF][m->cursor];
        r[18]=pattern->motion.mod[RESONANCE][m->cursor];
        if (patch->tone==WTAB) __builtin_memcpy(r+20,m->waves[patch->color&(WAVES-1)],WAVE_POINTS);
        for (unsigned j=0;j<half;++j) dst[j].words[127]=checksum(dst[j].data);
        if (!presets_valid(dst,side)) return 0;
    } else {
        if (m->song.length>SONG_ROWS) return 0;
        for (unsigned j=0;j<half;j++) encode(m,s+half*side+j,half*side+j,seq);
        for (unsigned j=0;j<2;j++) {
            Sector *p=s+half*side+24+j;
            __builtin_memcpy(p->data+502,library.text+4*j,4);
            p->words[127]=checksum(p->data);
        }
        if (!complete(s+half*side,side)) return 0;
    }
    for (unsigned j=half;j--;) {
        unsigned k=side*half+j;
        Sector check;
        if (!sd_write(book_lba[i][k],s+k) || !sd_read(book_lba[i][k],&check) ||
            !same(&check,s+k,512)) return 0;
    }
    book_index(i);
    return best[i]==(int)side;
}
static void book_open(Machine *m,int blank) {
    unsigned model=m->model,col=m->column5,state=m->storage;
    uint8_t device[sizeof m->device];
    __builtin_memcpy(device,&m->device,sizeof device);
    __builtin_memset(m,0,sizeof *m);
    machine_init(m);
    if (!blank) {
        unsigned i=library.index+(library.page==DEMO_VIEW?DEMO_FIRST:0);
        for (unsigned t=0;t<TRACKS;t++) decode(m,book_image(i)+best[i]*BANK_SIDE+t,t);
    }
    __builtin_memcpy(&m->device,device,sizeof device);
    m->model=model; m->column5=col;
    m->storage=state==SD_SAVED?SD_OK:state;
    m->changed=1;
    for (unsigned i=0;i<8;i++) sample_render(i,&m->cuts[i],0);
    library.page=0;
}
void library_io(Machine *m,int muted) {
    Library *l=&library;
    unsigned op=l->action;
    l->action=LIB_IDLE; l->mode=LIB_BROWSE;
    if (!op || !l->page) return;
    if (m->playing || !muted || m->midi || !m->home ||
        l->index>=library_count(l->page)) {
        l->message=LIB_LOCKED; return;
    }
    if (l->page==SAMPLES_VIEW) {
        if (op==LIB_SCAN_TAKES) {
            int result=storage_list_takes();
            l->message=result>0?LIB_OK:result==0?LIB_TAKES_MISSING:LIB_ERROR;
        } else if (op==LIB_USE_TAKE) {
            int result=storage_use_take(l->index,l->pc_slot);
            if (result==1) { sample_use_archive(m,l->pc_slot); l->page=0; }
            else l->message=result==0?LIB_MIC_MISSING:LIB_ERROR;
        }
        return;
    }
    if (l->page==DEMO_VIEW && (op!=LIB_SCAN && op!=LIB_READ)) {
        l->message=LIB_LOCKED; return;
    }
    if (op==LIB_CLEAR) { book_open(m,1); return; }
    if (!sd_ready() || (m->storage!=SD_OK && m->storage!=SD_SAVED && m->storage!=SD_RECOVER)) {
        l->message=LIB_NOSD; return;
    }
    if (op==LIB_SCAN) {
        book_scan();
        if (l->quick && l->page==FILES_VIEW) {
            l->quick=0;
            for (unsigned j=0;j<8;j++) if (l->file[j].ready && !l->file[j].name[0]) {
                l->index=j; library_key(m,1ull<<X); break;
            }
        }
        return;
    }
    unsigned i=l->page==PATCH_VIEW?8:l->index+(l->page==DEMO_VIEW?DEMO_FIRST:0);
    if (l->page==FACTORY_VIEW || !(i==8?l->patch_ready:l->file[i].ready)) return;
    if (unchanged(i)) {
        if (op==LIB_READ && i!=8 && l->file[i].name[0]) { book_open(m,0); return; }
        if (op==LIB_WRITE && l->text[0] && title_valid((uint8_t *)l->text) && book_write(m,i)) {
            l->message=LIB_SAVED; return;
        }
    }
    l->message=LIB_ERROR;
    if (i==8) l->patch_ready=0;
    else l->file[i].ready=0;
}
