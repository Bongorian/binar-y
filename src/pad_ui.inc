static void pad_view(Machine *m,int first,enum output out,unsigned vol,unsigned fault) {
    static const char *const views[]={"","TOUCH","ALTER","BIT","GHOST","DUAL","KEY TEST"};
    static const char *const effects[]={"MORPH","FILTER","DAMAGE","ECHO","REPEAT","GATE","DRONE","SPACE","DUAL"};
    static const char *const ops[]={"NOT","XOR","AND","OR","SHIFT L","SHIFT R","ROT L","ROT R","REVERSE"};
    static const char *const generator[]={"LESS","MORE","MOVE","FILL","MUTATE","DESTROY"};
    static const char *const pads_text[]={"1/4","1/8","1/16","1/32","GATE","CRUSH","REV","FREEZE","BRAKE","HALF","DOUBLE","BREAK"};
    Surface s=m->play;
    unsigned view=s.page,step=m->step;
    static unsigned prev_x,prev_y,mode,oldpad;
    int redraw=first || mode!=s.mode;
    mode=s.mode;
    // During BIT playback and draft auditions only the transport moves.
    static unsigned oldmask,oldop,oldplay,oldout;
    unsigned state=out+1+(vol<<4)+(monitor.warning<<12)+(m->bpm<<16)+
        (m->track<<24)+(header_track_state(m,m->track)<<27)+(fault<<29);
    if (!first && view>=BIT_VIEW && m->playing && oldplay && s.op==oldop &&
        oldout==state && oldmask==s.mask) {
        box(24,467,806,4,TRACK);
        box(column_x(step),467,41,4,HOT);
        return;
    }
    oldmask=s.mask; oldop=s.op; oldplay=m->playing; oldout=state;
    if (first) box(0,0,WIDTH,HEIGHT,NIGHT);
    box(24,8,806,55,NIGHT);
    if (monitor.active) box(24,57,31,3,monitor.warning>=3?RED:monitor.warning==2?HOT:WHITE);
    nav(view==TOUCH_VIEW?NAV_XY:view==ALTER_VIEW?NAV_PAD:NAV_BITS,views[view]);
    if (view==TEST_VIEW) {
        box(0,64,WIDTH,416,NIGHT);
        header_rule();
        header_cluster(m,out,vol,fault);
        int context=75+width(TEXT,views[view])+12;
        night_text(context,32,SMALL,"UNIT",ASH);
        number(context+61,32,MONO,m->device.unit,1,HOT,NIGHT);
        night_text(context,55,SMALL,touch.error==1?"ADC ERROR":touch.error?"RETRY":
                   touch.phase?"TAP CROSS":m->device.calibrated?"CAL OK":"RAW",HOT);
        night_text(328,HEADER_BASE,SMALL,touch.down?"DOWN":"UP",WHITE);
        const char *labels[KEY_COUNT]={"Z","X","C","V","D","G","H","N","P","Q","W","A","E","R","J","L","I","Y",
            "LEFT","RIGHT","UP","ENT","SYM","SHIFT","BACK","-","SOUND","LIB","GRID","MOT",
            m->model==4?"T":"U",m->model==4?"S":"O",m->model==4?"F":"K",m->model==4?"B":"M",
            m->model==4?"SP":"DN","DEL",m->model==5?"SONG":"BPM-",m->model==5?"VOL+":"BPM+","HOME","FX","PART","56",
            "VOICE","T","F","B","SP","S","VOL-"};
        for (unsigned j=0;j<(m->model==4?HOME_KEY:KEY_COUNT);++j) {
            int x=11+64*(j%13),y=106+65*(j/13);
            int active=!!(touch.keys&(1ull<<j));
            box(x,y,61,55,active?HOT:TRACK);
            print(x+30-width(MONO,labels[j])/2,y+35,MONO,labels[j],active?NIGHT:WHITE,active?HOT:TRACK);
        }
        night_text(24,402,MONO,"RAW",ASH);
        number(142,402,MONO,touch.rawx,4,WHITE,NIGHT);
        number(220,402,MONO,touch.rawy,4,WHITE,NIGHT);
        night_text(342,402,MONO,"XY",ASH);
        number(434,402,MONO,touch.x,3,WHITE,NIGHT);
        number(504,402,MONO,touch.y,3,WHITE,NIGHT);
        if (m->model==5) night_text(585,402,MONO,m->column5?"COL 5 ON":"COL 5 OFF",HOT);
        guide_row(458,NIGHT,(GuidePair[]){{"ENT","CALIBRATE"},{"DEL","RESET XY"},
            {"X","UNIT"},{"BACK","EXIT"}},4);
        if (touch.down && !touch.phase) {
            int x=6+(touch.x*841+127)/255,y=473-(touch.y*467+127)/255;
            box(x-6,y-1,13,3,HOT); box(x-1,y-6,3,13,HOT);
        }
        if (touch.phase) {
            int x=touch.phase==3 || touch.phase==4?787:67,y=touch.phase>=5?419:60;
            box(x-19,y-2,39,5,HOT); box(x-2,y-19,5,39,HOT);
        }
        return;
    }
    header_cluster(m,out,vol,fault);
    if (view==TOUCH_VIEW) {
        night_text(HEADER_CONTEXT_X,32,MONO,effects[s.mode],HOT);
        int focus=s.mode==MORPH || s.mode==DUAL_PAD;
        night_text(HEADER_CONTEXT_X,55,SMALL,!focus?"MASTER":s.all?"ALL TRACKS":"TRACK",ASH);
        night_text(322,HEADER_BASE,SMALL,s.hold?"HOLD":"RELEASE",ASH);
        unsigned x=30+3*s.x,y=367-s.y;
        if (redraw) box(20,65,814,324,NIGHT);
        else {
            box(prev_x-6,96,13,286,NIGHT);
            box(24,prev_y-6,806,13,NIGHT);
        }
        for (unsigned i=0;i<=16;++i) box(30+48*i,93,2,i%4?4:10,ASH);
        box(24,239,806,1,TRACK); box(413,100,1,281,TRACK);
        box(24,y,806,1,s.active?AMBER:TRACK); box(x,103,1,277,s.active?AMBER:TRACK);
        box(x-6,y-6,13,13,s.active?HOT:WHITE);
        prev_x=x; prev_y=y;
        box(24,65,806,26,NIGHT);
        static const char *const axes[][2]={{"0 / A","MUTATE"},{"CUTOFF","RES"},{"BITS","RATE"},
            {"TIME","FEEDBACK"},{"POSITION","LENGTH"},{"PERIOD","CLOSED"},{"PITCH","SHAPE"},
            {"SEND","TAIL"},{"BLEND","HEAT"}};
        night_text(24,84,MONO,axes[s.mode][0],ASH);
        number(250,84,MONO,s.x,3,WHITE,NIGHT);
        night_text(372,84,MONO,axes[s.mode][1],ASH);
        number(606,84,MONO,s.y,3,WHITE,NIGHT);
        night_text(694,84,MONO,s.mode==DUAL_PAD?"DUAL ACTIVE":s.mode==MORPH?"B / 1":"SHIFT DUAL",
                   s.mode==DUAL_PAD?HOT:ASH);
        if (redraw) {
            box(20,391,814,86,NIGHT);
            // Nine modes, nine tiles: DUAL sits on SHIFT, shown as SH so the
            // mode is visible and selectable-looking like every other mode.
            for (int i=0;i<9;++i) {
                int x=24+i*90;
                box(x,396,33,30,i==(int)s.mode?HOT:WHITE);
                if (i<8) {
                    char key[]={pad_labels(m,1)[i],0};
                    print(x+7,420,TEXT,key,NIGHT,i==(int)s.mode?HOT:WHITE);
                } else print(x+4,420,TEXT,"SH",NIGHT,i==(int)s.mode?HOT:WHITE);
                night_text(x,444,MONO,effects[i],i==(int)s.mode?HOT:WHITE);
            }
            night_text(24,465,SMALL,"PAD MODE   C ALL   ENTER HOLD   L/R X   Z/X Y   BACK EXIT",ASH);
        }
    } else if (view==ALTER_VIEW) {
        night_text(HEADER_CONTEXT_X,32,SMALL,"HOLD PAD",WHITE);
        night_text(HEADER_CONTEXT_X,55,SMALL,"DEL RESET",ASH);
        for (unsigned i=0;i<12;++i) {
            if (!first && oldpad!=i+1 && s.pad!=i+1) continue;
            int x=24+203*(i%4),y=80+119*(i/4),bg=s.pad==i+1?HOT:TRACK;
            char key[]={pad_labels(m,i/8)[i%8],0};
            box(x,y,195,111,bg);
            box(x+14,y+10,34,30,bg==HOT?NIGHT:WHITE);
            print(x+31-width(TEXT,key)/2,y+34,TEXT,key,bg==HOT?WHITE:NIGHT,bg==HOT?NIGHT:WHITE);
            for (unsigned j=0;j<8;j++) {
                int h=i<4?((j%(8>>i))?4:22):i==4?(j%2?4:17):i==5?5+5*(j/2):i==6?22-2*j:
                    i==7?15:i==8?22-j*3:i==9?10:i==10?(j%2?20:8):j<4?20:3;
                box(x+76+j*13,y+36-h,9,h,bg==HOT?NIGHT:j%2?ASH:HOT);
            }
            print(x+15,y+83,TEXT,pads_text[i],bg==HOT?NIGHT:WHITE,bg);
        }
        oldpad=s.pad;
    } else {
        const char *title=view==BIT_VIEW?(s.op<9?ops[s.op]:"RANDOM"):
            view==GHOST_VIEW?generator[s.op]:"MOTION";
        night_text(HEADER_CONTEXT_X,32,MONO,title,HOT);
        if (view==BIT_VIEW && s.op>=9) number(341,32,MONO,s.op-8,2,WHITE,NIGHT);
        night_text(HEADER_CONTEXT_X,55,SMALL,s.audition?"AUDITION":m->playing?"LIVE":"DRAFT",ASH);
        int dual=view==DUAL_VIEW;
        box(24,68,806,337,NIGHT);
        night_text(24,103,MONO,view==GHOST_VIEW?"SOURCE   /   OTHER SIDE":dual?"0   /   1":"INPUT   /   OUTPUT",ASH);
        Pattern *p=current(m);
        if (view==GHOST_VIEW) {
            number(814,103,MONO,s.seed,3,WHITE,NIGHT);
            night_text(713,103,MONO,"SEED",ASH);
        }
        for (unsigned i=0;i<16;++i) {
            int x=column_x(i),on=!!(s.mask&(1u<<i)),d=s.draft.motion.dual[i];
            char key[]={pad_labels(m,i/8)[i%8],0};
            box(x,131,41,44,p->note[i]?ASH:TRACK);
            box(x,189,41,132,dual?TRACK:on?WHITE:TRACK);
            if (dual) box(x,315-8*d,41,6+8*d,i==s.op?HOT:AMBER);
            else number(x+26,267,MONO,on,1,on?NIGHT:ASH,on?WHITE:TRACK);
            if (view==GHOST_VIEW) {
                unsigned hits=1+s.draft.motion.rhythm.step[i].extra;
                if (on && hits>1) for (unsigned j=0;j<hits;++j) box(x+1+5*j,309,4,9,HOT);
                if ((s.draft.locks&(1u<<i)) || s.draft.motion.time[i]) box(x+2,191,37,5,HOT);
            }
            night_text(x+14,356,MONO,key,WHITE);
            if (dual) number(x+33,390,MONO,d,2,ASH,NIGHT);
        }
        box(24,413,806,49,NIGHT);
        if (m->column5) {
            if (s.audition) guide_at(24,458,"SPACE","STOP",NIGHT);
            else guide_row(458,NIGHT,(GuidePair[]){
                {"L/R",dual?"VALUE":"OP"},
                {"C",dual?"FILL":view==GHOST_VIEW?"SEED":"APPLY"},
                {m->playing?"DEL":"ENT",m->playing?"RESET":view==GHOST_VIEW?"REPLACE":"KEEP"},
                {"BACK","EXIT"}},4);
            if (s.audition) guide_at(631,458,"BACK","EXIT",NIGHT);
        } else night_text(24,446,MONO,s.audition?"LISTEN STOP   /   BACK":m->playing?"C APPLY   DEL RESET   BACK RETURN":
                   dual?"L/R VALUE   C FILL   LISTEN   ENTER KEEP   BACK":
                   view==GHOST_VIEW?"L/R TYPE   C SEED   LISTEN   ENTER REPLACE OTHER   BACK":
                   "L/R OP   C APPLY   LISTEN   ENTER KEEP   BACK",ASH);
    }
    header_rule();
    box(24,467,806,4,TRACK);
    box(column_x(step),467,41,4,HOT);
}
