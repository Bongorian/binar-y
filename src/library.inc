// Keyboard titles are capped at eight printable, atlas-backed characters.
Library library;
const uint8_t library_tabs[LIB_TABS]={DEMO_VIEW,FILES_VIEW,PATCH_VIEW,SAMPLES_VIEW,FACTORY_VIEW};
const Preset factory_preset[8]={
    {"PILE",{KICK,0,12,1,5,0,0}}, {"BRINE",{REES,0,13,2,0,0,0}},
    {"CLANG",{BELL,1,11,1,3,0,0}}, {"SWARM",{RAZR,0,14,1,6,0,0}},
    {"NEEDLE",{PING,2,10,2,2,0,0}}, {"THORN",{ACID,1,12,3,4,0,0}},
    {"MOUTH",{VOW,1,9,1,7,0,0}}, {"SHEAR",{RUST,0,15,7,3,0,0}}
};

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
    } else if (l->page==SAMPLES_VIEW) l->index=0;
    if (page==DEMO_VIEW) l->index&=3;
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
        unsigned n=l->page==SAMPLES_VIEW?TAKE_SLOTS:l->page==DEMO_VIEW?4:8;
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
            if (i<4 && l->file[9+i].ready && l->file[9+i].name[0]) l->mode=LIB_LOAD;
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
            l->text[6]='1'+i; l->text[7]=0;
        }
    } else if (key==BUTTON(ENTER)) {
        if (!*name) { l->message=LIB_EMPTY; return; }
        if (song) { l->mode=LIB_LOAD; return; }
        if (is_pcm(p->patch.tone) && !pcm_length[p->patch.tone-TONES]) {
            l->message=LIB_PCM; return;
        }
        snapshot(&m->undo,m,m->track);
        *patch_at(current(m),m->cursor)=p->patch;
        m->history=m->changed=1;
        m->home=m->song.mode=m->bits=0;
        m->sound_page=1;
        m->field=1;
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
        unsigned tab=(x-LIB_X)/LIB_TAB_DX;
        library_tab(l,library_tabs[tab]);
    } else if (y>=LIB_LIST_Y && y<LIB_LIST_Y+8*LIB_ROW_H) {
        unsigned first=l->page==SAMPLES_VIEW?l->index&~7u:0;
        l->index=first+(y-LIB_LIST_Y)/(l->page==DEMO_VIEW?LIB_DEMO_H:LIB_ROW_H);
    } else return 0;
    l->message=LIB_OK;
    return 1;
}
