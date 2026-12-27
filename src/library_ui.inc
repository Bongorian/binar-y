static void library_view(Machine *m,enum output out,unsigned vol,unsigned fault) {
    const Library *l=&library;
    unsigned id=l->index;
    int demo=l->page==DEMO_VIEW,song=demo || l->page==FILES_VIEW,factory=l->page==FACTORY_VIEW;
    const Preset *patch=factory?factory_preset:library.user;
    const SongFile *f=l->file+id+(demo?9:0);
    const char *titles[]={"DEMOS","SONGS","TONES","FACTORY"};
    box(0,0,WIDTH,HEIGHT,NIGHT);
    for (int j=0;j<4;j++) {
        int sel=(l->page%4)==j,x=j*132;
        night_text(x+16,44,TEXT,titles[j],sel?WHITE:PAST);
        box(x+14,62,104,sel?4:1,sel?HOT:TRACK);
    }
    header_cluster(m,out,vol,fault);
    // Two-face grammar (M6): the list lives on the paper face, the detail
    // on the dark face, like GRID / VOICE / the pickers. The tab band
    // stays dark across the top, acting as the header.
    box(0,70,427,354,BG);
    if (demo) {
        const char *style[]={"FOUR FLOOR   /   ACID","5 AGAINST 16   /   METAL","HARD SYNC   /   BREAKS","HALF TIME   /   DUB"};
        for (unsigned j=0;j<4;j++) {
            int y=88+j*80,sel=j==id,bg=sel?HOT:LINE;
            box(24,y,379,74,bg);
            number(69,y+32,TEXT,j+1,2,sel?INK:HOT,bg);
            print(94,y+32,TEXT,l->file[9+j].ready?l->file[9+j].name:"NO FILE",sel?INK:INK,bg);
            print(94,y+59,MONO,style[j],sel?INK:DIM,bg);
        }
    } else for (unsigned j=0;j<8;j++) {
        int sel=j==id,y=88+40*j,bg=sel?HOT:BG;
        const char *name=song?l->file[j].name:patch[j].name;
        int valid=song?l->file[j].ready:factory || l->patch_ready;
        box(24,y,379,38,bg);
        number(64,y+26,MONO,j+1,2,sel?NIGHT:DIM,bg);
        print(91,y+28,TEXT,!valid?"--":*name?name:"EMPTY",sel?NIGHT:*name?INK:DIM,bg);
        int c=sel?NIGHT:DIM;
        if (valid && *name) {
            if (song) number(384,y+26,MONO,l->file[j].bpm,3,c,bg);
            else print(337,y+26,MONO,voices[patch[j].patch.tone],c,bg);
        }
    }
    box(425,88,1,318,TRACK);
    const char *name=song?f->name:patch[id].name;
    if (l->action) night_text(454,170,LARGE,l->action==LIB_WRITE?"SAVING":"READING",HOT);
    else if (l->message==LIB_LOCKED) {
        night_text(454,145,TEXT,"FILES LOCKED",HOT);
        night_text(454,195,TEXT,"MIDI / USB OFF",WHITE);
    } else if (l->mode) {
        const char *prompt[]={"","NAME","LOAD SONG","NEW SONG","SAVE AS"};
        night_text(454,118,TEXT,prompt[l->mode],HOT);
        const char *val=l->mode==LIB_NEW?"BLANK":l->mode==LIB_LOAD?name:l->text;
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
        night_text(454,388,TEXT,l->mode==LIB_NAME?"ENTER   NEXT":"ENTER   CONFIRM",HOT);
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
    // While a read or write runs, keys are ignored: do not guide BACK.
    // House order: the primary action first, BACK after it.
    if (!l->action) guide(159,"BACK","");
    if (l->message) night_text(300,459,MONO,msg[l->message],HOT);
    else if (!l->mode && !l->action) {
        guide(24,"ENT",song?"LOAD":"APPLY");
        if (!factory && !demo) guide(407,"X","SAVE AS");
        if (song && !demo) guide(653,"C","NEW");
    }
}
