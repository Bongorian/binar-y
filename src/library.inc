// Keyboard titles are capped at eight printable, atlas-backed characters.
Library library;
const uint8_t library_tabs[LIB_TABS]={DEMO_VIEW,FILES_VIEW,PATCH_VIEW,SAMPLES_VIEW,FACTORY_VIEW};
const Preset factory_preset[FACTORY_COUNT]={
    {.name="TREMOR",.patch={DEEP,1,6,0,0,0,8,0}},        {.name="RIPSAW",.patch={GRIT,0,6,0,0,2,10,0x05}},
    {.name="SAWJAW",.patch={RASP,0,10,1,0,3,0,0}},      {.name="DROPHAM",.patch={BEND,1,8,0,0,4,0,0}},
    {.name="BLACK FM",.patch={FOLD,0,10,1,0,2,0,0x13}},    {.name="RIVETS",.patch={RUST,1,8,2,4,4,0,0}},
    {.name="GRAVITY",.patch={SUB,2,10,0,0,1,12,0}},     {.name="SAWLOCK",.patch={SYNC,0,9,1,0,3,0,0}},
    {.name="ARC WIRE",.patch={WIRE,1,8,2,4,3,0,0}},     {.name="JAWLINE",.patch={BITE,0,9,1,0,2,8,0}},
    {.name="NAIL HIT",.patch={KICK,1,6,0,0,4,2,0}},     {.name="SHELL",.patch={SNAR,1,9,1,5,3,0,0}},
    {.name="BACKLASH",.patch={CLAP,1,9,1,5,2,0,0}},     {.name="SHARDS",.patch={HAT,2,7,0,3,3,7,0}},
    {.name="CAUSTIC",.patch={ACID,0,8,0,0,2,13,0x03},.filter=1,.cutoff=84,.resonance=65},
    {.name="TWINSAW",.patch={REES,0,7,0,0,1,7,0x25}},
    {.name="CABLE",.patch={PLUK,0,9,0,5,3,0,0}},        {.name="BACKFIRE",.patch={ZAP,1,9,2,4,4,0,0}},
    {.name="GROWLER",.patch={VOW,0,8,0,0,3,0,0}},      {.name="ANVIL",.patch={BELL,0,10,1,6,2,0,0x12}},
    {.name="RAZOR",.patch={RAZR,0,6,1,0,2,0,0}},       {.name="WRENCH",.patch={PING,1,7,1,6,4,0,0}},
    {.name="TABLESAW",.patch={WTAB,0,7,1,0,2,3,0}},
    {.name="PILE",.patch={KICK,0,12,1,5,0,0,0}}, {.name="BRINE",.patch={REES,0,13,2,0,0,0,0}},
    {.name="CLANG",.patch={BELL,1,11,1,3,0,0,0}}, {.name="SWARM",.patch={RAZR,0,14,1,6,0,0,0}},
    {.name="NEEDLE",.patch={PING,2,10,2,2,0,0,0}}, {.name="THORN",.patch={ACID,1,12,3,4,0,0,0}},
    {.name="MOUTH",.patch={VOW,1,9,1,7,0,0,0}}, {.name="SHEAR",.patch={RUST,0,15,7,3,0,0,0}}
};

const int8_t *preset_wave(const Preset *p,int factory) {
    if (p->patch.tone!=WTAB) return 0;
    return factory?factory_waves[p->patch.color&(WAVES-1)]:p->wave;
}

int factory_match(Patch p) {
    uint64_t id=patch_id(p);
    for (unsigned i=0;i<FACTORY_COUNT;++i)
        if (patch_id(factory_preset[i].patch)==id) return i;
    return -1;
}

static int preset_wave_slot(const Machine *m,const int8_t *wave) {
    for (unsigned i=0;i<WAVES;++i) {
        unsigned j=0;
        while (j<WAVE_POINTS && wave[j]==m->waves[i][j]) ++j;
        if (j==WAVE_POINTS) return i;
    }
    unsigned used=0;
    for (unsigned t=0;t<TRACKS;++t)
        for (unsigned s=0;s<SLOTS;++s) {
            const Pattern *p=&m->bank[t][s];
            if (p->live.tone==WTAB) used|=1u<<(p->live.color&(WAVES-1));
            for (unsigned j=0;j<16;++j)
                if ((p->locks&(1u<<j)) && p->stored[j].tone==WTAB) used|=1u<<(p->stored[j].color&(WAVES-1));
        }
    for (unsigned i=0;i<WAVES;++i) if (!(used&(1u<<i))) return i;
    return -1;
}

static unsigned install_preset(Machine *m,const Preset *preset,int factory,unsigned target) {
    Patch patch=preset->patch;
    if (is_pcm(patch.tone) && !pcm_length[patch.tone-TONES]) return LIB_PCM;
    const int8_t *wave=preset_wave(preset,factory);
    if (wave) {
        int slot=preset_wave_slot(m,wave);
        if (slot<0) return LIB_WAVE_FULL;
        __builtin_memcpy(m->waves[slot],wave,WAVE_POINTS);
        patch.color=slot;
    }
    snapshot(&m->undo,m,m->track);
    Pattern *p=current(m);
    unsigned step=m->cursor;
    if (target==TONE_STEP && p->note[step]) p->locks|=1u<<step;
    *(target==TONE_MAIN?&p->live:patch_at(p,step))=patch;
    p->motion.filter=preset->filter;
    p->motion.mod[CUTOFF][step]=preset->cutoff;
    p->motion.mod[RESONANCE][step]=preset->resonance;
    m->history=m->changed=1;
    return LIB_OK;
}

static char title_char(uint64_t key) {
    static const uint8_t code[]={A,KEY_B,C,D,E,KEY_F,G,H,I,J,F_OR_K,L,B_OR_M,N,S_OR_O,
        P,Q,R,KEY_S,KEY_T,T_OR_U,V,W,X,Y,Z,FLIP,SPACE5};
    for (unsigned i=0;i<sizeof code;i++)
        if (key==(1ull<<code[i])) return "ABCDEFGHIJKLMNOPQRSTUVWXYZ- "[i];
    return 0;
}

void library_new_from_home(void) {
    library=(Library){.page=FILES_VIEW,.mode=LIB_NEW,.home_new=1};
}

static void library_tab(Library *l,unsigned page) {
    if (l->page==page) return;
    if (page==SAMPLES_VIEW) {
        l->index=0;
        l->action=LIB_SCAN_TAKES;
    } else if (page==DEMO_VIEW) l->index&=DEMO_COUNT-1;
    else if (l->page==SAMPLES_VIEW || l->index>=library_count(page)) l->index=0;
    l->page=page;
}

void library_key(Machine *m,uint64_t key) {
    Library *l=&library;
    if (!l->page || l->action || !key || (key&(key-1)) || m->playing) return;
    unsigned i=l->index;
    if (l->message==LIB_LOCKED) { if (key==BUTTON(BACK)) l->page=0; return; }
    l->message=LIB_OK;
    if (key==BUTTON(BACK) || key==BUTTON(HOME_KEY)) {
        if (l->mode!=LIB_BROWSE && !l->home_new) l->mode=LIB_BROWSE;
        else l->page=0;
        return;
    }
    if (l->mode==LIB_NAME) {
        unsigned n=0;
        while (n<8 && l->text[n]) ++n;
        if (key==BUTTON(ENTER)) {
            while (n && l->text[n-1]==' ') l->text[--n]=0;
            if (!n) return;
            l->mode=LIB_REPLACE;
        } else if (key==BUTTON(ERASE)) {
            if (n) l->text[n-1]=0;
            l->typed=1;
        } else {
            char c=title_char(key);
            if (!c) return;
            if (!l->typed) { n=0; l->typed=1; __builtin_memset(l->text,0,9); }
            if (n<8 && (n || c!=' ')) { l->text[n]=c; l->text[n+1]=0; }
        }
        return;
    }
    if (l->mode==LIB_CHOOSE_PC) {
        if (key==BUTTON(ENTER)) l->action=LIB_USE_TAKE;
        if (key==BUTTON(UP) || key==BUTTON(SPACE_OR_DOWN) ||
            key==BUTTON(LEFT) || key==BUTTON(RIGHT)) {
            int previous=key==BUTTON(UP) || key==BUTTON(LEFT);
            l->pc_slot=(l->pc_slot+(previous?PCM_COUNT-1:1))%PCM_COUNT;
        }
        return;
    }
    if (l->mode!=LIB_BROWSE) {
        if (key!=BUTTON(ENTER)) return;
        l->action=l->mode==LIB_NEW?LIB_CLEAR:l->mode==LIB_REPLACE?LIB_WRITE:LIB_READ;
        return;
    }
    if (key==BUTTON(LEFT) || key==BUTTON(RIGHT)) {
        unsigned tab=0;
        while (tab<LIB_TABS-1 && library_tabs[tab]!=l->page) ++tab;
        library_tab(l,library_tabs[(tab+(key==BUTTON(RIGHT)?1:LIB_TABS-1))%LIB_TABS]);
        return;
    }
    if (key==BUTTON(UP) || key==BUTTON(SPACE_OR_DOWN)) {
        unsigned n=library_count(l->page);
        l->index=(i+(key==BUTTON(UP)?n-1:1))%n;
        return;
    }
    if (l->page==SAMPLES_VIEW) {
        if (key!=BUTTON(ENTER)) return;
        if (!named_takes[i].name[0]) { l->message=LIB_EMPTY; return; }
        unsigned tone=patch_at(current(m),m->cursor)->tone;
        unsigned pc=0;
        if (is_pcm(tone)) pc=tone-TONES;
        else {
            while (pc<PCM_COUNT && (mic_slots&(1u<<pc))) ++pc;
            if (pc==PCM_COUNT) pc=0;
        }
        l->pc_slot=pc;
        l->mode=LIB_CHOOSE_PC;
        return;
    }
    if (l->page==DEMO_VIEW) {
        if (key==BUTTON(ENTER)) {
            if (i<DEMO_COUNT && l->file[DEMO_FIRST+i].ready && l->file[DEMO_FIRST+i].name[0]) l->mode=LIB_LOAD;
            else l->message=LIB_NOSD;
        }
        return;
    }
    int song=l->page==FILES_VIEW;
    if (song && key==BUTTON(C)) { l->mode=LIB_NEW; return; }
    if ((song && !l->file[i].ready) || (l->page==PATCH_VIEW && !l->patch_ready)) {
        l->message=LIB_NOSD;
        return;
    }
    const Preset *p=l->page==FACTORY_VIEW?factory_preset+i:l->user+i;
    const char *name=song?l->file[i].name:p->name;
    if (key==BUTTON(X) && l->page!=FACTORY_VIEW) {
        l->mode=LIB_NAME;
        l->typed=0;
        for (unsigned j=0;j<9;j++) l->text[j]=name[j];
        if (!*name) {
            const char *base=song?"SONG 01":"TONE 01";
            for (unsigned j=0;j<7;j++) l->text[j]=base[j];
            l->text[5]='0'+(i+1)/10;
            l->text[6]='0'+(i+1)%10;
            l->text[7]=0;
        }
    } else if (key==BUTTON(ENTER)) {
        if (!*name) { l->message=LIB_EMPTY; return; }
        if (song) { l->mode=LIB_LOAD; return; }
        l->message=install_preset(m,p,l->page==FACTORY_VIEW,TONE_CURRENT);
        if (l->message!=LIB_OK) return;
        m->home=m->song.mode=m->bits=0;
        m->sound_page=1;
        m->engine_panel=0;
        m->field=OCTAVE;
        l->page=0;
    }
}

int library_touch(Machine *m,unsigned x,unsigned y,int edge) {
    Library *l=&library;
    if (!edge || !l->page || l->action || l->message==LIB_LOCKED) return 0;
    if (l->mode!=LIB_BROWSE) {
        if (l->mode==LIB_CHOOSE_PC && x>=454 && x<830 && y>=253 && y<296) {
            l->pc_slot=(x-454)/47;
            return 1;
        }
        if (y>=433 && y<472 && x>=LIB_CANCEL_X && x<LIB_CANCEL_X+LIB_CANCEL_W) {
            library_key(m,BUTTON(BACK));
            return 1;
        }
        return 0; // Destructive commands always require the physical Enter key.
    }
    if (l->page==FILES_VIEW && x>=LIB_NEW_X && x<LIB_NEW_X+NEW_SONG_W &&
        y>=LIB_NEW_Y-21 && y<LIB_NEW_Y+7) {
        library_key(m,BUTTON(C));
        return 1;
    }
    if (x<LIB_X || x>=LIB_X+LIB_W) return 0;
    if (y>=LIB_TAB_Y && y<LIB_TAB_Y+LIB_TAB_H) {
        unsigned tab=bound((x-LIB_X)/LIB_TAB_DX,0,LIB_TABS-1);
        library_tab(l,library_tabs[tab]);
    } else if (y>=LIB_LIST_Y && y<LIB_LIST_Y+8*LIB_ROW_H) {
        unsigned i=(l->index&~7u)+(y-LIB_LIST_Y)/LIB_ROW_H;
        if (i>=library_count(l->page)) return 0;
        l->index=i;
    } else return 0;
    l->message=LIB_OK;
    return 1;
}
