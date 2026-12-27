static void library_view(Machine *m,enum output out,unsigned vol,unsigned fault) {
    const Library *l=&library;
    unsigned id=l->index;
    int demo=l->page==DEMO_VIEW,song=demo || l->page==FILES_VIEW,factory=l->page==FACTORY_VIEW;
    const Preset *patch=factory?factory_preset:library.user;
    const SongFile *f=l->file+id+(demo?9:0);
    const char *titles[]={"DEMOS","SONGS","TONES","FACTORY"};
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
    for (int j=0;j<4;j++) {
        int sel=(l->page%4)==j,x=LIB_X+j*LIB_TAB_DX;
        unsigned bg=sel?INK:PALE;
        box(x,LIB_TAB_Y,LIB_TAB_DX-5,LIB_TAB_H,bg);
        print(x+(LIB_TAB_DX-5-width(SMALL,titles[j]))/2,LIB_TAB_Y+20,SMALL,titles[j],sel?WHITE:DIM,bg);
        if (sel) box(x,LIB_TAB_Y+LIB_TAB_H-3,LIB_TAB_DX-5,3,HOT);
    }
    if (demo) {
        const char *style[]={"FOUR FLOOR   /   ACID","5 AGAINST 16   /   METAL","HARD SYNC   /   BREAKS","HALF TIME   /   DUB"};
        for (unsigned j=0;j<4;j++) {
            int y=LIB_LIST_Y+j*LIB_DEMO_H,sel=j==id,bg=sel?HOT:LINE;
            box(LIB_X,y,LIB_W,LIB_DEMO_H-4,bg);
            number(69,y+32,TEXT,j+1,2,sel?INK:HOT,bg);
            print(94,y+32,TEXT,l->file[9+j].ready?l->file[9+j].name:"NO FILE",INK,bg);
            print(94,y+59,MONO,style[j],sel?INK:DIM,bg);
        }
    } else for (unsigned j=0;j<8;j++) {
        int sel=j==id,y=LIB_LIST_Y+LIB_ROW_H*j,bg=sel?HOT:BG;
        const char *name=song?l->file[j].name:patch[j].name;
        int valid=song?l->file[j].ready:factory || l->patch_ready;
        box(LIB_X,y,LIB_W,LIB_ROW_H-2,bg);
        number(64,y+26,MONO,j+1,2,sel?NIGHT:DIM,bg);
        print(91,y+28,TEXT,!valid?"--":*name?name:"EMPTY",sel?NIGHT:*name?INK:DIM,bg);
        int c=sel?NIGHT:DIM;
        if (valid && *name) {
            if (song) number(384,y+26,MONO,l->file[j].bpm,3,c,bg);
            else print(337,y+26,MONO,voices[patch[j].patch.tone],c,bg);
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
        night_text(624,114,MONO,*name?"PRESET":"CURRENT TONE",ASH);
        static const Pattern plain; // Presets preview dry: no pattern filter.
        scope_at(452,1,&plain,p,1,0,p.tone==WTAB?m->waves[p.color&(WAVES-1)]:NULL,183,37);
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
    const char *msg[]={"","SAVED","EMPTY","SD ERROR","NO FILE","LOCKED","NO SAMPLE"};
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
