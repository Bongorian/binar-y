// 8 x 8 marks share a baseline and a single accent row.
enum { NAV_HOME,NAV_MOD,NAV_MIDI,NAV_SAMPLE,NAV_XY,NAV_PAD,NAV_BITS,NAV_FILE };
static void nav(unsigned kind,const char *title) {
    static const unsigned char rows[][8]={
        {24,60,126,255,126,102,102,102},{0,12,12,108,108,111,111,0},
        {0,224,39,36,228,7,0,0},{8,10,42,106,255,42,10,8},
        {24,24,24,255,255,24,24,24},{238,238,238,0,238,238,238,0},
        {170,170,0,85,85,0,170,170},{224,240,255,129,129,129,255,0}
    };
    for (unsigned j=0;j<8;j++) for (unsigned i=0;i<8;i++)
        if (rows[kind][j]&(128>>i)) box(24+i*4,18+j*4,4,4,j==4?WHITE:HOT);
    night_text(75,44,TEXT,title,WHITE);
}
// A physical control gets a white keycap. The smaller label is its action.
static void guide_at(int x,int y,const char *key,const char *action,unsigned bg) {
    int arrow=(key[0]=='L' || key[0]=='U') && key[1]=='/';
    int w=arrow?55:width(TEXT,key)+16;
    box(x,y-24,w,32,WHITE);
    if (arrow) {
        for (int j=0;j<2;j++) {
            int u=x+15+j*24,v=y-8,d=j?1:-1;
            if (*key=='L') box(u-8,v-1,17,3,NIGHT);
            else box(u-1,v-8,3,17,NIGHT);
            for (int n=0;n<8;n++) {
                int a=d*(7-n);
                if (*key=='L') { box(u+a-1,v+n-1,3,3,NIGHT); box(u+a-1,v-n-1,3,3,NIGHT); }
                else { box(u+n-1,v+a-1,3,3,NIGHT); box(u-n-1,v+a-1,3,3,NIGHT); }
            }
        }
    } else print(x+8,y,TEXT,key,NIGHT,WHITE);
    print(x+w+9,y-2,SMALL,action,ASH,bg);
}
static void guide(int x,const char *key,const char *action) {
    guide_at(x,458,key,action,NIGHT);
}
static void symbol(int x,int y,unsigned kind) {
    if (kind==PARTS_VIEW) {
        for (int i=0;i<4;i++) box(x+17*(i%2),y+17*(i/2),13,13,i==2?WHITE:HOT);
    } else if (kind==DRAW_VIEW) {
        for (int i=0;i<5;i++) {
            int h=(int[]){10,21,31,16,24}[i];
            box(x+i*7,y+31-h,4,h,i==2?WHITE:HOT);
        }
    } else {
        for (int i=0;i<3;i++) box(x+5*i,y+11*i,23,6,i==2?WHITE:HOT);
    }
}
// Compact caches track visual changes only. Never redraw the full matrix on a clock pulse.
static void beat_view(Machine *m,enum output out,unsigned vol,unsigned fault,int first) {
    static uint16_t cells[8][16];
    static unsigned labels[8],last,foot;
    Workflow *w=&m->flow;
    unsigned t=m->track,i=m->cursor,slot=m->tracks[t].slot,n=current(m)->note[i];
    unsigned step=m->playing?m->step:16;
    unsigned state=t|(slot<<3)|(i<<6)|(n<<10)|(m->playing<<14)|(out<<15)|(vol<<19)|(fault<<24);
    static unsigned tempo;
    static unsigned ruler;
    unsigned oct=patch_at(current(m),i)->octave;
    if (first) {
        box(0,0,WIDTH,HEIGHT,NIGHT);
        // Two interlocking pulse trains.
        for (int j=0;j<4;j++) {
            box(24+j*9,18+(j&1)*12,7,19,HOT);
            box(24+j*9,18+(!(j&1))*24,7,7,WHITE);
        }
        night_text(75,44,TEXT,"BEAT",WHITE);
        box(24,65,806,2,TRACK);
        box(24,422,806,2,TRACK);
        night_text(24,91,SMALL,"CUT",ASH);
        night_text(79,91,SMALL,"VOICE",ASH);
        night_text(170,91,SMALL,"A/B",ASH);
    }
    unsigned speed=m->bpm|(oct<<9);
    if (first || state!=last || speed!=tempo) {
        char name[6];
        box(161,8,669,51,NIGHT);
        box(166,20,2,27,TRACK);
        night_text(193,43,MONO,"T",ASH);
        number(225,44,TEXT,t+1,1,WHITE,NIGHT);
        night_text(256,43,MONO,"STEP",ASH);
        number(347,44,TEXT,i+1,2,WHITE,NIGHT);
        if (n) {
            night_text(390,44,TEXT,pitch[n],HOT);
            number(390+width(TEXT,pitch[n])+15,44,TEXT,oct+2,1,HOT,NIGHT);
        } else night_text(390,44,TEXT,"--",ASH);
        if (m->playing) triangle_mark(504,22,12,HOT);
        else box(506,24,19,19,ASH);
        number(615,48,LARGE,m->bpm,1,WHITE,NIGHT);
        night_text(624,44,SMALL,"BPM",ASH);
        box(693,20,2,27,TRACK);
        const char *s=output_name(out,vol,fault,name);
        night_text(830-width(TEXT,s),44,TEXT,s,out==FAULT?HOT:WHITE);
        last=state; tempo=speed;
    }
    if (first || ruler!=step) {
        for (unsigned j=0;j<16;j++) {
            if (!first && j!=step && j!=ruler) continue;
            int x=BEAT_X+BEAT_DX*j;
            box(x,72,33,24,step==j?HOT:NIGHT);
            if (step==j || !(j%4)) number(x+27,91,MONO,j+1,2,step==j?INK:WHITE,step==j?HOT:NIGHT);
            else box(x+15,83,4,4,PAST);
        }
        ruler=step;
    }
    for (unsigned r=0;r<8;r++) {
        int y=BEAT_Y+r*BEAT_DY,sel=t==r,mute=(m->muted>>r)&1;
        unsigned a=m->tracks[r].slot,b=m->tracks[r].next;
        const Pattern *p=&m->bank[r][a],*q=&m->bank[r][a^1];
        unsigned id=a|(b<<4)|(sel<<8)|(mute<<9)|(p->live.tone<<10);
        if (first || labels[r]!=id) {
            char key[]={pad_labels(m,0)[r],0};
            unsigned bg=sel?HOT:NIGHT;
            box(24,y,191,35,bg);
            print(33,y+26,TEXT,key,sel?INK:mute?HOT:ASH,bg);
            if (mute) box(27,y+16,29,3,sel?INK:HOT);
            box(63,y+6,2,23,sel?BURNT:TRACK);
            print(77,y+26,TEXT,voices[p->live.tone],sel?INK:mute?PAST:WHITE,bg);
            print(170,y+25,MONO,slots[a],sel?INK:a&1?HOT:WHITE,bg);
            if (a!=b) box(163,y+29,42,3,sel?INK:HOT);
            labels[r]=id;
        }
        unsigned length=steps_in(p->motion.rhythm.length);
        unsigned play=m->playing?(m->head[r].length?m->head[r].index:step):16;
        for (unsigned j=0;j<16;j++) {
            unsigned x=BEAT_X+BEAT_DX*j,focus=sel && i==j,h=p->note[j],ghost=q->note[j];
            unsigned code=h|(ghost<<4)|(focus<<8)|((play==j)<<9)|((j>=length)<<10)|(mute<<11)|((a&1)<<12)|(sel<<13);
            if (!first && code==cells[r][j]) continue;
            cells[r][j]=code;
            unsigned bg=j>=length?INK:sel?RGB(0x3d332d):(j&4)?DECK:TRACK;
            unsigned c=mute || j>=length?DIM:a&1?HOT:BG;
            unsigned size=(j%4==3)?30:34;
            box(x,y,size,35,bg);
            if (h) box(x,y+2,size,25,c);
            if (ghost) box(x,y+30,size,5,mute?DIM:a&1?BG:HOT);
            if (play==j) box(x,y,size,4,h && !mute?INK:WHITE);
            if (focus) {
                unsigned edge=h && !mute && j<length?INK:WHITE;
                box(x+3,y+4,size-6,3,edge); box(x+3,y+22,size-6,3,edge);
                box(x+3,y+7,3,15,edge); box(x+size-6,y+7,3,15,edge);
            }
        }
    }
    unsigned f=w->add|(w->error<<5)|(w->last<<9);
    if (!first && foot==f) return;
    foot=f;
    box(24,428,806,48,NIGHT);
    if (w->add) {
        night_text(24,458,TEXT,"NEW SCENE",HOT);
        guide(206,"L/R","BARS"); number(401,458,TEXT,w->add,2,WHITE,NIGHT);
        guide(446,"ENT","APPEND"); guide(660,"BACK","CANCEL");
    } else if (w->last) {
        night_text(24,458,TEXT,scene_names[w->last],HOT);
        night_text(89,458,TEXT,"ADDED",WHITE); guide(414,"EIWA","OPEN SONG");
    } else if (w->error) {
        const char *msg[]={"","SIDE BUSY","NO FREE SCENE","SONG FULL","WAIT BAR","COPIED","UNDO","REDO","INVERTED"};
        night_text(24,458,TEXT,msg[w->error],HOT); guide(642,"BACK","GRID");
    } else {
        guide(24,"SP","LOOP"); guide(172,"-","A/B"); guide(288,"P","DRAW");
        guide(437,"LIST","ADD"); guide(654,"BACK","GRID");
    }
}

static void flow_view(Machine *m,int first) {
    const Workflow *w=&m->flow;
    const Song *s=&m->song;
    int draw=w->page==DRAW_VIEW;
    static unsigned old_lane,old_pos,old_fine,values[16];
    if (first || !draw) {
        box(0,0,854,480,NIGHT);
        box(24,65,806,2,TRACK);
        box(24,424,806,2,TRACK);
        symbol(24,18,w->page);
        night_text(75,44,TEXT,draw?"DRAW":w->page==PARTS_VIEW?"PARTS":"TAKE",WHITE);
    }
    if (w->page==PARTS_VIEW) {
        const Entry *e=&s->row[s->pos];
        night_text(195,43,MONO,"ROW",ASH);
        number(266,45,TEXT,s->pos+1,2,WHITE,NIGHT);
        night_text(293,45,TEXT,e->scene?scene_names[e->scene]:"A/B",HOT);
        night_text(445,43,MONO,"BAR",ASH);
        number(521,45,TEXT,w->bar+1,2,WHITE,NIGHT);
        night_text(571,43,MONO,"Z/X  PITCH",ASH);
        int shift=e->shift[w->bar];
        night_text(748,45,TEXT,shift<0?"-":"+",HOT);
        number(802,45,TEXT,shift<0?-shift:shift,1,HOT,NIGHT);
        // Each column is a bar, each row a track. Editing a shared slot
        // changes every row in the reference count on the right.
        night_text(24,97,MONO,"TRACK",ASH);
        night_text(743,97,MONO,"ROWS",ASH);
        for (unsigned j=0;j<e->bars;j++) {
            int x=230+j*31;
            number(x+25,97,MONO,j+1,2,j==w->bar?HOT:ASH,NIGHT);
            if (e->shift[j]) box(x+3,104,21,3,AMBER);
        }
        for (unsigned t=0;t<8;t++) {
            int y=114+t*37,sel=t==m->track;
            unsigned slot=row_slot(m,e,t,w->bar),refs=flow_refs(m,t,slot);
            int muted=((e->scene?m->scenes.bank[e->scene-1].muted:e->silent)>>t)&1;
            char key[]={pad_labels(m,0)[t],0};
            unsigned bg=sel?HOT:DECK,fg=sel?INK:muted?PAST:WHITE;
            box(24,y,186,33,bg);
            print(34,y+25,TEXT,key,fg,bg);
            if (muted) box(29,y+15,27,3,sel?INK:HOT);
            print(73,y+25,TEXT,voices[m->bank[t][slot].live.tone],fg,bg);
            print(166,y+24,MONO,slots[slot],sel?INK:ASH,bg);
            for (unsigned j=0;j<16;j++) {
                int x=230+31*j;
                if (j>=e->bars) { box(x+11,y+15,5,3,TRACK); continue; }
                unsigned b=row_slot(m,e,t,j)&1;
                unsigned fill=j==w->bar?HOT:b?TRACK:BG;
                box(x,y,28,33,fill);
                print(x+8,y+23,MONO,b?"B":"A",j==w->bar?INK:b?WHITE:INK,fill);
            }
            number(783,y+25,TEXT,refs,2,refs>1?HOT:ASH,NIGHT);
            if (refs>1) {
                box(797,y+10,18,4,HOT);box(804,y+19,18,4,HOT);
            }
        }
        if (w->error) night_text(24,458,TEXT,w->error==1?"NO FREE PATTERN":"NO FREE SCENE",HOT);
        else { guide(24,"ENT","SHARED"); guide(212,"O","FORK"); guide(358,"L/R","BAR"); }
        guide(645,"BACK","SONG");
    } else if (draw) {
        static const char *const names[]={"NOTE","GATE","FILTER","MOD","CHANCE","RATCHET","SEND"};
        static const unsigned max[]={12,8,128,128,100,8,9};
        unsigned lane=w->lane;
        if (first || old_lane!=lane || old_fine!=w->fine) {
            night_text(196,44,TEXT,slots[m->tracks[m->track].slot],HOT);
            number(308,44,TEXT,m->track+1,1,WHITE,NIGHT);
            night_text(267,44,TEXT,"T",ASH);
            for (unsigned j=0;j<7;j++) {
                int x=24+j*115,bg=j==lane?HOT:DECK;
                char key[]={pad_labels(m,0)[j],0};
                box(x,77,111,42,bg);
                box(x+4,84,27,28,j==lane?NIGHT:WHITE);
                print(x+17-width(TEXT,key)/2,106,TEXT,key,j==lane?WHITE:NIGHT,j==lane?NIGHT:WHITE);
                print(x+37,104,SMALL,j==PEN_REPEAT?"RATCH":j==PEN_CHANCE?"PROB":names[j],j==lane?NIGHT:ASH,bg);
            }
            box(24,429,805,49,NIGHT);
            guide(24,"SHIFT",w->fine?"DRAW":"FINE"); guide(215,"M","DETAIL"); guide(402,"HIST","UNDO"); guide(650,"BACK",w->beat?"BEAT":"GRID");
        }
        if (lane==PEN_SEND) {
            box(397,429,240,49,NIGHT);
            guide(402,"ENT",m->fx.enabled&(1u<<m->track)?"SEND ON":"SEND OFF");
        }
        if (w->beat) {
            for (unsigned j=0;j<16;j++)
                box(27+j*50,127,46,5,m->playing && j==m->step?HOT:TRACK);
            box(176,14,70,42,NIGHT);
            night_text(196,44,TEXT,slots[m->tracks[m->track].slot],HOT);
        }
        box(353,14,477,44,NIGHT);
        night_text(369,43,MONO,"STEP",ASH);
        number(462,45,TEXT,m->cursor+1,2,WHITE,NIGHT);
        night_text(516,43,MONO,w->fine?"FINE":names[lane],w->fine?HOT:ASH);
        unsigned v=pen_read(m,m->cursor);
        if (!v && (lane==PEN_SEND || lane==PEN_FILTER || lane==PEN_MOD))
            night_text(721,45,TEXT,"AUTO",WHITE);
        else if (!v && (lane==PEN_NOTE || lane==PEN_GATE)) night_text(721,45,TEXT,"REST",ASH);
        else if (v && lane==PEN_NOTE) {
            const char *const scale[]={"","C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
            night_text(735,45,TEXT,scale[v],WHITE);
            number(735+width(TEXT,scale[v])+16,45,TEXT,patch_at(current(m),m->cursor)->octave+2,1,WHITE,NIGHT);
        }
        else number(807,49,LARGE,lane==PEN_SEND?v-1:lane==PEN_FILTER || lane==PEN_MOD?v-1:v,3,WHITE,NIGHT);
        for (unsigned i=0;i<16;i++) {
            unsigned n=pen_read(m,i);
            if (!first && old_fine==w->fine && old_lane==lane && values[i]==n && i!=old_pos && i!=m->cursor) continue;
            values[i]=n;
            int x=27+50*i,h=n?4+(w->fine?213:238)*n/max[lane]:0,sel=i==m->cursor;
            box(x,135,49,284,NIGHT);
            box(x,137,46,252,sel?TRACK:DECK);
            for (int k=1;k<=3;k++) box(x,389-k*61,46,1,NIGHT);
            if (h) box(x+4,389-h,38,h,sel?WHITE:HOT);
            if (w->fine) {
                box(x,137,46,30,sel?WHITE:INK);
                unsigned unit=lane==PEN_SEND || lane==PEN_FILTER || lane==PEN_MOD;
                if (!n && unit) print(x+11,159,MONO,"--",sel?INK:ASH,sel?WHITE:INK);
                else number(x+40,159,MONO,n-unit,3,sel?INK:WHITE,sel?WHITE:INK);
            }
            number(x+34,412,MONO,i+1,2,sel?HOT:!((i+1)%4)?WHITE:ASH,NIGHT);
        }
        old_pos=m->cursor; old_lane=lane; old_fine=w->fine;
    } else {
        unsigned bars=0;
        for (unsigned i=0;i<w->count;i++) bars+=w->run[i].bars;
        night_text(213,44,TEXT,w->full?"FULL":w->count?"REVIEW":"NO FULL SCENE",HOT);
        number(532,45,TEXT,w->count,2,WHITE,NIGHT); night_text(546,44,MONO,"ROWS",ASH);
        number(740,45,TEXT,bars,1,WHITE,NIGHT); night_text(755,44,MONO,"BARS",ASH);
        if (!w->count) {
            night_text(24,196,LARGE,"NO SCENE CAPTURED",WHITE);
            night_text(25,251,TEXT,"PLAY ONE COMPLETE BAR AFTER LAUNCH.",ASH);
            guide(24,"BACK","CLOSE"); return;
        }
        night_text(24,108,MONO,"ROW",ASH); night_text(110,108,MONO,"SCENE",ASH); night_text(231,108,MONO,"BARS",ASH);
        for (unsigned j=0;j<8 && j+w->bar<w->count;j++) {
            int y=145+j*36,i=j+w->bar;
            number(59,y,MONO,i+1,2,ASH,NIGHT);
            night_text(110,y,TEXT,scene_names[w->run[i].scene],WHITE);
            number(295,y,TEXT,w->run[i].bars,2,HOT,NIGHT);
            for (int k=0;k<16;k++) box(329+k*31,y-17,k%4==3?23:28,17,k>=w->run[i].bars?DECK:k%4?WHITE:HOT);
        }
        if (w->error) night_text(433,106,MONO,"APPEND EXCEEDS 64 ROWS",HOT);
        else if (w->count>8) night_text(638,106,MONO,"L/R PAGE",ASH);
        if (w->count) { guide(24,"A","APPEND"); guide(254,"ENTER","REPLACE SONG"); }
        guide(624,"BACK","DISCARD");
    }
}
