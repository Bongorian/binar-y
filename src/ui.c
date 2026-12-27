#include <stddef.h>
#include "ui.h"
#include "perf.h"
#include "midi.h"
#ifdef UI_TEST
#include <assert.h>
unsigned pixel_writes;
#endif

uint16_t pixels[HEIGHT][WIDTH] __attribute__((aligned(64)));

#define RGB(c) ((((c)>>8)&0xf800)|(((c)>>5)&0x07e0)|(((c)>>3)&31))
// Paper and black are the two surfaces. Orange marks an action or cue.
// Amber marks side B and signal paths, burnt orange is its high-contrast paper ink.
enum {
    BG=RGB(0xf5f3ed), INK=RGB(0x090908), RED=RGB(0xd84200),
    DIM=RGB(0x50504d), LINE=RGB(0xb5b4ae), PALE=RGB(0xe1dfd9),
    GHOST=RGB(0x888781), WHITE=RGB(0xffffff),
    NIGHT=RGB(0x000000), ASH=RGB(0xbdbcb8), TRACK=RGB(0x292929),
    HOT=RGB(0xff5b00), PAST=RGB(0x85847f), AMBER=RGB(0xffa35c), DECK=RGB(0x181818), BURNT=RGB(0xa93c00),
    ROW=RGB(0x3d332d),
    ALARM=RGB(0xff4139), WARN=RGB(0xffa229)
};
#include "type.inc"

// One screen in uncached RAM. Yield even during a large horizontal fill.
static unsigned inverse;
static unsigned pixel_color(unsigned c) {
    if (!inverse || c==HOT || c==RED || c==WARN || c==ALARM) return c;
    return c==AMBER?BURNT:c==BURNT?AMBER:c^65535;
}
static void box(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t color) {
#ifdef UI_TEST
    assert(x+w<=WIDTH && y+h<=HEIGHT);
    pixel_writes+=w*h;
#endif
    color=pixel_color(color);
    static unsigned work;
    for (unsigned j=y;j<y+h;++j) {
        for (unsigned i=0;i<w;) {
            unsigned end=w-i>128?i+128:w;
            work+=end-i;
            uint16_t *dst=&pixels[j][x+i];
            unsigned count=end-i;
            if ((uintptr_t)dst&2) { *dst++=color; --count; }
            typedef uint32_t Pair __attribute__((may_alias));
            Pair *p=(Pair *)dst;
            uint32_t pair=color*65537u;
            while (count>=16) {
                p[0]=p[1]=p[2]=p[3]=p[4]=p[5]=p[6]=p[7]=pair;
                p+=8;
                count-=16;
            }
            while (count>=2) { *p++=pair; count-=2; }
            if (count) *(uint16_t *)p=color;
            i=end;
            if (work>=128) { service(); work=0; }
        }
    }
}

// Two intermediate coverage levels. Rasterization is done on the build host.
static unsigned blend(unsigned a,unsigned b) {
    unsigned rb=((a&0xf81f)*2+(b&0xf81f));
    unsigned g=((a&0x7e0)*2+(b&0x7e0));
    return ((rb>>11)/3<<11)|(((g>>5)/3)<<5)|((rb&127)/3);
}

static const Glyph *glyph(enum Face face,int c) {
#ifdef UI_TEST
    assert(c>=32 && c<=122 && atlas[face][c-32].advance);
#endif
    return &atlas[face][c-32];
}

static int width(enum Face face,const char *s) {
    int w=0;
    while (*s) w+=glyph(face,*s++)->advance;
    return w;
}

static void print(int x,int base,enum Face face,const char *s,unsigned color,unsigned bg) {
    color=pixel_color(color); bg=pixel_color(bg);
    uint16_t ink[]={bg,blend(bg,color),blend(color,bg),color};
    while (*s) {
        const Glyph *g=glyph(face,*s++);
        int left=x+g->left,top=base+g->top;
#ifdef UI_TEST
        assert(left>=0 && left+g->w<=WIDTH && top>=0 && top+g->h<=HEIGHT);
#endif
        const uint8_t *p=coverage+g->offset;
        unsigned n=0;
        for (int y=0;y<g->h;++y) {
            if (!(y&3)) service();
            for (int i=0;i<g->w;++i,++n) {
                unsigned v=(p[n>>2]>>(2*(n&3)))&3;
                if (!v) continue;
                pixels[top+y][left+i]=ink[v];
#ifdef UI_TEST
                ++pixel_writes;
#endif
            }
        }
        x+=g->advance;
    }
}

static void label(int x,int y,enum Face f,const char *s,unsigned c) {
    print(x,y,f,s,c,BG);
}
static void right(int x,int y,enum Face f,const char *s,unsigned c) {
    label(x-width(f,s),y,f,s,c);
}
static void number(int x,int y,enum Face f,unsigned n,unsigned min,unsigned c,unsigned bg) {
    char buf[11];
    char *p=buf+10;
    *p=0;
    do {
        *--p='0'+n%10;
        n/=10;
        if (min) --min;
    } while (n || min);
    print(x-width(f,p),y,f,p,c,bg);
}

static void night_text(int x,int y,enum Face f,const char *s,unsigned c) {
    print(x,y,f,s,c,NIGHT);
}

// Keep names inside their own columns. Detail views retain the full name.
static unsigned name_fit(int x,int end,int y,enum Face face,const char *name,unsigned fg,unsigned bg) {
    int room=end-x;
    int span=width(face,name);
    if (span<=room) { print(x,y,face,name,fg,bg); return span; }
    char short_name[5]={0};
    for (unsigned i=0;i<4 && name[i];++i) short_name[i]=name[i];
    if (width(face,short_name)>room) face=MONO;
    if (width(face,short_name)>room) face=SMALL;
    for (unsigned n=4;n && width(face,short_name)>room;--n) short_name[n-1]=0;
    print(x,y,face,short_name,fg,bg);
    return width(face,short_name);
}

static void triangle_mark(int x,int y,int half,unsigned color) {
    for (int i=0;i<half;++i) box(x+2*i,y+i,2,2*(half-i),color);
}

static const char *const voices[]={"RASP","BEND","FOLD","RUST","SUB","SYNC","WIRE","BITE",
    "KICK","SNAR","CLAP","HAT","ACID","REES","PLUK","ZAP",
    "PC1","PC2","PC3","PC4","PC5","PC6","PC7","PC8","VOW","BELL","RAZR","PING","WAVE","SUBKICK","LOGIC"};
_Static_assert(sizeof voices/sizeof *voices==MODELS,"model labels");

// DRIVE retains saturation and also shapes the indicated oscillator.
static const char *shape(unsigned tone) {
    static const char *const names[TONES]={
        "BEND","DRIVE","FOLD","DRIVE","DRIVE","DRIVE","RING","WIDTH",
        "HIT","DRIVE","DRIVE","DRIVE","SWEEP","BEAT","DRIVE","DRIVE"
    };
    return tone<TONES?names[tone]:tone==DEEP?"HIT":"DRIVE";
}

void ui_splash(unsigned model) {
    box(0,0,WIDTH,HEIGHT,BG);
    int x=(WIDTH-82-width(GIANT,"binar-y"))/2;
    for (unsigned i=0;i<16;++i)
        if (0xb975&(1u<<i)) box(x+i%4*16,200+i/4*16,14,14,RED);
    label(x+82,257,GIANT,"binar-y",INK);
    right(830,454,MONO,model==4?"PW-SH4":"PW-SH5",DIM);
}

static const char *output_name(enum output out,unsigned vol,unsigned fault,char name[6]) {
    if (out==FAULT) {
        if (!fault) return "ERROR";
        name[0]='D'; name[1]='0'+fault; name[2]=0;
        return name;
    }
    if (out!=HP && out!=SPK) return "MUTE";
    name[0]=out==HP?'H':'S'; name[1]='P'; name[2]=out==HP?' ':'K';
    name[3]='0'+vol/10; name[4]='0'+vol%10; name[5]=0;
    return name;
}

static const char *const pitch[]={"","C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

enum { HEADER_CONTEXT_X=184, HEADER_TRACK_X=426, HEADER_TRACK_W=76, HEADER_BASE=43 };

static void header_rule(void) {
    box(24,65,806,2,TRACK);
}

static unsigned header_track_state(const Machine *m,unsigned track) {
    const Song *s=&m->song;
    unsigned scene=!m->playing && s->mode && s->length?s->row[s->pos].scene:0;
    unsigned mutes=scene?m->scenes.bank[scene-1].muted:m->muted;
    if (mutes&(1u<<track)) return 1;
    return (row_cuts(m)&(1u<<track))?2:0;
}

static void header_track(const Machine *m,unsigned track) {
    unsigned state=header_track_state(m,track),bg=state==1?ROW:DECK;
    const char text[]={'T','1'+track,0};
    box(HEADER_TRACK_X,19,HEADER_TRACK_W,32,bg);
    print(HEADER_TRACK_X+14,HEADER_BASE,MONO,text,WHITE,bg);
    if (state==1) print(HEADER_TRACK_X+51,HEADER_BASE,MONO,"M",HOT,bg);
    else if (state==2) print(HEADER_TRACK_X+51,HEADER_BASE,MONO,"-",ASH,bg);
    else box(HEADER_TRACK_X+53,31,7,7,HOT);
}

// The screen owns the area left of the track badge. These three slots
// keep their coordinates when navigation, playback or output changes.
static void header_cluster(const Machine *m,enum output out,unsigned vol,unsigned fault) {
    unsigned track=m->track;
    if (m->play.page==TOUCH_VIEW && (m->play.mode==MORPH || m->play.mode==DUAL_PAD) && !m->play.all)
        track=m->play.focus;
    header_track(m,track);
    box(528,21,1,28,TRACK);
    number(617,HEADER_BASE,TEXT,m->bpm,1,WHITE,NIGHT);
    night_text(628,HEADER_BASE,SMALL,"BPM",ASH);
    box(696,21,1,28,TRACK);
    char name[6];
    const char *value=output_name(out,vol,fault,name);
    night_text(830-width(MONO,value),HEADER_BASE,MONO,value,out<=OFF?HOT:WHITE);
}

static const char *const scene_names[]={"","S1","S2","S3","S4","S5","S6","S7","S8"};
static const char *const slots[]={"1A","1B","2A","2B","3A","3B","4A","4B"};
static int column_x(unsigned i) { return 24+49*i+9*(i/4); }

#include "flow_ui.inc"

static void transport(const Machine *m,enum output out,unsigned vol,unsigned fault) {
    static const struct { const char *name; unsigned char rows[8]; } titles[]={
        {"GRID", {0xaa,0,0xaa,0,0xaa,0,0xaa,0}},
        {"VOICE",{0,0x10,0x14,0x54,0xff,0x2a,0x28,8}},
        {"SONG", {0xfc,0xfc,0,0x3f,0x3f,0,0xf8,0xf8}},
        {"BITS", {0xcc,0xcc,0,0x33,0x33,0,0xcc,0xcc}},
        {"TONE", {0xfe,0x82,0xfe,0,0xfe,0x82,0xfe,0}},
        {"PREP", {0x08,0x0c,6,0xff,0xff,6,0x0c,8}}
    };
    const Song *s=&m->song;
    int arrangement=s->mode && !m->studio;
    unsigned page=m->studio==PREP?5:m->tone_pick?4:arrangement?(m->bits?3:2):m->sound_page?1:0;
    box(0,0,WIDTH,68,NIGHT);
    header_rule();
    for (unsigned y=0;y<8;y++)
        for (unsigned x=0;x<8;x++)
            if (titles[page].rows[y]&(128>>x))
                box(24+x*4,18+y*4,page?4:6,page?4:6,(page?y==4:2*y+x/2==m->cursor)?WHITE:HOT);
    night_text(75,44,TEXT,titles[page].name,WHITE);
    if (arrangement) {
        number(209,HEADER_BASE,MONO,s->length?s->pos+1:0,2,WHITE,NIGHT);
        night_text(219,HEADER_BASE,MONO,"/",PAST);
        number(261,HEADER_BASE,MONO,s->length,2,ASH,NIGHT);
        night_text(277,HEADER_BASE,SMALL,s->loop?"LOOP":"ONCE",ASH);
    } else {
        unsigned slot=m->tracks[m->track].slot;
        night_text(HEADER_CONTEXT_X,HEADER_BASE,MONO,slots[slot],HOT);
        if (m->studio==PREP || slot!=m->tracks[m->track].next) {
            int prep=m->studio==PREP;
            night_text(227,HEADER_BASE,SMALL,prep?"EDIT":"NEXT",ASH);
            night_text(285,HEADER_BASE,MONO,slots[prep?slot^1:m->tracks[m->track].next],WHITE);
        } else if (m->tone_pick && m->tone_target) {
            night_text(227,HEADER_BASE,SMALL,m->tone_target==TONE_MAIN?"MAIN TONE":"STEP",ASH);
            if (m->tone_target==TONE_STEP) number(303,HEADER_BASE,MONO,m->cursor+1,2,WHITE,NIGHT);
        } else if (m->flow.linked) {
            night_text(227,HEADER_BASE,SMALL,"ROW",ASH);
            number(303,HEADER_BASE,MONO,s->pos+1,2,WHITE,NIGHT);
            unsigned id=s->row[s->pos].scene;
            if (id) night_text(316,HEADER_BASE,SMALL,scene_names[id],HOT);
        } else {
            night_text(227,HEADER_BASE,SMALL,"STEP",ASH);
            number(303,HEADER_BASE,MONO,m->cursor+1,2,WHITE,NIGHT);
        }
    }
    const char *usb[]={ "STOP","USB",m->ports==MIDI_RX?"IN":m->ports==MIDI_TX?"OUT":"IN+OUT","USB ERR" };
    const char *state=m->midi && !m->playing?usb[m->midi]:m->playing?"PLAY":s->ended?"END":"STOP";
    night_text(402-width(SMALL,state),HEADER_BASE,SMALL,state,m->playing || m->midi==MIDI_ERROR?HOT:ASH);
    header_cluster(m,out,vol,fault);
}

static const char *const hints[]={"","STOP FIRST","MUTE FIRST","BANK FULL","COPIED","SONG FULL","C  ADD ROW",
    "NO CLIP","UNDO","REDO","NO UNDO","TEST","OUTPUT OFF","SIDE BUSY","NO SCENES","EMPTY SCENE","- UNLINK","UNLINKED","EMPTY PCM","NO MIDI OUT","NO MIDI IN","SET 01 + 16","WAIT BAR","WAVE FULL"};

static void status(const Machine *m) {
    static const char *const states[]={"RAM ONLY","SD OK","RECOVER","SD ERROR","SAVED","SAVING"};
    const char *s=states[m->storage];
    if (m->changed && (m->storage==SD_OK || m->storage==SD_SAVED)) s=m->model==4?"ENT  SAVE":"HOME SAVE";
    if (m->studio==PREP) s="NEXT BAR";
    if (m->notice) s=hints[m->notice];
    box(680,429,160,45,INK);
    int x=830-width(MONO,s);
    if (m->changed || m->storage==SD_FAILED) box(x-18,447,9,9,HOT);
    print(x,458,MONO,s,WHITE,INK);
}

static void fixed(const Machine *m) {
    box(0,68,WIDTH,2,INK);
    box(0,70,427,352,BG);
    box(427,70,427,352,NIGHT);
    box(0,422,854,58,INK);
    const char *help=m->tone_pick==TONE_FACTORY?"UP/DN PRESET   L/R BANK   ENT APPLY   C MODELS":
        m->tone_pick?"ENT SET   SHIFT BANK   C FACTORY   BACK CANCEL":
        m->scene_pick==2?"TAP TO ADD   ENTER DONE   SHIFT SINGLE":
        m->scene_pick?(m->column5?"TAP OR KEY   SHIFT CHAIN   BACK CANCEL":"TAP OR KEY    BACK CANCEL"):
        m->song.mode && m->song.length && m->song.row[m->song.pos].scene?
        "BS ADD  Z/X SCENE  E/R BARS  G/H COARSE  C DUP  D CUT":
        m->song.mode?
        (m->bits?"Z/X BIT  C FLIP  J/L A/B  D ALT  UP CLONE  SHIFT LIST":
                 "BS SCENE  C ADD  D CUT  Z/X PAIR  E/R BARS  G/H COARSE"):
        (m->sound_page?"UP FIELD  L/R VALUE  G/H COARSE  BS TONE  P MIC":
                       m->model==4?"Z/X STEP  E/R PITCH  SP MOTION  BS TONE  SHIFT VOICE T PERF":
                        "Z/X STEP  E/R PITCH  DN MOTION  BS TONE  SHIFT VOICE U PERF");
    if (m->model!=4 && !m->tone_pick && !m->scene_pick)
        help=m->bits?"L/R BIT  ENT FLIP  UP CLONE  BACK LIST":
             m->song.mode && m->column5?"SPACE PLAY   AUDIO HP   VOL -/+   ENT FROM ROW":
             m->song.mode?"UP/DN ROW  L/R BARS  ENT PLAY  DEL CUT  HOME MENU":
             m->sound_page?"UP/DN FIELD  L/R VALUE  G/H COARSE  P MIC":
             m->column5?"ARROWS STEP  ENT NOTE  LIST TONE  F VOICE  M MOTION":
             "ARROWS STEP  ENT NOTE  DEL REST  SHIFT VOICE";
    if (m->studio==PREP) help="TAP NOTE   O COPY   - LAUNCH   BACK LIVE";
    if (m->column5 && m->tone_pick==TONE_EXTRA) help="ENT SET  M SAMPLE  C FACTORY  BACK EXIT";
    if (m->column5) {
        if (m->tone_pick) {
            if (m->tone_pick==TONE_FACTORY)
                guide_row(458,INK,(GuidePair[]){{"ENT","APPLY"},{"U/D","PRESET"},{"C","MODELS"}},3);
            else if (m->tone_pick==TONE_EXTRA && m->tone_target==TONE_CURRENT)
                guide_row(458,INK,(GuidePair[]){{"ENT","SET"},{"SHIFT","BANK"},{"M","SAMPLE"},{"C","FACTORY"}},4);
            else
                guide_row(458,INK,(GuidePair[]){{"ENT","SET"},{"SHIFT","BANK"},{"C","FACTORY"}},3);
            footer_back_at(670,INK,"EXIT");
        } else if (m->scene_pick) {
            guide_row(458,INK,(GuidePair[]){{"Z/-","SCENE"},{"SHIFT",m->scene_pick==2?"SINGLE":"CHAIN"},{"ENT","DONE"}},3);
        } else if (m->studio==PREP) {
            guide_row(458,INK,(GuidePair[]){{"O","COPY"},{"-","LAUNCH"}},2);
            footer_back_at(670,INK,"LIVE");
        } else if (m->bits) {
            guide_row(458,INK,(GuidePair[]){{"L/R","BIT"},{"ENT","FLIP"},{"UP","CLONE"},{"BACK","LIST"}},4);
        } else if (m->song.mode && !m->studio) {
            guide_row(458,INK,(GuidePair[]){{"TOOL","PARTS"},{"HIST","SCENES"},{"ENT","PLAY ROW"}},3);
        } else if (m->sound_page) {
            guide_row(458,INK,(GuidePair[]){{"U/D","FIELD"},{"L/R","VALUE"},{"G/H","COARSE"}},3);
            if (!m->playing) guide_at(VOICE_MIC_X,458,"P","MIC",INK);
            footer_back_at(670,INK,m->playing?"LIVE":"EXIT");
        } else if (m->flow.linked) {
            guide_row(458,INK,(GuidePair[]){{"ENT","NOTE"},{"N","BEAT"},{"P","DRAW"}},3);
            footer_back_at(670,INK,"PARTS");
        } else if (m->playing) {
            guide_row(458,INK,(GuidePair[]){{"ENT","NOTE"},{"T","TONE"},{"EIWA","VOICE"}},3);
            footer_back_at(670,INK,"LIVE");
        } else {
            guide_row(458,INK,(GuidePair[]){{"ENT","NOTE"},{"T","TONE"},{"N","BEAT"},{"P","DRAW"},{"EIWA","VOICE"}},5);
        }
    } else print(24,458,MONO,help,WHITE,INK);
}

// The same cursor and parameter scale are used on both sides of the seam.
static unsigned local_step(const Machine *m,unsigned t) {
    return m->head[t].length?m->head[t].index:m->step;
}

static void grid_cell(unsigned side,unsigned i,unsigned note,Patch p,int locked,
                      int focus,int cursor,int playing,int outside,int tone_button) {
    int x=24+427*side+96*(i%4),y=133+65*(i/4);
    unsigned fg=side?WHITE:INK;
    unsigned bg=focus?HOT:outside?(side?NIGHT:BG):side?(note?TRACK:DECK):(note?WHITE:PALE);
    if (outside) fg=side?PAST:GHOST;
    unsigned dim=focus?INK:side?ASH:DIM;
    box(x,y,91,60,bg);
    number(x+30,y+21,MONO,i+1,2,dim,bg);
    if (cursor && !focus) box(x,y,91,3,side?HOT:BURNT);
    if (playing) box(x,y,91,5,focus?INK:HOT);
    if (tone_button && note) {
        unsigned cap=locked?HOT:side?DECK:BG;
        box(x+GRID_LOCK_X,y+GRID_LOCK_Y,GRID_LOCK_W,GRID_LOCK_H,cap);
        print(x+GRID_LOCK_X+8,y+19,SMALL,"T",locked?INK:dim,cap);
    } else if (locked) box(x+72,y+10,9,9,focus?INK:side?HOT:BURNT);
    if (note) {
        print(x+9,y+47,TEXT,pitch[note],focus?INK:fg,bg);
        number(x+10+width(TEXT,pitch[note])+13,y+47,TEXT,p.octave+2,1,focus?INK:fg,bg);
        box(x+9,y+53,9*gate_units(p),3,focus?INK:side && !outside?HOT:fg);
    } else box(x+10,y+40,18,2,focus?INK:side?PAST:LINE);

}

static void grid_view(Machine *m,int first) {
    static unsigned header[2],cells[2][16];
    for (unsigned side=0;side<2;++side) {
        unsigned slot=(m->tracks[m->track].slot&~1u)+side;
        Pattern *pat=&m->bank[m->track][slot];
        int sounding=slot==m->tracks[m->track].slot;
        int active=sounding^(m->studio==PREP),x=24+427*side;
        int editable=grid_touchable(m) && (!m->playing || sounding);
        unsigned bg=side?NIGHT:BG,fg=side?WHITE:INK,dim=side?ASH:DIM;
        unsigned pos=m->cursor;
        Patch p=*patch_at(pat,pos);
        unsigned lock=(pat->locks>>pos)&1;
        unsigned id=patch_code(p)|(active<<18)|(lock<<19)|(slot<<20)|
            (pat->live.tone<<23)|(editable<<28);
        if (first || id!=header[side]) {
            box(x,77,380,52,bg);
            box(x,86,40,33,active?HOT:fg);
            print(x+6,111,TEXT,slots[slot],active?INK:bg,active?HOT:fg);
            if (editable) {
                box(x+GRID_TONE_X,86,GRID_TONE_W,33,side?DECK:PALE);
                name_fit(x+GRID_TONE_X+9,x+GRID_TONE_X+91,110,TEXT,voices[pat->live.tone],fg,side?DECK:PALE);
                print(x+GRID_TONE_X+96,108,SMALL,"MAIN",dim,side?DECK:PALE);
            } else {
                name_fit(x+57,x+158,111,TEXT,voices[p.tone],fg,bg);
                print(x+165,109,MONO,lock?"LOCK":"MAIN",dim,bg);
            }
            if (m->studio==PREP) print(x+313,109,MONO,active?"EDIT":"PLAY",active?HOT:fg,bg);
            box(x,393,380,26,bg);
            const unsigned values[]={p.drive,p.crush,gate_units(p)};
            const char *titles[]={shape(p.tone),"CRUSH","GATE"};
            for (int j=0;j<3;++j) {
                print(x+j*139,411,SMALL,titles[j],dim,bg);
                number(x+j*139+99,413,TEXT,values[j],2,fg,bg);
            }
        }
        for (unsigned i=0;i<16;++i) {
            unsigned note=pat->note[i];
            Patch v=*patch_at(pat,i);
            unsigned locked=(pat->locks>>i)&1,sel=i==pos,play=sounding && m->playing && i==local_step(m,m->track);
            int outside=i>=steps_in(pat->motion.rhythm.length);
            unsigned cell=note|(v.octave<<4)|(v.gate<<6)|(locked<<9)|(sel<<10)|((sel&&active)<<11)|(play<<12)|(outside<<13);
            if (first || cell!=cells[side][i] || id!=header[side]) {
                if (m->studio!=PREP) {
                    int h=note?6+note*2:2;
                    box(x+251+i*8,87,6,30,bg);
                    box(x+251+i*8,117-h,6,h,sel?HOT:side?ASH:DIM);
                }
                grid_cell(side,i,note,v,locked,active && sel,sel,play,outside,editable);
            }
            cells[side][i]=cell;
        }
        header[side]=id;
    }
}

// Private oscillator state. No samples from the plot reach the DMA buffers.
static void scope_at(int x,unsigned side,const Pattern *pat,Patch p,unsigned note,unsigned pos,const int8_t *wave,int cy,int amp) {
    unsigned line=side?TRACK:LINE;
    for (int i=0;i<=8;++i) box(x+47*i,cy-amp-3,1,2*amp+6,line);
    for (int i=0;i<376;i+=6) box(x+i,cy,3,1,line);
    Voice v;
    voice_reset(&v);
    if (p.tone==WTAB) v.wave=wave;
    int prev=cy;
    for (int i=0;i<376;++i) {
        if (!(i&7)) service();
        int top=prev,bottom=prev;
        for (int j=0;j<4;++j) {
            unsigned tick=(4*i+j)*240;
            int s=synth(&v,&p,note?note:1,tick);
            // Preview what the player hears: the pattern filter included.
            if (pat->motion.filter) s=filter_point(&v,&pat->motion,pos,tick,s);
            prev=cy-((s*amp)>>10);
            if (prev<top) top=prev;
            if (prev>bottom) bottom=prev;
        }
        box(x+i,top,2,bottom-top+2,side?AMBER:RED);
    }
}
static void voice_view(Machine *m,int first) {
    static unsigned last[2];
    for (unsigned side=0;side<2;++side) {
        unsigned slot=(m->tracks[m->track].slot&~1u)+side,pos=m->cursor;
        Pattern *pat=&m->bank[m->track][slot];
        Patch p=*patch_at(pat,pos);
        int x=VOICE_X+VOICE_SIDE*side,active=slot==m->tracks[m->track].slot;
        unsigned locked=(pat->locks>>pos)&1,note=pat->note[pos];
        unsigned bg=side?NIGHT:BG,fg=side?WHITE:INK,dim=side?ASH:DIM;
        unsigned id=patch_code(p)|(slot<<18)|(note<<21)|(locked<<25)|(active<<26)|
            (((active || m->field==LEVEL)?m->field:0u)<<27)|((unsigned)!!m->playing<<31);
        static unsigned last_level[2],last_filt[2],last_ext[2],last_panel[2];
        unsigned level=m->tracks[m->track].level;
        unsigned filt=pat->motion.filter|(mod_value(&pat->motion,0,pos)<<2)|(mod_value(&pat->motion,1,pos)<<9);
        unsigned ext=p.decay|(p.color<<4)|(p.shape<<8);
        int refilt=filt!=last_filt[side], repatch=ext!=last_ext[side];
        if (first || last[side]!=id || level!=last_level[side] || refilt || repatch || last_panel[side]!=m->engine_panel) {
            last_panel[side]=m->engine_panel;
            last_ext[side]=ext;
            last_level[side]=level;
            last_filt[side]=filt;
            unsigned line=side?TRACK:LINE;
            box(x,79,VOICE_W,44,bg);
            box(x,89,34,26,active?HOT:fg);
            print(x+6,108,MONO,slots[slot],active?INK:bg,active?HOT:fg);
            int named=is_pcm(p.tone) && (m->cuts[p.tone-TONES].flags&MIC_CUT) && mic_name[p.tone-TONES][0];
            const char *preset_name=NULL;
            if (library.patch_ready) for (unsigned i=0;i<USER_PRESETS;++i) {
                const Preset *candidate=&library.user[i];
                if (candidate->name[0] && patch_id(candidate->patch)==patch_id(p) &&
                    candidate->filter==pat->motion.filter && candidate->cutoff==pat->motion.mod[CUTOFF][pos] &&
                    candidate->resonance==pat->motion.mod[RESONANCE][pos]) {
                    preset_name=candidate->name;
                    break;
                }
            }
            if (!preset_name) {
                int signature=factory_match(p);
                if (signature>=0) preset_name=factory_preset[signature].name;
            }
            const char *sound_name=preset_name?preset_name:named?mic_name[p.tone-TONES]:voices[p.tone];
            int stacked=preset_name || named;
            name_fit(x+47,x+(active?169:182),stacked?100:110,named && !preset_name?MONO:TEXT,sound_name,fg,bg);
            if (stacked) name_fit(x+47,x+169,118,MONO,voices[p.tone],dim,bg);
            if (active) triangle_mark(x+170,100,5,dim);
            if (active && m->field==MODEL) box(x+47,120,125,2,HOT);
            print(x+190,108,SMALL,locked?"LOCK":"MAIN",dim,bg);
            if (active) {
                const char *plot=p.tone==WTAB?"WAVE":is_pcm(p.tone) && !m->playing?"SAMPLE":"DRAG";
                print(x+246,108,SMALL,plot,dim,bg);
            }
            if (note) {
                int right_edge=x+374;
                int note_x=right_edge-width(MONO,pitch[note])-15;
                print(note_x,108,MONO,pitch[note],fg,bg);
                number(right_edge,108,MONO,p.octave+2,1,fg,bg);
            } else print(x+330,108,SMALL,"REST",dim,bg);
            if (first || refilt || repatch || ((last[side]^id)&(0x3ffffu|(15u<<21)))) {
                box(x,VOICE_PLOT_TOP,VOICE_W,VOICE_PLOT_END-VOICE_PLOT_TOP,bg);
                scope_at(x,side,pat,p,note,pos,p.tone==WTAB?m->waves[p.color&(WAVES-1)]:NULL,151,22);
            }
            box(x,186,VOICE_W,213,bg);
            print(x+8,205,SMALL,"VOICE",dim,bg);
            print(x+207,205,SMALL,m->engine_panel?"ENGINE":"FILTER",dim,bg);
            if (active) {
                int tab=x+VOICE_PRESET_X-VOICE_X;
                unsigned fill=side?DECK:PALE;
                box(tab,188,VOICE_PRESET_W,23,fill);
                print(tab+(VOICE_PRESET_W-width(SMALL,"PRESETS"))/2,205,SMALL,"PRESETS",fg,fill);
                const char *panel=m->engine_panel?"Q MIX":"Q ENGINE";
                print(x+VOICE_W-8-width(SMALL,panel),205,SMALL,panel,side?AMBER:BURNT,bg);
            }
            box(x+187,194,1,195,line);
            const char *names[]={"OCT","GATE",shape(p.tone),"CRUSH","DECAY",p.tone==WTAB?"TABLE":p.tone==SUB?"DEPTH":p.tone==DEEP?"BODY":"COLOR",
                "TYPE","CUT","RES","LEVEL","ATTACK","FOLD"};
            unsigned levels[]={p.octave,gate_units(p),p.drive,p.crush,p.decay,p.color,
                pat->motion.filter,mod_value(&pat->motion,0,pos),mod_value(&pat->motion,1,pos),level,p.shape>>4,p.shape&15};
            unsigned maximum[]={2,8,15,max_crush(p.tone),15,p.tone==WTAB?WAVES:15,3,128,128,16,15,15};
            if (p.tone==WTAB) levels[5]=(p.color&(WAVES-1))+1;
            for (unsigned i=0;i<10;++i) {
                unsigned field=voice_row(m->engine_panel,i/5,i%5);
                if (field==FIELDS) continue;
                unsigned j=field-1;
                int col=i>=5?x+VOICE_COL:x,y=VOICE_Y+VOICE_DY*(i%5);
                int selected=active && m->field==field;
                unsigned base=selected?(side?DECK:PALE):bg,text=selected?(side?HOT:BURNT):fg;
                if (selected) {
                    box(col,y,VOICE_ROW_W,35,base);
                    box(col,y,3,35,HOT);
                }
                print(col+8,y+16,SMALL,names[j],text,base);
                if (j==6) {
                    static const char *const types[]={"OFF","LP","BP","HP"};
                    for (unsigned k=0;k<4;k++) {
                        int bx=col+8+41*k,on=k==levels[j];
                        unsigned chip=on?HOT:base;
                        box(bx,y+18,39,16,chip);
                        print(bx+(39-width(SMALL,types[k]))/2,y+32,SMALL,types[k],on?INK:dim,chip);
                    }
                } else {
                    int is_filter=j==7 || j==8;
                    if (is_filter && !pat->motion.mod[j-7][pos])
                        print(col+122,y+16,MONO,"AUTO",dim,base);
                    else
                        number(col+169,y+16,MONO,j==0?levels[j]+2:is_filter?levels[j]-1:levels[j],1,text,base);
                    unsigned w=VOICE_SLIDER_W*levels[j]/maximum[j];
                    box(col+VOICE_SLIDER_X,y+23,VOICE_SLIDER_W,4,line);
                    if (w) box(col+VOICE_SLIDER_X,y+23,w,4,text);
                }
            }
        }
        last[side]=id;
    }
    // Keep note and lock positions visible when editing an individual hit.
    Pattern *pattern=current(m);
    unsigned step=m->playing?local_step(m,m->track)+1:0;
    static unsigned last_cells[16];
    for (unsigned i=0;i<16;++i) {
        unsigned hit=pattern->note[i]!=0,lock=(pattern->locks>>i)&1;
        unsigned id=hit|(lock<<1)|((i==m->cursor)<<2)|((step==i+1)<<3);
        if (!first && last_cells[i]==id) continue;
        unsigned bg=i<8?BG:NIGHT,fg=i<8?INK:WHITE;
        int x=column_x(i);
        box(x,402,44,16,bg);
        box(x,407,44,6,i==m->cursor?HOT:hit?fg:i<8?LINE:TRACK);
        if (lock) box(x+17,402,10,4,HOT);
        if (step==i+1) box(x,415,44,3,HOT);
        last_cells[i]=id;
    }
}

static void tone_tabs(unsigned bank,int lock) {
    static const char *const tabs[]={"SYNTH","PCM + SYNTH","FACTORY"};
    static const char *const detail[]={"16 SYNTH AND DRUM MODELS","8 PCM SLOTS / 7 MODELS","PRESET / ENGINE"};
    for (unsigned i=0;i<sizeof tabs/sizeof *tabs;++i) {
        int x=TONE_TAB_X+TONE_TAB_DX*i,sel=(i+TONE_SYNTH)==bank,w=TONE_TAB_DX-5;
        unsigned bg=sel?INK:PALE;
        box(x,TONE_TAB_Y,w,TONE_TAB_H,bg);
        print(x+(w-width(MONO,tabs[i]))/2,98,MONO,tabs[i],sel?WHITE:DIM,bg);
        if (sel) box(x,103,w,3,HOT);
    }
    night_text(451,99,MONO,bank==TONE_EXTRA && kit_error?"KIT ERROR":detail[bank-TONE_SYNTH],
        bank==TONE_EXTRA && kit_error?HOT:ASH);
    night_text(760,99,MONO,lock?"LOCK":"MAIN",ASH);
}

static void pcm_picker(const Machine *m,unsigned tone,unsigned saved,int refresh,unsigned before) {
    static const char *const detail[]={"FORMANT","GLASS FM","XOR SAW","DROP","USER TABLE","SUB KICK","LOGIC FOLD"};
    for (unsigned side=0;side<2;++side) {
        int x=24+427*side,bg=side?NIGHT:BG,fg=side?WHITE:INK,dim=side?ASH:DIM;
        if (refresh) box(x,111,380,308,bg);
        for (unsigned row=0;row<tone_rows(2,side);row++) {
            unsigned i=tone_cell(2,side,row);
            if (!refresh && i!=tone && i!=before) continue;
            int y=115+38*row,sel=tone==i;
            int base=sel?HOT:bg,text=sel?INK:fg;
            char key[]={pad_labels(m,i>=EXTRA)[i%8],0};
            box(x,y,380,35,base);
            if (!sel) box(x,y,380,1,side?TRACK:LINE);
            print(x+10,y+27,MONO,key,sel?INK:side?AMBER:RED,base);
            if (saved==i) box(x+33,y+16,8,8,text);
            name_fit(x+54,x+(is_pcm(i)?139:174),y+28,TEXT,voices[i],text,base);
            if (is_pcm(i)) {
                unsigned slot=i-TONES,n=pcm_length[slot];
                if ((m->cuts[slot].flags&MIC_CUT) && mic_name[slot][0])
                    name_fit(x+147,x+282,y+27,MONO,mic_name[slot],sel?INK:dim,base);
                else if (kit_factory && !(m->cuts[slot].flags&MIC_CUT))
                    name_fit(x+147,x+282,y+27,MONO,factory_sample[slot],sel?INK:dim,base);
                if (n) {
                    number(x+326,y+27,MONO,n*1000/22050,1,text,base);
                    print(x+337,y+27,MONO,"MS",text,base);
                } else print(x+289,y+27,MONO,"EMPTY",sel?INK:dim,base);
            } else print(x+185,y+27,MONO,detail[i-EXTRA],sel?INK:side?AMBER:RED,base);
        }
    }
}

static void factory_picker(unsigned choice,int current,unsigned before,int refresh) {
    for (unsigned side=0;side<2;++side) {
        int x=24+427*side,bg=side?NIGHT:BG,fg=side?WHITE:INK;
        if (refresh) box(x,111,380,308,bg);
        for (unsigned row=0;row<8;++row) {
            unsigned i=(choice&~15u)+8*side+row;
            if (i>=FACTORY_COUNT) break;
            if (!refresh && i!=choice && i!=before) continue;
            int y=115+38*row,selected=i==choice;
            unsigned base=selected?HOT:bg,text=selected?INK:fg;
            box(x,y,380,35,base);
            number(x+28,y+26,MONO,i+1,2,selected?INK:side?ASH:DIM,base);
            if ((int)i==current) box(x+35,y+15,8,8,text);
            name_fit(x+54,x+239,y+27,TEXT,factory_preset[i].name,text,base);
            print(x+254,y+26,MONO,voices[factory_preset[i].patch.tone],selected?INK:side?AMBER:DIM,base);
        }
    }
}

static void tone_picker(Machine *m,int first) {
    static const char *const detail[TONES]={
        "PHASE BEND","PITCH DIVE","FM FOLD","NOISE / XOR",
        "LOW SQUARE","HARD SYNC","RING FEED","PULSE PAIR",
        "FM BEATER","DUAL SHELL","TRIPLE HIT","METAL HAT",
        "SAW / PULSE","DETUNE","PLUCK","LASER"
    };
    Pattern *pat=current(m);
    unsigned lock=m->tone_target!=TONE_MAIN && (pat->locks&(1u<<m->cursor));
    Patch patch=lock?pat->stored[m->cursor]:pat->live;
    unsigned saved=patch.tone,tone=m->tone_choice;
    static unsigned last;
    int signature=m->tone_pick==TONE_FACTORY?factory_match(patch):-1;
    unsigned id=tone|(lock<<5)|(m->model<<6)|(saved<<10)|(m->column5<<15)|
        (m->tone_pick<<16)|((unsigned)(signature+1)<<18);
    if (!first && id==last) return;
    unsigned before=last&31;
    int refresh=first || ((last^id)&~31u) || (m->tone_pick==TONE_FACTORY && (before/16!=tone/16));
    last=id;
    if (refresh) tone_tabs(m->tone_pick,lock);
    if (m->tone_pick==TONE_EXTRA) { pcm_picker(m,tone,saved,refresh,before); return; }
    if (m->tone_pick==TONE_FACTORY) { factory_picker(tone,signature,before,refresh); return; }
    for (unsigned side=0;side<2;++side) {
        unsigned x=24+427*side,bg=side?NIGHT:BG,fg=side?WHITE:INK,dim=side?ASH:DIM;
        if (refresh) box(x,111,380,308,bg);
        for (unsigned j=0;j<8;++j) {
            unsigned i=8*side+j,y=115+38*j;
            unsigned base=tone==i?HOT:bg,text=tone==i?INK:fg;
            char key[]={pad_labels(m,side)[j],0};
            if (!refresh && i!=tone && i!=before) continue;
            box(x,y,380,35,base);
            if (tone!=i) box(x,y,380,1,side?TRACK:LINE);
            if (saved==i) box(x+33,y+14,8,8,text);
            print(x+10,y+25,MONO,key,tone==i?INK:side?AMBER:RED,base);
            print(x+54,y+26,TEXT,voices[i],text,base);
            print(x+218,y+25,MONO,detail[i],tone==i?INK:dim,base);
        }
    }
}

static void scene_picker(const Machine *m) {
    night_text(451,104,TEXT,m->scene_pick==2?"CHAIN":"INSERT SCENE",m->scene_pick==2?HOT:WHITE);
    night_text(714,103,MONO,"A",WHITE);
    box(732,94,7,9,WHITE);
    night_text(765,103,MONO,"B",AMBER);
    box(783,86,7,17,AMBER);
    for (unsigned i=0;i<SCENES;++i) {
        int x=451+96*(i%4),y=125+143*(i/4);
        const Scene *scene=&m->scenes.bank[i];
        int used=(m->scenes.used>>i)&1;
        int bg=used?DECK:NIGHT;
        box(x,y,90,132,bg);
        print(x+10,y+29,TEXT,scene_names[i+1],used?WHITE:PAST,bg);
        box(x+49,y+7,34,29,used?HOT:TRACK);
        const char *key=scene_label(m,i);
        print(x+66-width(MONO,key)/2,y+28,MONO,key,used?INK:PAST,used?HOT:TRACK);
        for (unsigned t=0;t<TRACKS;++t) {
            int h=!used?2:scene->muted&(1u<<t)?5:scene->slot[t]&1?54:30;
            box(x+10+9*t+2*(t/4),y+112-h,6,h,!used?TRACK:h==5?PAST:h==54?AMBER:WHITE);
        }
    }
}

static void scene_row(const Machine *m,const Entry *e) {
    const Scene *scene=&m->scenes.bank[e->scene-1];
    night_text(451,179,NAME,"S",WHITE);
    number(529,179,NAME,e->scene,1,WHITE,NIGHT);
    night_text(548,150,MONO,"KEY",ASH);
    night_text(548,178,TEXT,scene_label(m,e->scene-1),HOT);
    number(747,179,LARGE,e->bars,2,WHITE,NIGHT);
    night_text(763,178,MONO,"BARS",ASH);
    for (unsigned k=0;k<MAX_BARS;++k)
        box(451+k*23+5*(k/4),199,20,10,k<e->bars?HOT:TRACK);
    for (unsigned t=0;t<TRACKS;++t) {
        int x=451+96*(t%4),y=232+74*(t/4);
        int muted=scene->muted&(1u<<t);
        unsigned bg=muted?TRACK:BG;
        box(x,y,90,62,bg);
        char track[]={'T','1'+t,0};
        print(x+8,y+20,MONO,track,muted?ASH:DIM,bg);
        name_fit(x+37,x+87,y+20,SMALL,voices[m->bank[t][scene->slot[t]].live.tone],muted?ASH:DIM,bg);
        print(x+8,y+51,TEXT,slots[scene->slot[t]],muted?ASH:scene->slot[t]&1?BURNT:INK,bg);
        if (muted) print(x+47,y+50,MONO,"MUT",HOT,bg);
        if (m->track==t) box(x,y,90,4,HOT);
        if (!scene->fx.bypass && (scene->fx.enabled&(1u<<t)))
            box(x+7,y+56,9*scene->fx.send[t],3,muted?AMBER:BURNT);
    }
    const Effects *fx=&scene->fx;
    char summary[]="FX  3/16  FB4  DRV0  CMP0";
    summary[4]='0'+fx->steps;
    summary[12]='0'+fx->feedback;
    summary[18]='0'+fx->drive;
    summary[24]='0'+fx->comp;
    night_text(451,404,MONO,fx->bypass?"FX  BYPASS":summary,WHITE);
    night_text(757,404,MONO,"LINKED",HOT);
}

static void song_view(Machine *m) {
    const Song *s=&m->song;
    unsigned total=0,start=0;
    for (unsigned i=0;i<s->length;++i) {
        if (i<s->pos) start+=s->row[i].bars;
        total+=s->row[i].bars;
    }
    box(0,70,427,352,BG);
    box(427,70,427,352,NIGHT);
    label(24,102,MONO,"ROW",DIM);
    label(82,102,SMALL,"SOURCE",DIM);
    label(170,102,MONO,"BARS",DIM);
    int linked=s->length && s->row[s->pos].scene;
    label(239,102,MONO,linked?"SCENE TRACKS":"BARS: SIDE A/B",DIM);
    if (!s->length) {
        label(24,205,TEXT,m->column5?"LIST   INSERT SCENE":m->model==4?"BS   INSERT SCENE":"HOME   SCENE LIST",INK);
        label(24,247,TEXT,"C     ADD A/B ROW",INK);
        if (m->scene_pick) scene_picker(m);
        else {
            night_text(451,203,TEXT,m->scenes.used?"CHOOSE A SCENE":"NO STORED SCENES",WHITE);
            night_text(451,245,MONO,m->scenes.used?(m->column5?"LIST   SHIFT   CHAIN":m->model==4?"BS THEN SCENE KEY":"HOME   DEL   SCENE KEY"):"LIVE   ENTER THEN SCENE KEY",ASH);
        }
        return;
    }
    for (unsigned j=0;j<8;++j) {
        unsigned i=(s->pos&~7u)+j;
        int y=117+j*37,active=i==s->pos;
        unsigned bg=active?INK:BG,fg=active?WHITE:INK;
        if (active) {
            box(24,y,379,35,bg);
            box(24,y,5,35,RED);
        } else box(24,y,379,1,LINE);
        number(60,y+24,MONO,i+1,2,active?WHITE:i<s->length?DIM:GHOST,bg);
        if (i>=s->length) continue;
        Entry e=s->row[i];
        if (e.scene) print(94,y+26,TEXT,scene_names[e.scene],active?HOT:RED,bg);
        else if (e.silent&(1u<<m->track)) print(93,y+24,MONO,"OFF",active?HOT:RED,bg);
        else {
            print(94,y+24,MONO,"P",fg,bg);
            number(124,y+24,MONO,e.part[m->track].pair+1,1,fg,bg);
        }
        number(197,y+26,TEXT,e.bars,2,fg,bg);
        for (unsigned k=0;k<8;++k) {
            int x=238+k*20;
            if (e.scene) {
                const Scene *sc=&m->scenes.bank[e.scene-1];
                int h=(sc->muted>>k)&1?3:(sc->slot[k]&1)?21:12;
                box(x,y+28-h,14,h,fg);
            } else if (k>=e.bars) box(x,y+17,16,2,active?DIM:LINE);
            else {
                if (e.silent&(1u<<m->track)) {
                    box(x,y+17,12,2,active?ASH:DIM);
                    continue;
                }
                int side=(e.part[m->track].sides>>k)&1;
                print(x,y+24,MONO,side?"B":"A",side?(active?AMBER:BURNT):fg,bg);
                if (k+8<e.bars) box(x,y+30,16,2,active?HOT:RED);
            }
        }
    }
    if (m->scene_pick) { scene_picker(m); return; }
    Entry e=s->row[s->pos];
    night_text(451,102,MONO,"BAR",ASH);
    number(556,103,TEXT,start+1,3,WHITE,NIGHT);
    night_text(564,102,MONO,"/",ASH);
    number(635,103,TEXT,total,3,ASH,NIGHT);
    unsigned sec=((total-start)*240+m->bpm-1)/m->bpm;
    char remaining[]={'0'+sec/600,'0'+sec/60%10,':','0'+sec%60/10,'0'+sec%10,0};
    night_text(664,102,MONO,"LEFT",ASH);
    night_text(767,103,TEXT,remaining,WHITE);
    if (e.scene) { scene_row(m,&e); return; }
    for (unsigned k=0;k<8;++k) {
        int x=451+k*48;
        int focus=m->bits && m->bit==k;
        int b=(e.part[m->track].sides>>k)&1;
        unsigned fg=k>=e.bars?PAST:b?WHITE:INK;
        unsigned bg=k>=e.bars?TRACK:b?DIM:BG;
        box(x,127,43,57,focus?HOT:bg);
        number(x+32,169,LARGE,b,1,focus?INK:fg,focus?HOT:bg);
        if (k+8<e.bars) box(x,188,43,4,HOT);
        if (focus) box(x,118,43,5,HOT);
    }
    night_text(451,218,MONO,e.bars>8?"09-16 REPEAT 01-08":"ONE BIT PER BAR",ASH);
    if (e.silent&(1u<<m->track)) night_text(740,218,MONO,"ROW OFF",HOT);
    else night_text(763,218,MONO,m->bits?"EDIT":"BITS",m->bits?HOT:ASH);
    for (unsigned side=0;side<2;++side) {
        unsigned slot=e.part[m->track].pair*2+side;
        Pattern *p=&m->bank[m->track][slot];
        int y=239+86*side;
        int focus=(side_at(&e,m->track,m->bits?m->bit:0)&1)==side;
        box(451,y,42,34,focus?HOT:TRACK);
        print(458,y+25,TEXT,slots[slot],focus?INK:WHITE,focus?HOT:TRACK);
        night_text(451,y+59,MONO,side?"1":"0",ASH);
        for (unsigned j=0;j<16;++j) {
            int x=517+19*j+4*(j/4),h=5*p->note[j];
            box(x,y,16,60,TRACK);
            if (h) box(x,y+60-h,16,h,focus?BG:PAST);
            if (p->locks&(1u<<j)) box(x+4,y+65,8,4,HOT);
        }
    }
}

static int arrangement_changed(const Song *s,const Song *old) {
    if (s->length!=old->length) return 1;
    for (unsigned i=0;i<s->length;++i)
        if (s->row[i].bars!=old->row[i].bars) return 1;
    return 0;
}

// Playing screens share the same sight lines for output, tempo and cues.
// Only the view change clears the screen. A running clock never repaints a
// waveform or a help strip.
static unsigned header_revision;
static unsigned fx_header_state(const Effects *fx) {
    return fx->bypass?2:!!(fx->drive || fx->comp || fx->enabled);
}
static void live_header(const Machine *m,enum output out,unsigned vol,unsigned fault) {
    ++header_revision;
    box(24,12,806,52,NIGHT);
    if (m->playing) triangle_mark(26,25,12,HOT);
    else box(26,26,22,22,HOT);
    night_text(75,44,TEXT,m->fx_page?"FX":"LIVE",WHITE);
    night_text(HEADER_CONTEXT_X,32,SMALL,m->song.mode?
        (m->song.ended?"SONG END":m->song.loop?"SONG LOOP":"SONG ONCE"):"PATTERN",ASH);
    if (m->flow.armed) {
        night_text(HEADER_CONTEXT_X,55,MONO,m->flow.full?"TAKE FULL":"TAKE",HOT);
        if (!m->flow.full) number(279,55,MONO,m->flow.count,2,WHITE,NIGHT);
    } else if (m->scenes.armed) night_text(HEADER_CONTEXT_X,55,SMALL,"STORE TO KEY",HOT);
    else if (m->scenes.stored || m->scenes.empty || m->scenes.pending) {
        const Scenes *sc=&m->scenes;
        unsigned i=sc->stored?sc->stored:sc->empty?sc->empty:sc->pending;
        night_text(HEADER_CONTEXT_X,55,SMALL,sc->stored?"SET":sc->empty?"EMPTY":"NEXT",ASH);
        night_text(245,55,MONO,scene_names[i],HOT);
    } else if (m->notice==STOP_FIRST || m->notice==MUTE_FIRST || m->notice==WAIT_BAR)
        night_text(HEADER_CONTEXT_X,55,SMALL,hints[m->notice],HOT);
    else if (m->song.mode && m->tracks[m->track].reverse_next)
        night_text(HEADER_CONTEXT_X,55,SMALL,"FLIP NEXT",HOT);
    else if (m->playing && m->column5 && !m->fx_page)
        night_text(HEADER_CONTEXT_X,55,SMALL,m->song.mode?"HIST TAKE":"L PREP",ASH);
    if (monitor.active || fault) {
        unsigned w=monitor.warning;
        box(24,57,26,4,fault || w==3?ALARM:w==2?WARN:WHITE);
    }
    if (m->midi) box(599,57,82,4,m->midi==MIDI_LINK?WHITE:m->midi==MIDI_ERROR?HOT:TRACK);
    unsigned fx=fx_header_state(&m->fx);
    unsigned bg=m->fx_page?HOT:TRACK,fg=m->fx_page?NIGHT:fx==1?HOT:WHITE;
    const char *label=fx==2?"DRY":fx==1?"FX ON":"FX OFF";
    box(HEADER_FX_X,HEADER_FX_Y,HEADER_FX_W,HEADER_FX_H,bg);
    print(HEADER_FX_X+(HEADER_FX_W-width(MONO,label))/2,HEADER_BASE,MONO,label,fg,bg);
    header_cluster(m,out,vol,fault);
}

// Slots occupy 0..7, END/OFF use 8/9. Scene IDs start at 1.
enum { SCENE_CUE=16 };
// Budget per LCD submission. Never partially paint a widget. A skipped
// widget retains its old cache key and is reconciled with the newest state.
unsigned ui_budget,ui_pending;
static unsigned remaining;
static int reserve_widget(unsigned cost) {
    if (cost>remaining) { ui_pending=1; return 0; }
    remaining-=cost;
    return 1;
}

static void live_cues(unsigned active,unsigned next,int first) {
    static unsigned shown,upcoming;
    if (first) {
        box(194,174,40,5,HOT);
        for (int i=0;i<16;++i) box(219+i,161+i,4,31-2*i,HOT);
        night_text(269,108,SMALL,"NEXT",HOT);
    }
    if ((first || shown!=active) && reserve_widget(4)) {
        if (!first) box(20,83,174,151,NIGHT);
        night_text(26,108,SMALL,active>=SCENE_CUE?"SCENE":"PATTERN",ASH);
        if (active>=SCENE_CUE) night_text(20,221,STAGE,scene_names[active-SCENE_CUE],WHITE);
        else if (active==SLOTS) night_text(22,205,NAME,"OFF",PAST);
        else night_text(20,221,STAGE,slots[active],WHITE);
        shown=active;
    }
    if ((first || upcoming!=next) && reserve_widget(3)) {
        if (!first) box(266,116,135,118,NIGHT);
        if (next>=SCENE_CUE) night_text(266,205,GIANT,scene_names[next-SCENE_CUE],HOT);
        else if (next<SLOTS) night_text(266,205,GIANT,slots[next],HOT);
        else night_text(268,194,LARGE,next==SLOTS?"END":"OFF",HOT);
        upcoming=next;
    }
}

static void live_counter(int x,const char *title,unsigned n,unsigned total,int pad) {
    night_text(x,400,MONO,title,ASH);
    unsigned digits=total>=1000?4:pad;
    int edge=x+63+digits*14;
    number(edge,401,TEXT,n,digits,WHITE,NIGHT);
    night_text(edge+6,401,TEXT,"/",PAST);
    number(edge+21+digits*14,401,TEXT,total,digits,ASH,NIGHT);
}

static void pad(int x,int y,const Machine *m,unsigned t,int flip,int on,int enabled) {
    char k[]={pad_labels(m,flip)[t],0};
    int bg=on?HOT:enabled?TRACK:NIGHT;
    box(x,y,34,28,bg);
    print(x+(34-width(TEXT,k))/2,y+22,TEXT,k,on?NIGHT:enabled?WHITE:PAST,bg);
}

// Pads stay in the same columns as PATTERN. Each control shows its own
// physical decrement/increment pair so neither model needs a separate legend.
static void live_fx(const Machine *m,int first) {
    static unsigned last_row[TRACKS],last_knob[4],last_step,last_bypass;
    const Effects *fx=&m->fx;
    if (first) {
        night_text(27,100,MONO,"TR",ASH);
        night_text(66,100,MONO,"MUTE",ASH);
        night_text(119,100,MONO,"SEND",ASH);
        night_text(176,100,MONO,"DELAY MIX",AMBER);
        night_text(374,100,MONO,"LV",ASH);
        box(424,87,1,314,TRACK);
        box(24,254,380,1,TRACK);
        for (int i=0;i<2;i++) {
            int y=87+i*165,c=i?HOT:AMBER;
            box(448,y,4,14,c);
            night_text(463,y+13,MONO,i?"MASTER":"DELAY",c);
            box(548,y+7,175,1,TRACK);
            night_text(758,y+13,MONO,"-",ASH);
            night_text(810,y+13,MONO,"+",ASH);
        }
        if (m->column5) guide(24,"O/P","SEND LV");
        else night_text(24,458,MONO,m->model==5?"ENG/JPN AMOUNT":"PREV/NEXT AMOUNT",WHITE);
        guide(239,m->column5?"L":"SHIFT","SEND OFF");
        footer_back(NIGHT,m->playing?"LIVE":"EXIT");
    }
    if (first || last_bypass!=fx->bypass) {
        box(452,432,226,38,NIGHT);
        guide(452,"ENT",fx->bypass?"FX ON":"BYPASS");
        last_bypass=fx->bypass;
    }
    unsigned cuts=row_cuts(m);
    for (unsigned t=0;t<TRACKS;++t) {
        unsigned muted=(m->muted>>t)&1,cut=(cuts>>t)&1;
        unsigned on=(fx->enabled>>t)&1,focus=t==m->track;
        unsigned id=fx->send[t]|(on<<4)|(muted<<5)|(cut<<6)|(focus<<7)|(fx->bypass<<8);
        if (!first && last_row[t]==id) continue;
        last_row[t]=id;
        int y=111+35*t+9*(t/4);
        box(24,y,381,31,NIGHT);
        if (focus) box(24,y,34,29,WHITE);
        number(48,y+23,TEXT,t+1,1,focus?NIGHT:ASH,focus?WHITE:NIGHT);
        pad(72,y,m,t,0,muted,!cut);
        char k[]={pad_labels(m,1)[t],0};
        box(124,y,34,28,on?AMBER:TRACK);
        print(124+(34-width(TEXT,k))/2,y+22,TEXT,k,on?NIGHT:ASH,on?AMBER:TRACK);
        unsigned color=!on || fx->bypass?PAST:cut || muted?ASH:AMBER;
        for (unsigned j=0;j<8;++j) {
            int x=176+23*j;
            box(x,y+7,20,15,DECK);
            if (j<fx->send[t]) box(x,y+(on?7:18),20,on?15:4,color);
        }
        if (cut) night_text(366,y+21,MONO,"OFF",ASH);
        else number(400,y+23,TEXT,fx->send[t],2,on?WHITE:PAST,NIGHT);
    }
    const char *titles[]={"TIME","FEEDBACK","DRIVE","COMP"};
    const unsigned values[]={fx->steps,fx->feedback,fx->drive,fx->comp};
    const unsigned maximum[]={4,7,8,8};
    for (unsigned k=0;k<4;++k) {
        unsigned value=values[k],id=value|(fx->bypass<<4);
        if (!first && last_knob[k]==id) continue;
        last_knob[k]=id;
        int y=111+(k/2)*165+(k&1)*66;
        int accent=fx->bypass?PAST:k<2?AMBER:HOT;
        box(448,y,385,60,NIGHT);
        night_text(448,y+29,TEXT,titles[k],WHITE);
        number(k?734:694,y+31,LARGE,value,k?2:1,accent,NIGHT);
        if (!k) night_text(700,y+29,MONO,"/16",ASH);
        for (unsigned d=0;d<2;++d) {
            const char *key=scene_label(m,k*2+d);
            int limit=d?value==maximum[k]:value==(!k);
            int x=745+47*d,bg=limit?DECK:TRACK;
            box(x,y+3,40,50,bg);
            print(x+(40-width(TEXT,key))/2,y+36,TEXT,key,limit?PAST:WHITE,bg);
        }
        unsigned lo=!k;
        int end=288*(value-lo)/(maximum[k]-lo);
        box(448,y+44,288,5,TRACK);
        if (end) box(448,y+44,end,5,accent);
        box(448+282*(value-lo)/(maximum[k]-lo),y+39,6,15,accent);
    }
    if (first || last_step!=m->step) {
        for (unsigned i=0;i<16;++i)
            if (first || i==m->step || i==last_step)
                box(column_x(i),411,44,7,i==m->step?HOT:i%4?TRACK:PAST);
        last_step=m->step;
    }
}

static void live_song(const Machine *m,int first) {
    static Song old_order;
    static unsigned last_pass,last_step,last_seconds;
    const Song *s=&m->song;
    unsigned pos=s->pos;
    unsigned next=song_next(m,m->track);
    unsigned active=m->tracks[m->track].slot;
    unsigned upcoming=next_row(s);
    const Scene *cue=queued_scene(m);
    unsigned now_id=m->scenes.current?m->scenes.current:s->row[pos].scene;
    unsigned next_id=cue?m->scenes.pending:upcoming<SONG_ROWS?s->row[upcoming].scene:0;
    const Scene *next_scene=next_id?&m->scenes.bank[next_id-1]:0;
    if (now_id) active=SCENE_CUE+now_id;
    else if (row_cuts(m)&(1u<<m->track)) active=SLOTS;
    if (next_id) next=SCENE_CUE+next_id;
    else if (upcoming<SONG_ROWS && (s->row[upcoming].silent&(1u<<m->track))) next=SLOTS+1;
    remaining=first || !ui_budget?~0u:ui_budget;
    int changed=first || arrangement_changed(s,&old_order);
    int row=changed || pos!=old_order.pos;
    unsigned total=0,bar=s->pass;
    for (unsigned i=0;i<s->length;++i) {
        total+=s->row[i].bars;
        if (i<pos) bar+=s->row[i].bars;
    }
    unsigned steps=s->ended?0:16*(total-bar)-m->step;
    unsigned sec=(steps*15+m->bpm-1)/m->bpm;
    if (first) night_text(501,108,SMALL,"TIME LEFT",ASH);
    if (first || sec!=last_seconds) {
        unsigned color=sec<=8?HOT:WHITE;
        // Redraw only the digits that changed, including the colour threshold.
        unsigned old=last_seconds;
        char value[]={'0'+sec/600,'0'+sec/60%10,':','0'+sec%60/10,'0'+sec%10,0};
        char prior[]={'0'+old/600,'0'+old/60%10,':','0'+old%60/10,'0'+old%10,0};
        int x=499;
        for (unsigned j=0;j<5;++j) {
            const Glyph *g=glyph(STAGE,value[j]);
            if (first || value[j]!=prior[j] || (old<=8)!=(sec<=8)) {
                box(x,121,g->w,110,NIGHT);
                char digit[]={value[j],0};
                night_text(x,221,STAGE,digit,color);
            }
            x+=g->w;
        }
    }
    unsigned step=s->ended?16:m->step;
    for (unsigned i=0;i<16;++i) {
        unsigned c=i==step?HOT:i<step?BG:TRACK;
        unsigned prev=i==last_step?HOT:i<last_step?BG:TRACK;
        if (first || c!=prev) box(column_x(i),243,44,12,c);
    }
    static unsigned previous_pixel;
    unsigned end=song_pixel(m->tick);
    if (step<16) {
        unsigned start=first || step!=last_step?0:previous_pixel;
        if (end>start) box(column_x(step)+start,243,end-start,12,BG);
        if (end<start) box(column_x(step)+end,243,start-end,12,HOT);
    }
    previous_pixel=end;
    static unsigned strip[TRACKS];
    if (first && s->ended) {
        guide_at(24,337,m->column5?"SPACE":"V","RESTART",NIGHT);
        guide_at(451,337,m->column5?"AUDIO":"SYMBOL","OUTPUT OFF",NIGHT);
    }
    if (first && !s->ended) {
        night_text(24,293,MONO,"TRACK",ASH);
        night_text(24,329,MONO,"MUTE",ASH);
        night_text(24,361,MONO,"A/B",ASH);
        box(24,333,49,2,HOT);
        box(24,365,49,2,AMBER);
    }
    for (unsigned t=0;!s->ended && t<TRACKS;++t) {
        int muted=(m->muted>>t)&1;
        int off=(row_cuts(m)>>t)&1;
        int enabled=upcoming<SONG_ROWS && !(s->row[upcoming].silent&(1u<<t));
        Track tr=m->tracks[t];
        int focus=t==m->track;
        int next_muted=next_scene && (next_scene->muted&(1u<<t));
        unsigned tone=m->bank[t][tr.slot].live.tone;
        unsigned id=(tone<<17)|tr.slot|(off<<4)|(focus<<5)|(tr.reverse_next<<6)|((!tr.level)<<7)|
                    (muted<<8)|(enabled<<9)|(song_next(m,t)<<10)|((!!cue)<<14)|(next_muted<<15)|((upcoming<SONG_ROWS)<<16);
        if (first || strip[t]!=id) {
            unsigned diff=first?~0u:id^strip[t];
            int top=!!(diff&0xbf),mute=!!(diff&0x3e0190),flip=!!(diff&0x1fe40);
            if (!reserve_widget(top+mute+flip)) continue;
            int x=92+91*t+12*(t/4);
            unsigned bg=focus?WHITE:TRACK,fg=focus?NIGHT:WHITE;
            if (top) {
                box(x,268,86,33,bg);
                number(x+19,291,MONO,t+1,1,focus?DIM:ASH,bg);
                if (off || !tr.level) print(x+34,291,MONO,"OFF",focus?RED:HOT,bg);
                else print(x+35,293,TEXT,slots[tr.slot],!focus && (tr.slot&1)?AMBER:fg,bg);
            }
            if (mute) {
                if (!first) box(x+34,307,52,28,NIGHT);
                pad(x,307,m,t,0,muted,1);
                name_fit(x+39,x+86,328,MONO,off||!tr.level?"OFF":voices[tone],muted?PAST:WHITE,NIGHT);
            }
            if (flip) {
                if (!first) box(x+34,339,52,28,NIGHT);
                pad(x,339,m,t,1,!cue && tr.reverse_next,enabled);
                night_text(x+42,360,MONO,next_muted?"MUT":cue||enabled?slots[song_next(m,t)]:upcoming<SONG_ROWS?"OFF":"-",
                           cue||tr.reverse_next?HOT:enabled?ASH:PAST);
            }
        }
        strip[t]=id;
    }
    live_cues(active,next,first);
    if (row || last_pass!=s->pass) {
        if (!first) box(24,373,row?806:636,35,NIGHT);
        live_counter(24,"PASS",s->pass+1,s->row[pos].bars,2);
        live_counter(326,"BAR",bar+1,total,3);
        if (row) live_counter(679,"ORDER",pos+1,s->length,2);
    }
    if (row) {
        old_order=*s;
        if (changed && !first) box(24,411,806,8,NIGHT);
        // Full arrangement with at least one visible mark for every row.
        unsigned before=0,span=806-3*s->length;
        for (unsigned i=0;i<s->length;++i) {
            int x=24+3*i+before*span/total;
            before+=s->row[i].bars;
            int end=24+3*(i+1)+before*span/total;
            box(x,411,end-x-2,8,i<pos?PAST:i==pos?HOT:TRACK);
        }
    }
    last_seconds=sec;
    last_pass=s->pass;
    last_step=step;
}

static void live_pattern(Machine *m,int first) {
    // The top strip shows the bar. Under each row a narrow moving marker
    // follows that track, including across a non-dividing loop boundary.
    static unsigned markers[TRACKS][16];
    static unsigned last_step,rows[TRACKS],cells[TRACKS][16];
    if (first) {
        night_text(24,100,MONO,"TRK",ASH);
        night_text(67,100,MONO,"MUTE",ASH);
        night_text(125,100,MONO,"A/B",ASH);
        night_text(173,100,MONO,"NOW",ASH);
        night_text(222,100,MONO,"NEXT",ASH);
        night_text(279,100,MONO,"LV",ASH);
        night_text(313,100,MONO,"TONE",ASH);
        box(24,262,806,1,TRACK);
    }
    for (unsigned t=0;t<TRACKS;++t) {
        Track tr=m->tracks[t];
        const Scene *cue=queued_scene(m);
        if (cue) tr.next=cue->slot[t];
        int next_muted=cue && (cue->muted&(1u<<t));
        int focus=t==m->track,cut=(m->muted>>t)&1;
        int y=112+36*t+14*(t/4);
        Pattern *p=&m->bank[t][tr.slot];
        unsigned id=(p->live.tone<<15)|tr.slot|(tr.next<<3)|(tr.level<<6)|(focus<<11)|(cut<<12)|((!!cue)<<13)|(next_muted<<14);
        unsigned ink=cut||!tr.level?PAST:focus?WHITE:ASH;
        if (first || rows[t]!=id) {
            box(24,y,345,32,NIGHT);
            name_fit(313,370,y+22,MONO,voices[p->live.tone],ink,NIGHT);
            unsigned base=focus?HOT:TRACK;
            box(24,y,34,31,base);
            number(47,y+24,TEXT,t+1,1,focus?NIGHT:WHITE,base);
            pad(72,y+1,m,t,0,cut,1);
            pad(124,y+1,m,t,1,!cue && tr.next!=tr.slot,1);
            night_text(174,y+24,TEXT,slots[tr.slot],!cut && tr.level && (tr.slot&1)?AMBER:ink);
            if (next_muted) night_text(226,y+22,MONO,"MUT",HOT);
            else if (cue || tr.next!=tr.slot) night_text(227,y+24,TEXT,slots[tr.next],HOT);
            else box(231,y+15,19,2,TRACK);
            if (cut) night_text(270,y+22,MONO,"MUT",HOT);
            else number(300,y+22,MONO,tr.level,2,ink,NIGHT);
        }
        for (unsigned i=0;i<16;++i) {
            int x=376+27*i+6*(i/4);
            int cursor=focus && i==m->cursor;
            unsigned lock=(p->locks>>i)&1;
            int outside=i>=steps_in(p->motion.rhythm.length);
            unsigned cell=p->note[i]|(lock<<4)|(focus<<5)|(cursor<<6)|((cut||!tr.level)<<7)|(outside<<8);
            if (first || cells[t][i]!=cell) {
                unsigned bg=cursor?HOT:outside?NIGHT:focus?TRACK:DECK;
                box(x,y,23,30,bg);
                if (outside && !cursor) box(x+8,y+14,7,2,TRACK);
                unsigned h=outside?0:2*p->note[i];
                if (h) box(x+3,y+27-h,17,h,cursor?NIGHT:ink);
                if (lock && !outside) box(x+8,y+2,7,5,cursor?WHITE:HOT);
            }
            cells[t][i]=cell;
            const Playhead *ph=&m->head[t];
            unsigned marker=ph->length && ph->index==i?(cut || !tr.level || !ph->allowed?PAST:HOT):NIGHT;
            if (first || markers[t][i]!=marker) box(x,y+30,23,3,marker);
            markers[t][i]=marker;
            if (!t && (first || (m->step!=last_step && (i==m->step || i==last_step))))
                box(x,89,23,12,i==m->step?HOT:i%4?TRACK:PAST);
        }
        rows[t]=id;
    }
    last_step=m->step;
}

// Each tile is a key and an eight-track preview. Muted tracks are dots,
// A and B have different heights. Compare with the actual mix after edits.
static void live_scenes(const Machine *m,int first) {
    static unsigned prior[SCENES];
    static unsigned last_arm;
    const Scenes *b=&m->scenes;
    if (first || last_arm!=b->armed+2u*m->flow.armed) {
        box(24,426,66,48,NIGHT);
        night_text(24,445,MONO,b->armed?"STORE":"SCENE",b->armed?HOT:WHITE);
        night_text(24,466,MONO,m->flow.armed?"TAKE":b->armed?"KEY":"ENTER",m->flow.armed?HOT:ASH);
        last_arm=b->armed+2u*m->flow.armed;
    }
    for (unsigned i=0;i<SCENES;++i) {
        const Scene *s=&b->bank[i];
        int used=(b->used>>i)&1,match=used && s->muted==(m->muted|row_cuts(m));
        if (match) {
            const uint8_t *a=(const uint8_t *)&m->fx,*b=(const uint8_t *)&s->fx;
            for (unsigned j=0;j<sizeof(Effects);++j) if (a[j]!=b[j]) { match=0; break; }
        }
        unsigned sides=0;
        for (unsigned t=0;t<TRACKS;++t) {
            if (s->slot[t]!=m->tracks[t].slot) match=0;
            sides|=(s->slot[t]&1)<<t;
        }
        int queued=b->pending==i+1;
        unsigned id=sides|(s->muted<<8)|(used<<16)|(match<<17)|(queued<<18)|(b->armed<<19);
        if (!first && prior[i]==id) continue;
        prior[i]=id;
        int x=92+91*i+12*(i/4);
        int bg=queued?HOT:match?WHITE:used?TRACK:NIGHT;
        int fg=queued||match?NIGHT:used||b->armed?WHITE:PAST;
        box(x,430,86,39,bg);
        const char *key=scene_label(m,i);
        print(x+7,key[1]?456:457,key[1]?MONO:TEXT,key,fg,bg);
        for (unsigned t=0;t<TRACKS;++t) {
            unsigned h=!used?2:(s->muted>>t)&1?3:(sides>>t)&1?20:12;
            box(x+40+5*t+2*(t/4),459-h,3,h,!used?TRACK:queued||match?fg:h==3?PAST:h==20?AMBER:WHITE);
        }
    }
}

// Three lanes share one timeline. During playback only the moving marker
// needs redrawing unless a user edit or a pattern launch changed the view.
static int lane_x(unsigned i) { return 173+40*i+6*(i/4); }

static void signed_value(unsigned x,unsigned y,int value,unsigned ink,unsigned bg) {
    print(x-47,y,TEXT,value<0?"-":"+",ink,bg);
    number(x,y,TEXT,value<0?-value:value,2,ink,bg);
}

static void groove_cell(unsigned x,unsigned y,unsigned row,int value,unsigned ink,unsigned dim) {
    if (!row) {
        box(x+3,y+27,30,2,dim);
        if (value) box(x+6,value>0?y+29:y+27+2*value,24,2*(value>0?value:-value),ink);
        else box(x+13,y+25,10,6,ink);
    } else if (!value) box(x+15,y+26,6,4,dim);
    else if (row==TIE) {
        box(x+2,y+25,32,6,ink);
        box(x+24,y+19,10,18,ink);
    } else {
        for (unsigned j=0;j<13;++j) box(x+3+2*j,y+38-2*j,5,5,ink);
        box(x+20,y+13,14,5,ink);
        box(x+29,y+13,5,14,ink);
    }
}

static int trig_value(const Rhythm *r,unsigned row,unsigned i) {
    Trigger s=r->step[i];
    return row==CHANCE?100-s.skip:row==CONDITION?s.condition:1+s.extra;
}

static const char *condition_name(unsigned code,int small,char buf[4]) {
    static const char *const full[]={"ALL","FIRST","LATER","PREV","ELSE"};
    static const char *const brief[]={"-","FST","LTR","PRV","ELS"};
    if (code<PERIODIC) return small?brief[code]:full[code];
    unsigned phase,period=period_of(code,&phase);
    buf[0]='1'+phase;
    buf[1]='/';
    buf[2]='0'+period;
    buf[3]=0;
    return buf;
}

static void trig_cell(int x,int y,unsigned lane,unsigned value,unsigned ink,unsigned bg,int selected) {
    if (lane==CHANCE) {
        unsigned h=value/2;
        if (h) box(x+5,y+53-h,26,h,ink);
        else box(x+13,y+49,10,4,ink);
    } else if (lane==CONDITION) {
        char buf[4];
        const char *name=condition_name(value,1,buf);
        print(x+18-width(MONO,name)/2,y+34,MONO,name,value || selected?ink:PAST,bg);
    } else {
        // Count the teeth in a cell to read the number of subdivisions.
        for (unsigned j=0;j<value;++j) {
            unsigned left=j*32/value,right=(j+1)*32/value;
            unsigned h=value==1?10:36;
            box(x+3+left,y+46-h,right-left-2,h,ink);
        }
    }
}

static void motion_view(Machine *m,int first,enum output out,unsigned vol,unsigned fault) {
    static unsigned head,meta,controls,marks[16],cells[3][16],legends[3];
    static const char *const route[]={"INT","EXT","BOTH"};
    static const char *const title[]={"MOTION","MOD","GROOVE","TRIG"};
    static const char *const names[][3]={{"VEL","CC A","CC B"},
        {"CUTOFF","RES","LFO DEPTH"},{"NUDGE","TIE","SLIDE"},{"CHANCE","COND","RATCHET"}};
    static const char *const fields[][4]={{"CC A","CC B","PROG","XPOSE"},
        {"FILTER","WAVE","RATE","HEAT"},{"SWING","GLIDE","TOTAL","MS"},
        {"LENGTH","PULSE","SEED","PASS"}};
    unsigned tab=m->motion_tab;
    int mod=tab==MOTION_MOD,groove=tab==MOTION_GROOVE,trig=tab==MOTION_TRIG;
    Pattern *p=current(m);
    Motion *v=&p->motion;
    Rhythm *r=&v->rhythm;
    const Playhead *ph=&m->head[m->track];
    unsigned length=steps_in(r->length),pulses=steps_in(r->pulses);
    Track tr=m->tracks[m->track];
    unsigned ch=m->routing.channel[m->track],mode=m->routing.route[m->track];
    unsigned state=m->track|(tr.slot<<3)|(tr.next<<6)|(ch<<9)|(mode<<13)|(m->playing<<15)|
        ((out+1)<<16)|(vol<<18)|(fault<<23)|(m->ports<<27)|(m->changed<<29)|((unsigned)m->midi<<30);
    static unsigned last_timing;
    unsigned timing=m->bpm|(header_track_state(m,m->track)<<8);
    if (first) {
        box(0,0,WIDTH,195,BG);
        box(0,195,WIDTH,153,NIGHT);
        box(0,348,WIDTH,74,BG);
        box(0,65,WIDTH,2,INK);
        box(24,117,807,1,LINE);
        box(24,271,807,1,TRACK);
        label(24,99,MONO,"STEP",DIM);
    }
    if (first || head!=state || timing!=last_timing) {
        head=state;
        last_timing=timing;
        box(0,0,WIDTH,65,NIGHT);
        nav(NAV_MOD,title[tab]);
        int context=75+width(TEXT,title[tab])+12;
        if (context<HEADER_CONTEXT_X) context=HEADER_CONTEXT_X;
        night_text(context,HEADER_BASE,MONO,slots[tr.slot],HOT);
        if (tr.next!=tr.slot) {
            night_text(231,HEADER_BASE,SMALL,"NEXT",ASH);
            night_text(284,HEADER_BASE,MONO,slots[tr.next],HOT);
        } else night_text(231,HEADER_BASE,SMALL,m->playing?"PLAY":"STOP",m->playing?HOT:ASH);
        night_text(402-width(SMALL,route[mode]),HEADER_BASE,SMALL,route[mode],WHITE);
        header_rule();
        header_cluster(m,out,vol,fault);
    }
    for (unsigned i=0;i<16;++i) {
        unsigned x=lane_x(i),sel=i==m->cursor,play=m->playing && i==local_step(m,m->track);
        int outside=i>=length,skipped=play && ph->length && !ph->allowed;
        unsigned mark=sel|(play<<1)|((!!p->note[i])<<2)|(outside<<3)|(skipped<<4);
        if (first || marks[i]!=mark) {
            marks[i]=mark;
            box(x,71,36,45,BG);
            if (play) box(x,72,36,5,skipped?GHOST:RED);
            if (sel) box(x,81,36,24,INK);
            number(x+29,100,MONO,i+1,2,sel?WHITE:outside?GHOST:i%4?DIM:INK,sel?INK:BG);
            if (p->note[i]) box(x+11,109,14,4,outside?LINE:RED);
        }
        for (unsigned row=0;row<3;++row) {
            int value=trig?trig_value(r,row,i):groove?(row?(int)(step_link(v,i)==row):nudge(v->time[i])):
                mod?mod_value(v,row,i):v->lane[row][i];
            unsigned active=row==m->lane;
            unsigned dim=mod?!v->mod[row][i]:!trig && !groove && row && !v->cc[row-1];
            unsigned cell=(value+16)|(sel<<8)|(active<<9)|(dim<<10)|(outside<<11);
            if (!first && cells[row][i]==cell) continue;
            cells[row][i]=cell;
            unsigned y=129+76*row;
            unsigned bg=row?NIGHT:BG,ink=row?WHITE:INK;
            unsigned base=sel?(active?HOT:row?TRACK:LINE):bg;
            box(x,y,36,56,base);
            if (outside && !sel) {
                box(x+13,y+27,10,2,row?TRACK:LINE);
                continue;
            }
            unsigned fill=sel && active?INK:dim?PAST:active?HOT:ink;
            if (trig) trig_cell(x,y,row,value,fill,base,sel && active);
            else if (groove) groove_cell(x,y,row,value,fill,sel && active?INK:row?PAST:GHOST);
            else if (value || mod) {
                unsigned h=3+(value*50>>7);
                if (mod && dim) box(x+4,y+54-h,28,3,fill);
                else box(x+4,y+54-h,28,h,fill);
            } else box(x+4,y+51,28,3,sel && active?INK:row?PAST:GHOST);
        }
    }
    for (unsigned row=0;row<3;++row) {
        unsigned pos=m->cursor,selected=m->lane==row;
        int value=trig?trig_value(r,row,pos):groove?(row?(int)(step_link(v,pos)==row):nudge(v->time[pos])):
            mod?mod_value(v,row,pos):v->lane[row][pos];
        unsigned tag=(value+16)|(selected<<8);
        if (first || legends[row]!=tag) {
            legends[row]=tag;
            unsigned y=129+row*76,bg=row?NIGHT:BG;
            unsigned ink=selected?row?HOT:RED:row?WHITE:INK;
            box(24,y,137,56,bg);
            print(24,y+19,MONO,names[tab][row],ink,bg);
            if (selected) box(24,y+36,10,10,ink);
            if (trig && row==CONDITION) {
                char buf[4];
                const char *name=condition_name(value,0,buf);
                print(140-width(TEXT,name),y+50,TEXT,name,ink,bg);
            } else if (trig) number(140,y+53,LARGE,value,row?1:3,ink,bg);
            else if (groove && row) print(88,y+50,TEXT,value?"ON":"OFF",ink,bg);
            else if (groove) signed_value(140,y+50,value,ink,bg);
            else if (mod || value) number(140,y+53,LARGE,value-(!mod && row),3,ink,bg);
            else print(89,y+50,TEXT,"---",ink,bg);
        }
    }
    unsigned params=v->cc[0]|(v->cc[1]<<7)|(v->program<<14)|((v->transpose+24)<<22);
    int shift=offset_at(v,m->cursor);
    if (mod) params=v->filter|(v->wave<<2)|(v->rate<<4)|(v->heat<<7);
    if (groove) params=v->swing|(v->glide<<5)|((shift+16)<<8)|(m->bpm<<14)|(pulses<<22);
    unsigned pass=m->playing?1+ph->cycle%999:0;
    if (trig) params=r->length|(r->pulses<<4)|(r->seed<<8)|(pass<<15);
    if (first || meta!=params || controls%16!=m->lane) {
        meta=params;
        for (unsigned i=0;i<4;++i) {
            int x=24+205*i,active=m->lane==NUMBER_A+i;
            unsigned bg=active?INK:BG,fg=active?WHITE:INK;
            box(x,360,190,48,bg);
            print(x+10,391,MONO,fields[tab][i],active?HOT:DIM,bg);
            if (trig) {
                unsigned value[]={length,pulses,r->seed,pass};
                if (i==3 && !pass) print(x+134,392,TEXT,"---",fg,bg);
                else number(x+177,392,TEXT,value[i],i==3?3:2,fg,bg);
            } else if (mod) {
                static const char *const mode_name[]={"OFF","LP","BP","HP"};
                static const char *const wave_name[]={"TRI","SAW","PUL","S/H"};
                if (i<2) print(x+126,392,TEXT,i?wave_name[v->wave]:mode_name[v->filter],fg,bg);
                else if (i==2) {
                    number(x+155,392,TEXT,1u<<v->rate,2,fg,bg);
                    print(x+158,391,MONO,"X",fg,bg);
                } else number(x+177,392,TEXT,v->heat,2,fg,bg);
            } else if (groove) {
                if (!i) number(x+177,392,TEXT,v->swing,2,fg,bg);
                if (i==1) {
                    number(x+143,392,TEXT,v->glide+1,1,fg,bg);
                    print(x+144,392,TEXT,"/8",fg,bg);
                }
                if (i==2) signed_value(x+177,392,shift,fg,bg);
                if (i==3) {
                    int unit=m->bpm*441*pulses;
                    int ms=(shift*MICRO*160+(shift<0?-unit:unit)/2)/unit;
                    print(x+96,392,TEXT,shift<0?"-":"+",fg,bg);
                    number(x+177,392,TEXT,ms<0?-ms:ms,3,fg,bg);
                }
            } else if (i==3) {
                int pitch=v->transpose;
                print(x+133,392,TEXT,pitch<0?"-":"+",fg,bg);
                number(x+177,392,TEXT,pitch<0?-pitch:pitch,2,fg,bg);
            } else {
                unsigned n=i==2?v->program:v->cc[i];
                if (n) number(x+177,392,TEXT,n-1,3,fg,bg);
                else print(x+132,391,MONO,"OFF",fg,bg);
            }
        }
    }
    unsigned bits=m->lane|(m->learn<<4)|(m->notice<<6);
    if (first || bits!=controls) {
        controls=bits;
        box(0,422,854,58,NIGHT);
        if (m->column5 && !m->learn) {
            guide_row(458,NIGHT,(GuidePair[]){{"L/R","LANE"},{"Z/X","STEP"},{"E/R","SET"},
                {"A",trig?"MOTION":groove?"TRIG":mod?"GROOVE":"MOD"}},4);
        } else night_text(24,458,MONO,m->learn?"LEARN    MOVE ONE KNOB    BACK CANCEL":
            trig && m->lane<3?"Z/X STEP  E/R SET  I FILL  J/L RATCHET":
            trig?"E/R SET   G/H JUMP   UP FIT   D RESET":
            groove?"Z/X STEP   E/R SET   J TIE   L SLIDE":
            mod && m->lane<3?"Z/X STEP   E/R SET   I FILL   UP RAMP":
            mod?"E/R SET    G/H 8    D RESET    BACK EXIT":
            m->lane==VELOCITY?"Z/X STEP    E/R SET    G/H 8    UP RAMP":
            m->lane<=AUTO_B?"Z/X STEP    E/R SET    I LEARN    UP RAMP":
            m->lane<=NUMBER_B?"E/R SET    G/H 8    I LEARN    D OFF":
            "E/R SET    G/H 8    D RESET    BACK EXIT",WHITE);
        const char *msg=m->notice?hints[m->notice]:trig?"A  MOTION":groove?"A  TRIG":mod?"A  GROOVE":"A  MOD";
        if (m->column5 && !m->learn && !m->notice) guide(650,"BACK",m->flow.detail?"DRAW":"GRID");
        else night_text(830-width(MONO,msg),458,MONO,msg,m->notice?HOT:ASH);
    }
}

static void route_view(const Machine *m,enum output out,unsigned vol,unsigned fault) {
    const Routing *r=&m->routing;
    static const char *const names[]={"INT","EXT","BOTH"};
    static const char *const links[]={"OFF","OUT","IN","IN + OUT"};
    box(0,0,WIDTH,HEIGHT,BG);
    box(0,0,WIDTH,68,NIGHT); nav(NAV_MIDI,"MIDI");
    night_text(HEADER_CONTEXT_X,HEADER_BASE,SMALL,"USB HOST",ASH);
    const char *status=m->midi==MIDI_ERROR?"ERROR":links[m->ports];
    night_text(295,HEADER_BASE,MONO,status,m->ports?HOT:WHITE);
    header_rule();
    header_cluster(m,out,vol,fault);
    box(0,68,WIDTH,2,INK);
    box(489,70,365,350,NIGHT);
    if (m->model==4)
        night_text(515,111,MONO,m->midi?"PAGE UP   DISCONNECT":"PAGE UP   CONNECT",ASH);
    label(36,100,MONO,"KEY",DIM);
    label(119,100,MONO,"TRK",DIM);
    label(211,100,MONO,"INT",DIM);
    label(299,100,MONO,"EXT",DIM);
    label(400,100,MONO,"CH",DIM);
    for (unsigned t=0;t<TRACKS;++t) {
        unsigned y=113+t*37,sel=t==m->track,fg=sel?WHITE:INK,bg=sel?INK:BG;
        unsigned mode=r->route[t];
        box(24,y,441,35,bg);
        if (sel) box(24,y,5,35,RED);
        char key[]={pad_labels(m,0)[t],' ',pad_labels(m,1)[t],0};
        char id[]={'T','1'+t,0};
        print(36,y+24,MONO,key,fg,bg);
        print(123,y+24,MONO,id,fg,bg);
        box(211,y+16,33,3,sel?ASH:LINE);
        box(299,y+16,33,3,sel?ASH:LINE);
        if (mode!=EXTERNAL) box(211,y+10,33,15,fg);
        if (mode!=LOCAL) box(299,y+10,33,15,sel?HOT:RED);
        number(424,y+24,MONO,r->channel[t]+1,2,mode!=LOCAL?fg:sel?ASH:DIM,bg);
    }
    char track[]={'T','1'+m->track,0};
    night_text(515,114,TEXT,track,HOT);
    night_text(590,114,TEXT,names[r->route[m->track]],WHITE);
    night_text(515,176,MONO,"CHANNEL",ASH);
    number(822,180,LARGE,r->channel[m->track]+1,2,WHITE,NIGHT);
    night_text(515,200,MONO,"L/R SET   G/H COARSE",ASH);
    box(515,208,307,1,TRACK);
    night_text(515,254,MONO,"CLOCK OUT",ASH);
    night_text(767,254,TEXT,r->clock?"ON":"OFF",r->clock?HOT:WHITE);
    night_text(515,286,MONO,"SHIFT",ASH);
    box(515,311,307,1,TRACK);
    guide_at(515,360,"C","PANIC",NIGHT);
    guide_at(515,396,"ENT","EXIT",NIGHT);
    box(0,420,WIDTH,60,NIGHT);
    if (m->model==5)
        guide_row(458,NIGHT,(GuidePair[]){{"TOP","SELECT"},{"LOWER","ROUTE"},{"L/R","CHANNEL"},{"HOME","MENU"}},4);
    else
        guide_row(458,NIGHT,(GuidePair[]){{"TOP","SELECT"},{"LOWER","ROUTE"},{"L/R","CHANNEL"}},3);
}

static void perf_time(int x,int y,unsigned sec,unsigned ink) {
    unsigned h=(sec/3600)%100;
    char time[]={'0'+h/10,'0'+h%10,':','0'+sec/600%6,'0'+sec/60%10,':','0'+sec/10%6,'0'+sec%10,0};
    night_text(x,y,MONO,time,ink);
}

static unsigned limit_us(unsigned v) { return v<99999?v:99999; }

static void perf_view(const Machine *m,enum output out,unsigned vol,unsigned fault,int first) {
    static const char *const modes[]={"LIVE","BENCH","SOAK","CLOCK"};
    static const char *const states[]={"READY","RUN","DONE","STOP","ERROR"};
    static const char *const notices[]={"","WRITING","SD SAVED","SD ERROR","MIDI OFF FIRST","USB ERROR"};
    // Drawing yields to DMA. Copy the counters used on this screen first.
    Metrics s=report.all;
    Monitor p=monitor;
    uint64_t elapsed=report.elapsed;
    unsigned sec=elapsed/1000000, stage=report.stage, mode=report.mode;
    unsigned up=report.uptime/1000000;
    unsigned status=report.state, keys=report.key, scan_us=report.scan;
    unsigned overflow=report.overflow, error=report.fault;
    unsigned peak=limit_us(s.peak);
    unsigned top=0, gain=1;
    if (first) {
        box(0,0,WIDTH,HEIGHT,NIGHT);
        header_rule();
        box(24,236,806,2,TRACK);
        box(24,410,806,2,TRACK);
        nav(NAV_PERF,"PERF");
        night_text(24,98,MONO,"AVG US",ASH);
        night_text(223,98,MONO,"P99 US",ASH);
        night_text(422,98,MONO,"MAX US",ASH);
        night_text(627,98,MONO,"LIMIT US",ASH);
        number(826,151,LARGE,DEADLINE,1,ASH,NIGHT);
        night_text(24,272,MONO,"RENDER / 100 US",ASH);
        night_text(24,392,MONO,"0",ASH);
        night_text(455,392,MONO,"2902",ASH);
        static const char *const fields[]={"VOICES","FPS","KEY US","SCAN US","GAP US","MIDI OV","FAULT"};
        for (unsigned i=0;i<7;++i) night_text(542,268+21*i,MONO,fields[i],ASH);
    }
    box(HEADER_CONTEXT_X,9,830-HEADER_CONTEXT_X,55,NIGHT);
    unsigned ink=error || overflow || s.hot?ALARM:s.warn?WARN:WHITE;
    night_text(HEADER_CONTEXT_X,32,MONO,modes[p.active?mode:p.choice],WHITE);
    night_text(285,32,SMALL,states[status],p.active?HOT:ink);
    if (p.message) night_text(HEADER_CONTEXT_X,55,SMALL,notices[p.message],HOT);
    else if (p.active && (mode==PERF_BENCH || mode==PERF_SOAK))
        night_text(HEADER_CONTEXT_X,55,SMALL,perf_name(mode,stage),ASH);
    else if (p.active && mode==PERF_CLOCK)
        night_text(HEADER_CONTEXT_X,55,SMALL,"120 BPM REF",ASH);
    header_cluster(m,out,vol,fault);
    const char *link=p.usb==2?"USB LINK":p.usb?"USB WAIT":"USB OFF";
    night_text(830-width(SMALL,link),60,SMALL,link,p.usb?HOT:ASH);
    box(236,247,267,31,NIGHT);
    if (mode==PERF_CLOCK && !error && sec>=10 && s.count) {
        int64_t expected=(uint64_t)(s.count-1)*128000000/44100;
        int ppm=(expected-(int64_t)elapsed)*1000000/(int64_t)elapsed;
        night_text(249,272,MONO,"DMA PPM",ASH);
        night_text(369,272,MONO,ppm<0?"-":"+",HOT);
        number(488,272,MONO,ppm<0?-ppm:ppm,1,WHITE,NIGHT);
    } else {
        night_text(324,272,MONO,"UP",ASH);
        perf_time(396,272,up,WHITE);
    }
    box(24,108,587,54,NIGHT);
    number(203,151,LARGE,limit_us(perf_avg(&s)),1,WHITE,NIGHT);
    number(402,151,LARGE,limit_us(perf_p99(&s)),1,WHITE,NIGHT);
    number(601,151,LARGE,peak,1,ink,NIGHT);
    box(24,178,806,14,TRACK);
    box(24,178,peak<DEADLINE?peak*806/DEADLINE:806,14,ink);
    box(588,173,2,24,HOT); box(709,173,2,24,HOT);
    box(24,200,806,32,NIGHT);
    night_text(24,221,MONO,"PERIODS",ASH);
    number(231,221,MONO,s.count,1,WHITE,NIGHT);
    night_text(290,221,MONO,"LATE",ASH);
    number(454,221,MONO,s.late,1,s.late?HOT:WHITE,NIGHT);
    night_text(574,221,MONO,"70",ASH);
    night_text(695,221,MONO,"85",ASH);
    night_text(781,221,MONO,"100",ASH);
    box(24,281,480,85,NIGHT);
    for (unsigned i=0;i<BINS;i+=2) {
        unsigned n=s.bins[i]+s.bins[i+1];
        if (n>top) top=n;
    }
    while (top/gain>50000000) gain*=2;
    if (top) for (unsigned i=0;i<BINS;i+=2) {
        unsigned n=s.bins[i]+s.bins[i+1];
        unsigned height=n?2+(n/gain)*80/(top/gain):1;
        box(24+8*i,365-height,13,height,!n?TRACK:i>=48?HOT:WHITE);
    }
    box(664,246,166,156,NIGHT);
    unsigned vals[]={s.voices,p.fps,keys,scan_us,s.gap,overflow,error};
    for (unsigned i=0;i<7;++i) number(826,268+21*i,MONO,vals[i],1,i>=5 && vals[i]?HOT:WHITE,NIGHT);
    box(24,418,806,56,NIGHT);
    const char *run=m->column5?"SPACE":"V";
    if (p.active) {
        GuidePair help[2]={{run,"STOP"}};
        unsigned n=1;
        if (mode==PERF_LIVE) help[n++]=(GuidePair){"BACK","RETURN"};
        if (mode==PERF_CLOCK) help[n++]=(GuidePair){m->column5?"VOL":"Q/W","CLICK"};
        guide_row(458,NIGHT,help,n);
        if (mode==PERF_BENCH) {
            night_text(532,457,SMALL,"CASE",ASH);
            number(611,458,MONO,stage+1,2,HOT,NIGHT);
            night_text(620,458,MONO,"/",ASH);
            number(664,458,MONO,CASES,1,ASH,NIGHT);
        } else if (mode==PERF_SOAK) night_text(547,457,SMALL,"2 HOURS",ASH);
        else if (mode==PERF_CLOCK) night_text(547,457,SMALL,"10 MIN",ASH);
        perf_time(735,458,sec,WHITE);
    } else {
        GuidePair help[6]={{"L/R","MODE"}};
        unsigned n=1;
        if (!m->midi) {
            help[n++]=(GuidePair){run,"RUN"};
            help[n++]=(GuidePair){"X","USB"};
            if (!p.usb) help[n++]=(GuidePair){"D","KEY TEST"};
        }
        if (status>=DONE && out<=OFF && !m->playing) help[n++]=(GuidePair){"ENT","SAVE"};
        help[n++]=(GuidePair){"BACK","EXIT"};
        guide_row(458,NIGHT,help,n);
    }
}

#include "pad_ui.inc"

static unsigned page;

void ui_trace(unsigned phase) {
    static const char *const labels[]={"","TEST","MUTE TEST","HP INIT","DMA TEST","LOG DONE","LOG FAIL","SD ERROR"};
    static unsigned previous,revision;
    if (phase==4 && page==5 && previous==phase && revision==header_revision) return;
    previous=phase;
    revision=header_revision;
    box(0,0,phase>=5?854:176,65,INK);
    print(8,42,MONO,labels[phase],HOT,INK);
    if (phase>=5) {
        print(205,42,MONO,"USB    BACK / ENTER / TAP HERE TO PLAY",WHITE,INK);
        page=0;
    }
}

void ui_audio_fault(unsigned fault,unsigned peak,unsigned gap) {
    char code[]={'D','0'+fault,0};
    box(0,425,WIDTH,55,INK);
    print(24,460,MONO,code,HOT,INK);
    print(100,460,MONO,"MAX US",WHITE,INK);
    number(398,460,MONO,peak,1,HOT,INK);
    print(454,460,MONO,"GAP US",WHITE,INK);
    number(830,460,MONO,gap,1,HOT,INK);
    page=0; // repaint the normal footer on recovery
}

static void hex_field(int x,int y,unsigned value,unsigned digits) {
    char buf[9];
    buf[digits]=0;
    while (digits) {
        buf[--digits]="0123456789ABCDEF"[value&15];
        value>>=4;
    }
    print(x,y,MONO,buf,WHITE,INK);
}

// Only during boot, until the first debounced key.
void ui_keys(unsigned model,const uint8_t raw[7],const uint32_t sd[3],unsigned tick) {
    box(0,362,WIDTH,118,INK);
    print(24,397,MONO,model==4?"SH4 KEY":"SH5 KEY",HOT,INK);
    for (unsigned j=0;j<7;j++) {
        if (j==5) print(160+72*j,397,MONO,"--",DIM,INK);
        else hex_field(160+72*j,397,raw[j],2);
    }
    print(695,397,MONO,"SCAN",WHITE,INK);
    number(830,397,MONO,tick%100,2,HOT,INK);
    print(24,452,MONO,"SD",HOT,INK);
    for (unsigned j=0;j<3;j++) hex_field(160+224*j,452,sd[j],8);
    page=0; // restore the entire screen after diagnostics
}

#include "sample_ui.inc"
#include "library_ui.inc"

// The WAVE editor: one wavetable at full width, one point per column.
// The cursor column is lit, its bar is HOT, and the value reads out below
// the plot next to the bank chips. Geometry matches stage_touch.
static void wave_view(Machine *m,enum output out,unsigned vol,unsigned fault,int first) {
    static int8_t last_wave[WAVE_POINTS];
    static unsigned last_pos,last_no,last_bpm,last_sound,last_track;
    const int8_t *w=m->waves[m->wave_no];
    unsigned sound=(unsigned)(out+1)|(vol<<3)|(fault<<9);
    unsigned track=m->track|(header_track_state(m,m->track)<<3);
    int redraw_plot=first || m->wave_pos!=last_pos || m->wave_no!=last_no;
    for (unsigned i=0;!redraw_plot && i<WAVE_POINTS;++i)
        redraw_plot=w[i]!=last_wave[i];
    if (first) {
        box(0,0,WIDTH,HEIGHT,NIGHT);
        nav(NAV_SAMPLE,"WAVE");
        night_text(HEADER_CONTEXT_X,HEADER_BASE,SMALL,"TABLE",ASH);
        header_rule();
        box(24,422,806,2,TRACK);
        footer(NIGHT,(GuidePair[]){{"L/R","POINT"},{"E/R","VALUE"},
            {"U/D","TABLE"},{"I","SHAPE"},{"ENT","USE"}},5,"EXIT");
    }
    if (first || m->bpm!=last_bpm || sound!=last_sound || track!=last_track) {
        box(HEADER_TRACK_X,8,830-HEADER_TRACK_X,51,NIGHT);
        header_cluster(m,out,vol,fault);
        last_bpm=m->bpm;
        last_sound=sound;
        last_track=track;
    }
    if (!redraw_plot) return;
    last_pos=m->wave_pos;
    last_no=m->wave_no;
    __builtin_memcpy(last_wave,w,sizeof last_wave);
    // Wave number chip follows the bank selection.
    box(264,18,88,34,NIGHT);
    print(276,HEADER_BASE,MONO,"W",HOT,NIGHT);
    number(302,HEADER_BASE,MONO,m->wave_no+1,1,WHITE,NIGHT);
    box(24,80,806,276,NIGHT);
    for (unsigned i=0;i<=4;++i) box(WAVE_X,90+i*64,768,1,TRACK);
    box(WAVE_X,WAVE_Y,768,1,LINE);
    for (unsigned i=0;i<WAVE_POINTS;++i) {
        int x=WAVE_X+WAVE_DX*i,v=w[i];
        if ((int)i==m->wave_pos) box(x-5,84,22,268,TRACK);
        int top=v>0?WAVE_Y-v:WAVE_Y,bottom=v>0?WAVE_Y:WAVE_Y-v;
        if (bottom==top) bottom=top+1;
        box(x,top,12,bottom-top,i==(unsigned)m->wave_pos?HOT:AMBER);
    }
    box(24,364,300,44,NIGHT);
    night_text(24,392,MONO,"POINT",ASH);
    number(120,392,MONO,m->wave_pos+1,2,WHITE,NIGHT);
    int v=w[m->wave_pos];
    print(170,392,MONO,v<0?"-":"+",WHITE,NIGHT);
    number(216,392,MONO,v<0?-v:v,3,WHITE,NIGHT);
    for (unsigned i=0;i<WAVES;++i) {
        int x=356+58*i,sel=i==(unsigned)m->wave_no;
        box(x,366,50,34,sel?HOT:TRACK);
        print(x+8,391,MONO,"W",sel?INK:ASH,sel?HOT:TRACK);
        number(x+34,391,MONO,i+1,1,sel?INK:WHITE,sel?HOT:TRACK);
    }
}

void ui_draw(Machine *live,enum output out,unsigned vol,unsigned fault) {
    ui_pending=0;
    // DMA service during painting may cross a bar. Keep one coherent snapshot.
    // Transport, scene mix and USB link state may change during a refill.
    // Pattern changes run in the foreground, outside the DMA service.
    static unsigned last_header,last_status;
    if (inverse!=live->device.unit) { inverse=live->device.unit; page=0; }
    if (live->flow.page && (!live->playing || live->flow.beat) && !monitor.page && !live->home) {
        unsigned next=50+live->flow.page;
        if (live->flow.page==BEAT_VIEW) beat_view(live,out,vol,fault,page!=next);
        else flow_view(live,out,vol,fault,page!=next);
        page=next; return;
    }
    if (live->sampler.open) {
        sample_view(live,out,vol,fault,page!=42);
        page=42;
        return;
    }
    if (live->wave_page) {
        wave_view(live,out,vol,fault,page!=43);
        page=43;
        return;
    }
    if (live->fx_page && !live->playing) {
        // The stopped FX editor borrows the stage prologue: background
        // and live header first, then the FX page itself.
        static unsigned fx_header;
        unsigned state=live->bpm|((out+1)<<8)|(vol<<11)|(fault<<16)|(live->track<<24)|
            (header_track_state(live,live->track)<<27)|(fx_header_state(&live->fx)<<29);
        if (page!=45) { box(0,0,WIDTH,HEIGHT,NIGHT); header_rule(); }
        if (page!=45 || state!=fx_header) live_header(live,out,vol,fault);
        fx_header=state;
        live_fx(live,page!=45);
        page=45;
        return;
    }
    if (live->home && library.page) { library_view(live,out,vol,fault); page=0; return; }
    if (live->home) {
        // Fixed menu (M9): items never swap with the mode. An item that
        // belongs to the other mode stays visible, greyed and inert, so a
        // row always means the same destination.
        const char *entries[]={"SAVE WORK","TONES","SCENES","OUTPUT","SONG / GRID",
            "MOTION","ROW MUTE","MIDI ROUTE","USB MIDI","PERF / TEST"};
        const char *detail[]={"READY","LIST","CHAIN",out==HP?"HP":out==SPK?"SPK":out==OFF?"MUTE":"ERR",
            live->song.mode?"SONG":"GRID","EDIT","A/B ROW","SETUP",live->midi?"ON":"OFF","U"};
        box(0,0,854,480,NIGHT);
        box(0,70,427,354,BG);
        nav(NAV_HOME,"HOME");
        night_text(HEADER_CONTEXT_X,HEADER_BASE,SMALL,live->song.mode?"SONG":"GRID",ASH);
        night_text(243,HEADER_BASE,MONO,slots[live->tracks[live->track].slot],HOT);
        if (live->changed) night_text(303,HEADER_BASE,SMALL,"UNSAVED",HOT);
        header_rule();
        for (int r=0;r<10;r++) {
            int i=r;
            int y=73+r*35,sel=r+1==live->home;
            int inert=(r==1 && live->song.mode) || (r==2 && !live->song.mode) ||
                (r==5 && live->song.mode) || (r==6 && !live->song.mode);
            int bg=sel?INK:BG;
            box(24,y,379,34,bg);
            if (sel) box(24,y,5,34,RED);
            print(42,y+25,TEXT,entries[i],inert?DIM:sel?WHITE:INK,bg);
            print(391-width(MONO,detail[i]),y+24,MONO,detail[i],inert?DIM:sel?HOT:DIM,bg);
        }
        box(0,424,854,56,NIGHT);
        guide_row(458,NIGHT,(GuidePair[]){{"U/D","ITEM"},{"ENT","OPEN"},{"BACK","EXIT"}},3);
        header_cluster(live,out,vol,fault);
#ifndef UI_TEST
        uint32_t info[16];
        power_snapshot(info);
        const char *st[]={"IDLE",charge_flow()?"CHG":"WATCH","OFF","END","USB LOST","HOT","ADC ERR","TIMER","V LIMIT","CONFIG","PMU ERR"};
        const char *power=st[info[9]];
        night_text(568,458,SMALL,power,info[9]>3?HOT:ASH);
        if (info[12] && (int)info[10]>=0) {
            night_text(738,458,SMALL,"DIE",ASH);
            number(813,458,MONO,(info[10]+500)/1000,1,WHITE,NIGHT);
            night_text(819,458,SMALL,"C",ASH);
        }
#endif
        unsigned which=live->home-1;

        const char *const topic[]={"WORK FILE","SOUND BANK","SCENE BANK","OUTPUT","ARRANGE",
            "AUTOMATION","ROW MUTE","ROUTING","USB HOST","MONITOR"};
        const char *const explanation[]={"RESTORE ON NEXT BOOT","CHOOSE SYNTH OR SAMPLE","INSERT OR CHAIN SCENES",
            live->column5?(out==HP?"ENTER   SWITCH TO SPK":"ENTER   SWITCH TO HP"):"TOGGLE HEADPHONE OUTPUT",
            live->song.mode?"EDIT BOTH SIDES":"BUILD A SONG FROM SCENES",
            "STEP VALUES AND TIMING","SILENCE ONE TRACK","INTERNAL / MIDI / BOTH","CONNECT A MIDI DEVICE","LOAD AND INPUT TESTS"};
        night_text(451,127,LARGE,topic[which],WHITE);
        night_text(453,167,MONO,explanation[which],ASH);
        box(453,201,377,1,TRACK);
        if (live->column5) {
            guide_at(HOME_NEW_X,HOME_NEW_Y,"C","NEW SONG",NIGHT);
            guide_at(453,277,"D","DEMOS",NIGHT);
            guide_at(453,312,"X","SAVE AS",NIGHT);
            guide_at(453,347,"LEFT","SONG FILES",NIGHT);
            guide_at(453,382,"RIGHT","USER TONES",NIGHT);
            guide_at(453,417,"AUDIO","MUTE / RESUME",NIGHT);
        } else guide_at(453,254,"LIST","OPEN LIST",NIGHT);
        if (live->midi || monitor.usb) night_text(453,458,SMALL,"USB ACTIVE",ASH);
        page=0;
        return;
    }
    if (live->play.page) {
        unsigned next=30+live->play.page;
        pad_view(live,page!=next,out,vol,fault);
        page=next;
        return;
    }
    if (monitor.page) {
        perf_view(live,out,vol,fault,page!=20 || report.stage==STRESS);
        page=20;
        return;
    }
    static Machine snap;
    __builtin_memcpy(&snap,live,offsetof(Machine,bank));
    snap.flow=live->flow;
    __builtin_memcpy(snap.head,live->head,sizeof snap.head);
    unsigned t=live->track;
    if (live->motion_page) {
        *current(&snap)=*current(live);
    } else if (live->playing && !live->studio && live->song.mode && !live->fx_page) {
        for (unsigned j=0;j<TRACKS;++j) {
            unsigned i=snap.tracks[j].slot;
            snap.bank[j][i].live.tone=live->bank[j][i].live.tone;
        }
    } else if (live->playing && !live->studio && !live->song.mode && !live->fx_page) {
        for (unsigned j=0;j<TRACKS;++j) {
            unsigned i=snap.tracks[j].slot;
            snap.bank[j][i]=live->bank[j][i];
        }
    } else if (!live->playing || live->studio) {
        for (unsigned i=0;i<SLOTS;++i) snap.bank[t][i]=live->bank[t][i];
        if (live->song.mode && live->song.length) {
            unsigned id=live->song.row[live->song.pos].scene;
            if (id) for (unsigned j=0;j<TRACKS;j++) {
                unsigned a=live->scenes.bank[id-1].slot[j];
                snap.bank[j][a].live.tone=live->bank[j][a].live.tone;
            }
        }
    }
    Machine *m=&snap;
    if (m->route_page) { page=12; route_view(m,out,vol,fault); return; }
    if (m->motion_page) {
        unsigned view=13+m->motion_tab;
        motion_view(m,page!=view,out,vol,fault);
        page=view;
        return;
    }
    int stage=(m->playing && !m->studio) || (m->song.ended && out>OFF);
    int arrangement=m->song.mode && !m->studio;
    unsigned mode=m->studio==PREP?41:stage?(m->fx_page?11:4+m->song.mode):
        m->tone_pick?(m->tone_pick==TONE_FACTORY?45:8+m->tone_pick):m->scene_pick?(m->scene_pick==2?44:7):
        arrangement && m->song.length && m->song.row[m->song.pos].scene?8:
        arrangement?2+m->bits:m->sound_page?6:1;
    int first=page!=mode || (stage && ((last_header>>23)&1)!=m->song.ended);
    unsigned head=m->bpm|((out+1)<<9)|(vol<<12)|(fault<<18)|(m->song.ended<<23);
    static unsigned last_focus,last_scene;
    unsigned focus=m->track|((stage && m->song.mode?(m->muted>>m->track)&1:m->muted)<<3)|
        (m->midi<<11)|(monitor.warning<<16)|(monitor.active<<18)|(header_track_state(m,m->track)<<19);
    int refocus=first || last_focus!=focus;
    last_focus=focus;
    if (stage) {
        if (first) {
            box(0,0,WIDTH,HEIGHT,NIGHT);
            header_rule();
        }
        head|=(m->song.loop<<8)|(m->notice<<24)|(m->playing<<28)|(m->tracks[m->track].reverse_next<<29);
        head|=(m->fx.bypass<<30)|((unsigned)!!(m->fx.enabled || m->fx.drive || m->fx.comp)<<31);
        unsigned scene=m->scenes.armed|(m->scenes.pending<<1)|(m->scenes.stored<<5)|(m->scenes.empty<<9);
        static unsigned take_state;
        unsigned take=m->flow.armed|(m->flow.count<<1)|(m->flow.full<<9);
        if (take!=take_state || refocus || head!=last_header || scene!=last_scene) live_header(m,out,vol,fault);
        take_state=take; last_scene=scene;
        if (m->fx_page) live_fx(m,first);
        else {
            if (m->song.mode) live_song(m,first);
            else live_pattern(m,first);
            if (m->playing) live_scenes(m,first);
        }
    } else {
        unsigned state=m->storage|(m->notice<<4)|(m->changed<<9);
        head|=(m->playing<<8)|(m->cursor<<24);
        static unsigned last_slots;
        unsigned pair=m->tracks[m->track].slot|(m->tracks[m->track].next<<3);
        static unsigned footer_state;
        unsigned layout=m->flow.linked|(m->playing<<1);
        if (first || footer_state!=layout) { fixed(m); first=1; }
        footer_state=layout;
        if (first || refocus || arrangement || head!=last_header || pair!=last_slots)
            transport(m,out,vol,fault);
        last_slots=pair;
        if (first || state!=last_status) status(m);
        if (m->tone_pick) tone_picker(m,first);
        else if (arrangement) song_view(m);
        else if (m->sound_page) voice_view(m,first);
        else grid_view(m,first);
        last_status=state;
    }
    last_header=head;
    page=mode;
}

#ifdef RAM_TRIAL
void ui_trial(unsigned crc) {
    box(0,360,WIDTH,120,INK);
    print(24,403,MONO,"RAM TRIAL   /   MATCH CRC WITH JETSON",HOT,INK);
    hex_field(650,403,crc,8);
    print(24,449,MONO,"ENTER   START TRIAL       BACK   CANCEL",WHITE,INK);
}
#endif
