// Cache the source envelope in display coordinates. Drawing a point only
// repaints the changed columns. Source samples stay outside the mixer.
static void sample_name_view(const Machine *m,enum output out,unsigned vol,unsigned fault) {
    const SampleEditor *s=&m->sampler;
    int confirm=s->message==CUT_CONFIRM;
    box(0,0,WIDTH,HEIGHT,NIGHT);
    nav(NAV_SAMPLE,"SAVE TAKE");
    header_rule();
    header_cluster(m,out,vol,fault);
    const NamedTake *entry=&named_takes[s->archive];
    night_text(32,121,SMALL,"TAKES.BIN",ASH);
    name_fit(32,577,193,LARGE,*s->name?s->name:"TYPE A NAME",WHITE,NIGHT);
    box(32,216,545,1,TRACK);
    night_text(32,260,MONO,confirm?"SAVE TO ARCHIVE":"A-Z  SPACE  DASH",ASH);
    if (!confirm) night_text(32,300,MONO,"DEL  ERASE",ASH);
    night_text(618,122,SMALL,"ARCHIVE SLOT",ASH);
    number(673,177,LARGE,s->archive+1,2,HOT,NIGHT);
    night_text(690,177,TEXT,"/ 24",ASH);
    night_text(618,226,MONO,!entry->ready?"SD ERROR":entry->name[0]?"REPLACE":"EMPTY SLOT",entry->name[0]?HOT:ASH);
    if (entry->name[0]) name_fit(618,830,267,TEXT,entry->name,WHITE,NIGHT);
    box(24,424,806,1,TRACK);
    if (confirm) footer(NIGHT,(GuidePair[]){{"ENT","SAVE"}},1,"CANCEL");
    else footer(NIGHT,(GuidePair[]){{"U/D","SLOT"},{"ENT","NEXT"}},2,"CANCEL");
}

static void sample_view(const Machine *m,enum output out,unsigned vol,unsigned fault,int first) {
    static uint8_t low[400],high[400],old[32];
    static unsigned lasttake,lastslot,prior_flags,lastfield,peak;
    static int naming;
    const SampleEditor *s=&m->sampler;
    if (s->message==CUT_NAME || s->message==CUT_CONFIRM) {
        naming=1;
        sample_name_view(m,out,vol,fault);
        return;
    }
    if (naming) { first=1; naming=0; }
    SampleCut p=s->draft;
    int draw=!!(p.flags&DRAW_CUT);
    unsigned n=cut_length(s),end=p.end && p.end<n?p.end:n;
    int rebuild=first || lasttake!=s->take || lastslot!=s->slot || prior_flags!=p.flags;
    if (first) box(0,0,854,480,NIGHT);
    if (rebuild || lastfield!=s->field) {
        box(0,62,854,60,NIGHT);
        int source_switch=!draw && !s->take && ((p.flags&MIC_CUT) || (mic_slots&(1u<<s->slot)));
        const char *take_name=mic_name[s->slot];
        const char *name=draw?"DRAW 32":s->take?"MIC TAKE":p.flags&MIC_CUT?
            (mic_slots&(1u<<s->slot)?*take_name?take_name:"I MIC":"I MIC LOST"):source_switch?"I KIT":kit_factory?"FACTORY":"KIT";
        if (source_switch) {
            box(SAMPLE_SRC_X,SAMPLE_REC_Y,SAMPLE_SRC_W,SAMPLE_REC_H,TRACK);
            print(SAMPLE_SRC_X+(SAMPLE_SRC_W-width(MONO,name))/2,100,MONO,name,WHITE,TRACK);
        } else name_fit(173,324,101,TEXT,name,WHITE,NIGHT);
        if (!draw) {
            number(380,100,MONO,n*1000/22050,1,ASH,NIGHT);
            night_text(389,100,MONO,"MS",ASH);
        }
        const char *rev=p.flags&REVERSE_CUT?"REVERSE ON":"REVERSE OFF";
        box(SAMPLE_REV_X,SAMPLE_REC_Y,SAMPLE_REV_W,SAMPLE_REC_H,WHITE);
        print(SAMPLE_REV_X+(SAMPLE_REV_W-width(MONO,rev))/2,100,MONO,rev,p.flags&REVERSE_CUT?HOT:NIGHT,WHITE);
        const char *tog=draw?"SHIFT PCM":"SHIFT DRAW";
        box(SAMPLE_DRAW_X,SAMPLE_REC_Y,SAMPLE_DRAW_W,SAMPLE_REC_H,WHITE);
        print(SAMPLE_DRAW_X+(SAMPLE_DRAW_W-width(MONO,tog))/2,100,MONO,tog,NIGHT,WHITE);
    }
    box(0,0,854,68,NIGHT);
    header_rule();
    nav(NAV_SAMPLE,"SAMPLE");
    night_text(HEADER_CONTEXT_X,HEADER_BASE,MONO,voices[TONES+s->slot],HOT);
    const char *msg[]={
        [CUT_RECORD]="RECORDING", [CUT_FAIL]="MIC ERROR", [CUT_TAKEN]="TAKE READY",
        [CUT_EMPTY]="EMPTY", [CUT_MUTE]="USB / MIDI OFF", [CUT_HP]="OUTPUT OFF",
        [CUT_SILENT]="NO SIGNAL", [CUT_SAVE]="SAVING TAKE", [CUT_SAVED]="TAKE SAVED",
        [CUT_SD_ERROR]="TAKE SD ERROR", [CUT_SD_MISSING]="ADD TAKES.BIN", [CUT_INDEX]="READING TAKES"
    };
    const char *title=s->message?msg[s->message]:s->take?"MIC RAM":
        "EDIT";
    night_text(246,HEADER_BASE,SMALL,title,s->message?HOT:ASH);
    header_cluster(m,out,vol,fault);
    const char *record=s->message==CUT_RECORD?"REC 1.49 S":"P REC";
    unsigned rec_color=s->message==CUT_RECORD?HOT:WHITE;
    box(SAMPLE_REC_X,SAMPLE_REC_Y,SAMPLE_REC_W,SAMPLE_REC_H,rec_color);
    print(SAMPLE_REC_X+(SAMPLE_REC_W-width(MONO,record))/2,100,MONO,record,INK,rec_color);
    if (draw) {
        for (unsigned i=0;i<32;i++) {
            unsigned v=sample_point(&p,i);
            if (!rebuild && old[i]==v) continue;
            int x=27+i*25,y=303-v*11;
            box(x,122,25,195,NIGHT);
            box(x,122,1,195,i%8?TRACK:PAST);
            box(x,220,24,1,ASH);
            box(x+3,y<220?y:220,20,y<220?221-y:y-219,AMBER);
            box(x+3,y-3,20,7,HOT);
            old[i]=v;
        }
    } else {
        unsigned source_size;
        const int16_t *src=sample_source(s->slot,&p,s->take,&source_size);
        if (rebuild) {
            peak=0;
            for (unsigned i=0;i<400;i++) {
                int a=0,b=0;
                for (unsigned j=i*source_size/400;j<(i+1)*source_size/400;j++) {
                    if (src[j]<a) a=src[j];
                    if (src[j]>b) b=src[j];
                }
                unsigned pmax=-a>b?-a:b;
                if (pmax>peak) peak=pmax;
                low[i]=(-a*93)>>15; high[i]=(b*93)>>15;
                if (!(i&15)) service();
            }
        }
        box(27,122,800,195,NIGHT);
        unsigned l=n?p.start*800/n:0,r=n?end*800/n:0;
        if (l<r) box(27+l,122,r-l,195,TRACK);
        for (unsigned i=0;i<400;i++)
            box(27+i*2,219-high[i],2,1+low[i]+high[i],i*2>=l && i*2<r?AMBER:PAST);
        if (l<r) { box(27+l,122,2,195,HOT); box(25+r,122,2,195,HOT); }
    }
    const char *fields[]={"START","END","IN MS","OUT MS","GAIN"};
    const unsigned values[]={p.start,end,p.attack*32*1000/22050,p.release*32*1000/22050,p.gain?p.gain:100};
    if (draw) {
        // The five cut fields do not exist in DRAW: one band says what is
        // being edited instead of showing five dead boxes.
        box(27,326,797,73,HOT);
        print(39,351,MONO,"DRAW",INK,HOT);
        print(39,389,TEXT,"32 POINTS",INK,HOT);
        print(400,389,MONO,"DRAG TO DRAW",INK,HOT);
    } else for (unsigned j=0;j<5;j++) {
        int x=27+160*j,sel=s->field==j;
        unsigned bg=sel?HOT:TRACK;
        box(x,326,157,73,bg);
        print(x+12,351,MONO,fields[j],sel?INK:ASH,bg);
        number(x+143,389,TEXT,values[j],1,sel?INK:WHITE,bg);
    }
    box(24,400,830,22,NIGHT);
    if (sample_can_save(s) && s->message!=CUT_RECORD && s->message!=CUT_SAVE && s->message!=CUT_INDEX) {
        night_text(24,417,SMALL,"PEAK",ASH);
        number(104,417,MONO,(peak*100+16384)>>15,1,peak>=32700?HOT:WHITE,NIGHT);
        night_text(326,417,SMALL,"TAKES.BIN",ASH);
        box(SAMPLE_SAVE_X,SAMPLE_SAVE_Y-10,830-SAMPLE_SAVE_X,21,WHITE);
        print(SAMPLE_SAVE_X+14,SAMPLE_SAVE_Y+6,SMALL,"X SAVE AS",INK,WHITE);
    }
    box(0,422,854,58,NIGHT);
    if (s->message!=CUT_RECORD && s->message!=CUT_SAVE && s->message!=CUT_INDEX) {
        if (draw) footer(NIGHT,(GuidePair[]){{"Z","FLIP"},{"X","DOUBLE"},
            {"C","SMOOTH"},{"R","REV"},{"ENT","USE"}},5,"CANCEL");
        else footer(NIGHT,(GuidePair[]){{"U/D","FIELD"},{"L/R","FINE"},
            {"R","REV"},{"SYM","PLAY"},{"ENT","USE"}},5,"CANCEL");
    }
    lasttake=s->take; lastslot=s->slot; prior_flags=p.flags; lastfield=s->field;
}
