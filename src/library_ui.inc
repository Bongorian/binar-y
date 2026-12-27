static void library_view(Machine *m,enum output out,unsigned vol,unsigned fault) {
    const Library *l=&library;
    unsigned id=l->index;
    int demo=l->page==DEMO_VIEW,song=demo || l->page==FILES_VIEW,factory=l->page==FACTORY_VIEW;
    const Preset *patch=factory?factory_preset:library.user;
    const char *titles[]={"DEMOS","SONGS","TONES","TAKES","FACTORY"};
    int direct_new=l->home_new && l->mode==LIB_NEW;
    box(0,0,WIDTH,HEIGHT,NIGHT);
    nav(NAV_FILE,direct_new?"NEW SONG":"LIBRARY");
    header_rule();
    header_cluster(m,out,vol,fault);
    if (direct_new) {
        box(24,95,806,274,DECK);
        print(52,171,LARGE,"START AN EMPTY SONG",WHITE,DECK);
        print(54,227,TEXT,"REPLACE CURRENT SONG IN RAM",WHITE,DECK);
        print(54,277,MONO,m->changed?"UNSAVED EDITS WILL BE LOST":"SAVED SONGS STAY ON SD",
            m->changed?HOT:ASH,DECK);
        box(24,424,806,1,TRACK);
        guide(24,"ENT","CONFIRM");
        guide(LIB_CANCEL_X,"BACK","CANCEL");
        return;
    }
    box(0,70,427,354,BG);
    for (int j=0;j<LIB_TABS;j++) {
        int sel=l->page==library_tabs[j],x=LIB_X+j*LIB_TAB_DX;
        int w=(j+1==LIB_TABS?LIB_W-j*LIB_TAB_DX:LIB_TAB_DX)-4;
        unsigned bg=sel?INK:PALE;
        box(x,LIB_TAB_Y,w,LIB_TAB_H,bg);
        print(x+(w-width(SMALL,titles[j]))/2,LIB_TAB_Y+20,SMALL,titles[j],sel?WHITE:DIM,bg);
        if (sel) box(x,LIB_TAB_Y+LIB_TAB_H-3,w,3,HOT);
    }
    if (l->page==SAMPLES_VIEW) {
        unsigned first=id&~7u;
        for (unsigned j=first;j<first+8;++j) {
            int y=LIB_LIST_Y+(j-first)*LIB_ROW_H;
            unsigned bg=j==id?HOT:BG;
            const NamedTake *t=&named_takes[j];
            box(LIB_X,y,LIB_W,LIB_ROW_H-2,bg);
            number(64,y+25,MONO,j+1,2,DIM,bg);
            print(91,y+27,TEXT,t->name[0]?t->name:t->ready?"EMPTY":"--",t->name[0]?INK:DIM,bg);
        }
        const char *name=named_takes[id].name;
        box(24,424,806,1,TRACK);
        if (l->action) night_text(454,173,LARGE,"READING",HOT);
        else if (l->message==LIB_LOCKED) {
            night_text(454,173,LARGE,"FILES LOCKED",HOT);
            night_text(454,235,MONO,"MIDI / USB OFF",ASH);
            footer_back(NIGHT,"EXIT");
        } else if (l->mode==LIB_CHOOSE_PC) {
            night_text(454,136,MONO,"LOAD INTO PC SLOT",ASH);
            night_text(454,196,LARGE,name,WHITE);
            for (unsigned i=0;i<PCM_COUNT;++i) {
                int x=454+47*i,on=i==l->pc_slot;
                unsigned bg=on?HOT:TRACK;
                box(x,253,43,43,bg);
                print(x+4,280,SMALL,voices[TONES+i],on?INK:WHITE,bg);
            }
            unsigned bit=1u<<l->pc_slot;
            night_text(454,343,MONO,mic_slots&bit?"REPLACE CURRENT MIC":"ASSIGN TO CURRENT VOICE",mic_slots&bit?HOT:ASH);
            guide(24,"ENT","LOAD");
            guide(LIB_CANCEL_X,"BACK","CANCEL");
        } else {
            night_text(454,128,MONO,"TAKES.BIN",ASH);
            night_text(454,194,LARGE,*name?name:"RECORDED TAKES",WHITE);
            night_text(454,246,MONO,*name?"ENT TO CHOOSE PC SLOT":"SAVE A TAKE FROM SAMPLE",ASH);
            const char *notice=l->message==LIB_TAKES_MISSING?"ADD TAKES.BIN":l->message==LIB_MIC_MISSING?
                "ADD MIC.BIN":l->message==LIB_ERROR?"SD ERROR":l->message==LIB_EMPTY?"EMPTY SLOT":"";
            night_text(454,401,MONO,notice,HOT);
            footer(NIGHT,(GuidePair[]){{"L/R","TAB"},{"U/D","TAKE"},{"ENT","CHOOSE PC"}},3,"EXIT");
        }
        return;
    }
    const SongFile *f=song?l->file+id+(demo?9:0):NULL;
    if (demo) {
        const char *style[]={"FOUR FLOOR   /   ACID","5 AGAINST 16   /   METAL","HARD SYNC   /   BREAKS","HALF TIME   /   DUB"};
        for (unsigned j=0;j<4;j++) {
            int y=LIB_LIST_Y+j*LIB_DEMO_H,sel=j==id,bg=sel?HOT:LINE;
            box(LIB_X,y,LIB_W,LIB_DEMO_H-4,bg);
            number(69,y+32,TEXT,j+1,2,sel?INK:HOT,bg);
            print(94,y+32,TEXT,l->file[9+j].ready?l->file[9+j].name:"NO FILE",INK,bg);
            print(94,y+59,MONO,style[j],sel?INK:DIM,bg);
        }
    } else for (unsigned row=0;row<8;++row) {
        unsigned j=(id&~7u)+row;
        if (j>=library_count(l->page)) break;
        int sel=j==id,y=LIB_LIST_Y+LIB_ROW_H*row,bg=sel?HOT:BG;
        const char *name=song?l->file[j].name:patch[j].name;
        int valid=song?l->file[j].ready:factory || l->patch_ready;
        box(LIB_X,y,LIB_W,LIB_ROW_H-2,bg);
        number(64,y+26,MONO,j+1,2,sel?NIGHT:DIM,bg);
        print(91,y+28,TEXT,!valid?"--":*name?name:"EMPTY",sel?NIGHT:*name?INK:DIM,bg);
        int c=sel?NIGHT:DIM;
        if (valid && *name) {
            if (song) number(384,y+26,MONO,l->file[j].bpm,3,c,bg);
            else {
                const char *model=voices[patch[j].patch.tone];
                print(LIB_X+LIB_W-10-width(MONO,model),y+26,MONO,model,c,bg);
            }
        }
    }
    box(425,70,1,354,TRACK);
    const char *name=song?f->name:patch[id].name;
    if (l->action) night_text(454,170,LARGE,l->action==LIB_WRITE?"SAVING":"READING",HOT);
    else if (l->message==LIB_LOCKED) {
        night_text(454,145,TEXT,"FILES LOCKED",HOT);
        night_text(454,195,TEXT,"MIDI / USB OFF",WHITE);
    } else if (l->mode) {
        const char *prompt[]={"","NAME","LOAD SONG","NEW SONG","SAVE AS"};
        night_text(454,118,TEXT,prompt[l->mode],HOT);
        const char *val=l->mode==LIB_NEW?"EMPTY SESSION":l->mode==LIB_LOAD?name:l->text;
        night_text(454,190,LARGE,val,WHITE);
        box(454,210,374,2,TRACK);
        if (l->mode==LIB_NAME) {
            night_text(454,265,MONO,"A-Z   SPACE   DASH",ASH);
            night_text(454,306,MONO,"DEL   ERASE",ASH);
        } else if (l->mode==LIB_REPLACE) {
            night_text(454,263,TEXT,*name?"REPLACE":"EMPTY SLOT",ASH);
            night_text(454,304,TEXT,name,WHITE);
        } else {
            night_text(454,265,TEXT,"REPLACE RAM",WHITE);
            night_text(454,310,MONO,m->changed?"UNSAVED EDITS WILL BE LOST":"SD WORK FILE UNCHANGED",HOT);
        }
    } else if (song) {
        char file[]="SONG01.BIN";
        file[5]+=(char)id;
        night_text(454,112,MONO,demo?"DEMO    /    READ ONLY":file,ASH);
        night_text(454,176,LARGE,!f->ready?"NO FILE":*name?name:"EMPTY",WHITE);
        if (*name) {
            night_text(454,241,MONO,"BPM",ASH);
            number(592,245,TEXT,f->bpm,3,WHITE,NIGHT);
            night_text(634,241,MONO,"ROWS",ASH);
            number(807,245,TEXT,f->rows,2,WHITE,NIGHT);
            night_text(454,319,MONO,"SCENES",ASH);
            for (unsigned j=0;j<8;j++) {
                int bg=f->scenes&(1u<<j)?WHITE:TRACK,x=454+47*j;
                box(x,340,41,47,bg);
                number(x+28,372,TEXT,j+1,1,bg==WHITE?NIGHT:PAST,bg);
            }
        } else night_text(454,254,MONO,"X   SAVE CURRENT SONG",ASH);
    } else {
        Patch p=*name?patch[id].patch:*patch_at(current(m),m->cursor);
        night_text(454,115,TEXT,voices[p.tone],WHITE);
        night_text(624,114,MONO,*name?name:"CURRENT TONE",ASH);
        const Preset *preview=*name?&patch[id]:NULL;
        Pattern scope={0};
        if (preview) {
            scope.motion.filter=preview->filter;
            scope.motion.mod[CUTOFF][0]=preview->cutoff;
            scope.motion.mod[RESONANCE][0]=preview->resonance;
        }
        const int8_t *wave=preview?preset_wave(preview,factory):p.tone==WTAB?m->waves[p.color&(WAVES-1)]:NULL;
        scope_at(452,1,&scope,p,1,0,wave,183,37);
        const char *field[]={"OCT","DRIVE","CRUSH","GATE"};
        unsigned value[]={p.octave+2,p.drive,p.crush,gate_units(p)};
        for (int j=0;j<4;j++) {
            int y=256+34*j;
            night_text(454,y,MONO,field[j],ASH);
            box(551,y-10,201,6,TRACK);
            box(551,y-10,201*value[j]/(j==0?4:j==3?8:15),6,HOT);
            number(824,y+1,TEXT,value[j],2,WHITE,NIGHT);
        }
        night_text(454,399,MONO,current(m)->locks&(1u<<m->cursor)?"TARGET   STEP LOCK":"TARGET   MAIN",WHITE);
    }
    box(24,424,806,1,TRACK);
    const char *msg[]={[LIB_OK]="",[LIB_SAVED]="SAVED",[LIB_EMPTY]="EMPTY",[LIB_ERROR]="SD ERROR",
        [LIB_NOSD]="NO FILE",[LIB_LOCKED]="LOCKED",[LIB_PCM]="NO SAMPLE",[LIB_WAVE_FULL]="WAVE SLOTS FULL"};
    if (l->action) return;
    if (l->message) night_text(454,417,SMALL,msg[l->message],HOT);
    if (l->page==FILES_VIEW && !l->mode && l->message!=LIB_LOCKED)
        guide_at(LIB_NEW_X,LIB_NEW_Y,"C","NEW SONG",NIGHT);
    if (l->message==LIB_LOCKED) {
        guide_row(458,NIGHT,(GuidePair[]){{"BACK","EXIT"}},1);
    } else if (l->mode) {
        guide(24,"ENT",l->mode==LIB_NAME?"NEXT":"CONFIRM");
        guide(LIB_CANCEL_X,"BACK","CANCEL");
    } else {
        GuidePair help[6]={{"L/R","TAB"},{"U/D","ROW"},{"ENT",song?"LOAD":"APPLY"}};
        unsigned n=3;
        if (!factory && !demo) help[n++]=(GuidePair){"X","SAVE AS"};
        help[n++]=(GuidePair){"BACK","EXIT"};
        guide_row(458,NIGHT,help,n);
    }
}
