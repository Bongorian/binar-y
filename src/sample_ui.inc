// Cache the source envelope in display coordinates. Drawing a point only
// repaints the changed columns. Source samples stay outside the mixer.
static void sample_view(const Machine *m,enum output out,unsigned vol,unsigned fault,int first) {
    static uint8_t low[400],high[400],old[32];
    static unsigned lasttake,lastslot,prior_flags,lastfield;
    const SampleEditor *s=&m->sampler;
    SampleCut p=s->draft;
    int draw=!!(p.flags&DRAW_CUT);
    unsigned n=cut_length(s),end=p.end && p.end<n?p.end:n;
    int rebuild=first || lasttake!=s->take || lastslot!=s->slot || prior_flags!=p.flags;
    if (first) box(0,0,854,480,NIGHT);
    if (rebuild || lastfield!=s->field) {
        box(0,62,854,60,NIGHT);
        night_text(28,101,TEXT,draw?"DRAW 32":s->take?"MIC TAKE":(p.flags&MIC_CUT)?(mic_slots&(1u<<s->slot)?"MIC RAM":"MIC LOST"):kit_factory && !(mic_slots&(1u<<s->slot))?"FACTORY":"PCM",WHITE);
        if (!draw) {
            number(346,100,MONO,n*1000/22050,1,ASH,NIGHT);
            night_text(358,100,MONO,"MS",ASH);
        }
        night_text(442,100,MONO,p.flags&REVERSE_CUT?"REVERSE ON":"REVERSE OFF",p.flags&REVERSE_CUT?HOT:ASH);
        night_text(640,100,MONO,draw?"SHIFT   PCM":"SHIFT   DRAW",WHITE);
    }
    box(0,0,854,62,NIGHT); box(24,60,806,2,TRACK);
    nav(NAV_SAMPLE,"SAMPLE");
    night_text(218,44,TEXT,voices[TONES+s->slot],HOT);
    const char *msg[]={"","P AGAIN TO REC","REC  1.49 S","MIC ERROR","MIC RAM","EMPTY","CHECK USB","OUTPUT OFF","NO SIGNAL"};
    const char *title=s->message?msg[s->message]:s->take || (mic_slots&(1u<<s->slot))?"MIC RAM":
        "EDIT";
    night_text(333,43,MONO,title,s->message?HOT:ASH);
    char oname[6];
    const char *output=output_name(out,vol,fault,oname);
    night_text(830-width(TEXT,output),44,TEXT,output,WHITE);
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
        const int16_t *src=s->take?take_pcm:source_pcm[s->slot];
        if (rebuild) for (unsigned i=0;i<400;i++) {
            int a=0,b=0;
            for (unsigned j=i*n/400;j<(i+1)*n/400;j++) {
                if (src[j]<a) a=src[j];
                if (src[j]>b) b=src[j];
            }
            low[i]=(-a*93)>>15; high[i]=(b*93)>>15;
            if (!(i&15)) service();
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
    for (unsigned j=0;j<5;j++) {
        int x=27+160*j,sel=s->field==j;
        unsigned bg=sel?HOT:TRACK;
        box(x,326,157,73,bg);
        print(x+12,351,MONO,fields[j],sel?INK:ASH,bg);
        number(x+143,389,TEXT,values[j],1,sel?INK:WHITE,bg);
    }
    box(0,405,854,75,NIGHT);
    night_text(27,432,MONO,draw?"Z INVERT     X DOUBLE     C SMOOTH     DEL RESET":
        "TAP FIELD THEN DRAG     L/R FINE     P MIC     DEL RESET",ASH);
    guide_at(27,466,"SYM","TEST",NIGHT); guide_at(264,466,"ENT","USE",NIGHT); guide_at(520,466,"BACK","CANCEL",NIGHT);
    lasttake=s->take; lastslot=s->slot; prior_flags=p.flags; lastfield=s->field;
}
