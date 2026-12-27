#include "machine.h"
#include "midi.h"

static uint32_t be(const uint8_t *p) {
    return ((uint32_t)p[0]<<24) | (p[1]<<16) | (p[2]<<8) | p[3];
}

static int same(const uint8_t *p, const char *s, unsigned size) {
    for (unsigned i=0; i<size; ++i) {
        if (p[i] != (uint8_t)s[i]) return 0;
        if (!s[i]) return 1;
    }
    return 0;
}

// Read only the first compatible string of the root node, before any child.
int model_from_fdt(const uint8_t *dt, unsigned available) {
    if (available<40 || be(dt)!=0xd00dfeed) return 0;
    unsigned total=be(dt+4), pos=be(dt+8), names=be(dt+12);
    unsigned len=be(dt+36), nlen=be(dt+32);
    if (total>available || total>0x100000 || pos>total || names>total ||
        len>total-pos || nlen>total-names || len<8 || be(dt+pos)!=1 || dt[pos+4]) return 0;
    unsigned end=pos+len;
    pos+=8;
    while (pos+4<=end) {
        unsigned tag=be(dt+pos);
        pos+=4;
        if (tag==4) continue;
        if (tag!=3 || pos+8>end) break;
        unsigned bytes=be(dt+pos), name=be(dt+pos+4);
        pos+=8;
        if (bytes>end-pos || name>=nlen) return 0;
        if (same(dt+names+name,"compatible",nlen-name)) {
            if (same(dt+pos,"sharp,pw-sh4",bytes)) return 4;
            if (same(dt+pos,"sharp,pw-sh5",bytes)) return 5;
            return 0;
        }
        pos+=(bytes+3)&~3u;
    }
    return 0;
}

uint64_t keys(int model, const uint8_t raw[7]) {
    // Hex nibbles = input bank and output column. raw[5] stays zero unless SH5 preflight succeeded.
    static const uint8_t map[2][KEY_COUNT]={
        {0x30,0x31,0x32,0x50,0x22,0x23,0x24,0x44,0x26,0x10,0x11,
         0x20,0x12,0x41,0x34,0x36,0x16,0x14,0x64,0x54,0x53,0x56,0x43,0x40,0x63,0x46,0x51,0x00,0x02,0x04,0x13,0x21,0x42,0x33,0x52,0x66,0x03,0x60},
        {0x61,0x62,0x63,0x36,0x26,0x24,0x23,0x34,0x10,0x51,0x52,
         0x54,0x53,0x16,0x22,0x20,0x12,0x14,0x43,0x41,0x33,0x40,0x46,0x60,0x44,0x31,0x66,0x00,0x06,0x04,0x13,0x11,0x21,0x32,0x42,0x30,0x03,0x64,0x50,0x01,0x02,0x56,0x05,0x15,0x25,0x35,0x45,0x55,0x65}
    };
    uint64_t out=0;
    if (model!=4 && model!=5) return 0;
    // As in brain-kbd-gpio.c, reject rows asserted on every driven
    // column. Use the six mandatory columns for the stuck-row mask.
    unsigned all=raw[0]&raw[1]&raw[2]&raw[3]&raw[4]&raw[6];
    for (unsigned k=0; k<(model==4?HOME_KEY:KEY_COUNT); ++k) {
        unsigned rc=map[model-4][k], row=rc>>4;
        out |= (uint64_t)(((raw[rc&15]&~all) >> (row+(row>=5))) & 1u) << k;
    }
    return out;
}

// The caller supplies a zero-initialized machine. No demo notes at boot.
// Factory wavetable bank: sine, saw, square, triangle, pulse, fall, organ,
// grit steps. The WAVE editor starts from these; a song file's wave page
// replaces them on load.
static const int8_t factory_waves[WAVES][WAVE_POINTS]={
    {0,25,49,71,90,106,117,125,127,125,117,106,90,71,49,25,0,-25,-49,-71,-90,-106,-117,-125,-127,-125,-117,-106,-90,-71,-49,-25},
    {-127,-119,-111,-102,-94,-86,-78,-70,-61,-53,-45,-37,-29,-20,-12,-4,4,12,20,29,37,45,53,61,70,78,86,94,102,111,119,127},
    {100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,-100,-100,-100,-100,-100,-100,-100,-100,-100,-100,-100,-100,-100,-100,-100,-100},
    {-127,-111,-95,-79,-64,-48,-32,-16,0,16,32,48,64,79,95,111,127,110,93,76,59,42,25,8,-8,-25,-42,-59,-76,-93,-110,-127},
    {110,110,110,110,110,110,110,110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110,-110},
    {127,119,111,102,94,86,78,70,61,53,45,37,29,20,12,4,-4,-12,-20,-29,-37,-45,-53,-61,-70,-78,-86,-94,-102,-111,-119,-127},
    {0,45,82,106,114,108,93,73,55,42,36,34,34,32,25,14,0,-14,-25,-32,-34,-34,-36,-42,-55,-73,-93,-108,-114,-106,-82,-45},
    {-38,-38,-38,-38,-82,-82,-82,-82,-19,-19,-19,-19,46,46,46,46,-108,-108,-108,-108,-102,-102,-102,-102,90,90,90,90,17,17,17,17},
};
void wave_defaults(Machine *m) { __builtin_memcpy(m->waves,factory_waves,sizeof factory_waves); }

void machine_init(Machine *m) {
    wave_defaults(m);
    m->bpm=120;
    m->fx.steps=3;
    m->fx.feedback=4;
    for (unsigned t=0;t<TRACKS;++t) m->fx.send[t]=4;
    for (unsigned i=0;i<SCENES;++i) m->scenes.bank[i].fx=m->fx;
    for (unsigned t=0;t<TRACKS;++t) {
        m->routing.channel[t]=t;
        m->tracks[t].level=16;
        for (unsigned i=0;i<SLOTS;++i)
            m->bank[t][i].live=(Patch){RASP,0,6,2,0,0,0,0};
        voice_reset(&m->voice[t]);
    }
}

int occupied(const Pattern *pat) {
    if (pat->live.tone || pat->live.octave || pat->live.drive!=6 ||
        pat->live.crush!=2 || pat->live.gate || pat->locks) return 1;
    const uint8_t *data=(const uint8_t *)&pat->motion;
    for (unsigned j=0;j<sizeof(Motion);++j) if (data[j]) return 1;
    for (unsigned j=0;j<16;++j) if (pat->note[j]) return 1;
    return 0;
}

// Slot == next means no pending request. During playback the edit target
// stays on the sounding pattern until the synthesis clock wraps at step 16.
static void select_slot(Machine *m) {
    m->tracks[m->track].slot=m->tracks[m->track].next;
    m->cursor=0;
}

static int available(const Machine *m,unsigned slot) {
    if (occupied(&m->bank[m->track][slot])) return 0;
    for (unsigned i=0;i<SCENES;++i)
        if ((m->scenes.used & (1u<<i)) && m->scenes.bank[i].slot[m->track]==slot) return 0;
    // A silent cue may be an intentional break in the arrangement.
    for (unsigned r=0;r<m->song.length;++r) {
        const Entry *e=&m->song.row[r];
        if (e->scene) continue; // The scene bank already protects these slots.
        for (unsigned b=0;b<e->bars;++b) if (side_at(e,m->track,b)==slot) return 0;
    }
    return 1;
}

static void duplicate(Machine *m) {
    if (m->playing) { m->notice=STOP_FIRST; return; }
    for (unsigned d=1;d<SLOTS;++d) {
        // Prefer the other half of this pair, even when starting on B.
        unsigned i=d==1?(m->tracks[m->track].slot^1u):(m->tracks[m->track].slot+d-(m->tracks[m->track].slot&1))%SLOTS;
        if (!available(m,i)) continue;
        m->bank[m->track][i]=*current(m);
        m->tracks[m->track].next=i;
        select_slot(m);
        m->changed=1;
        m->notice=COPY_OK;
        return;
    }
    m->notice=COPY_FULL;
}

static void song_select(Machine *m,unsigned pos) {
    Song *s=&m->song;
    s->pos=pos;
    if (s->length && s->row[pos].scene) m->bits=0;
    s->pass=m->cursor=0;
    for (unsigned t=0;t<TRACKS;++t) {
        Track *tr=&m->tracks[t];
        if (s->length) tr->slot=row_slot(m,&s->row[pos],t,0);
        tr->next=tr->slot;
        tr->reverse_next=0;
    }
}

unsigned next_row(const Song *s) {
    if (s->ended || !s->length) return SONG_ROWS;
    if (s->pass+1<s->row[s->pos].bars) return s->pos;
    if (s->pos+1<s->length) return s->pos+1;
    return s->loop?0:SONG_ROWS;
}

unsigned song_next(const Machine *m,unsigned t) {
    const Song *s=&m->song;
    unsigned row=next_row(s);
    if (row==SONG_ROWS) return SLOTS;
    if (queued_scene(m)) return queued_scene(m)->slot[t];
    unsigned pass=s->pass+1<s->row[s->pos].bars?s->pass+1:0;
    return row_slot(m,&s->row[row],t,pass)^m->tracks[t].reverse_next;
}

// Physical key identities survive page changes until the key is released.
// SH5 falls back to the six-column layout if its SD/pad check fails.
static unsigned layout(const Machine *m) {
    return m->model==4?0:m->column5?2:1;
}
static const struct {
    char labels[2][TRACKS+1];
    uint8_t code[2][TRACKS];
} pads[3]={
    {{"QWERTYIP","ASDFGHJL"},{{Q,W,E,R,T_OR_U,Y,I,P},{A,S_OR_O,D,F_OR_K,G,H,J,L}}},
    {{"QWERYUIO","ADGHJKL-"},{{Q,W,E,R,Y,T_OR_U,I,S_OR_O},{A,D,G,H,J,F_OR_K,L,FLIP}}},
    {{"QWERTYUI","ASDFGHJK"},{{Q,W,E,R,KEY_T,Y,T_OR_U,I},{A,KEY_S,D,KEY_F,G,H,J,F_OR_K}}}
};

const char *pad_labels(const Machine *m,int flip) {
    return pads[layout(m)].labels[flip];
}

static const struct {
    uint8_t code[SCENES];
    char label[SCENES][3];
} scene_keys[3]={
    {{Z,X,C,B_OR_M,N,FLIP,SPACE_OR_DOWN,ERASE},{"Z","X","C","B","N","-","SP","BS"}},
    {{Z,X,C,N,B_OR_M,P,SPACE_OR_DOWN,ERASE},{"Z","X","C","N","M","P","DN","BS"}},
    {{SH5_SCENES},{"Z","X","C","V","B","N","M","-"}}
};

const char *scene_label(const Machine *m,unsigned i) {
    return scene_keys[layout(m)].label[i];
}

LiveLog live_log;
static void scene_key(Machine *m,unsigned i) {
    ++live_log.hits[i];
    Scenes *s=&m->scenes;
    if (s->armed) {
        s->bank[i]=s->capture;
        s->used|=1u<<i;
        s->armed=0;
        s->stored=i+1;
        if (s->pending==i+1) s->pending=0;
        m->changed=1;
        return;
    }
    if (!(s->used & (1u<<i))) { s->empty=i+1; return; }
    if (m->song.mode && next_row(&m->song)==SONG_ROWS) return;
    s->pending=s->pending==i+1?0:i+1;
}

static void end_scene(Machine *m) {
    Scenes *s=&m->scenes;
    if (m->song.mode && s->current) {
        m->muted=s->song_mutes;
        m->fx=s->song_fx;
        for (unsigned t=0;t<TRACKS;++t)
            m->tracks[t].slot=m->tracks[t].next=row_slot(m,&m->song.row[m->song.pos],t,m->song.pass);
    }
    s->manual=s->current=0;
}

// Every arranged scene starts with its own saved mute state. Keep the
// pre-song live mutes separate so a following BITS row or stop restores them.
static void scene_mix(Machine *m,unsigned id) {
    if (!id) return;
    Scenes *s=&m->scenes;
    if (m->song.mode) {
        s->song_mutes=m->muted;
        s->song_fx=m->fx;
    }
    m->fx=s->bank[id-1].fx;
    m->muted=s->bank[id-1].muted;
    s->current=id;
}

// Called at the same boundary as the sequencer, before voice reset. No
// pattern copies, I/O or per-sample scene processing.
static void apply_scene(Machine *m) {
    Scenes *s=&m->scenes;
    const Scene *q=queued_scene(m);
    ++live_log.applied;
    live_log.last=s->pending;
    if (m->step) ++live_log.bad;
    scene_mix(m,s->pending);
    s->manual=1;
    for (unsigned t=0;t<TRACKS;++t) {
        Track *tr=&m->tracks[t];
        tr->slot=tr->next=q->slot[t];
        tr->reverse_next=0;
    }
    s->pending=m->cursor=0;
}

// Caller checks capacity. Insert immediately after the highlighted row.
static void insert_row(Machine *m,Entry entry) {
    Song *s=&m->song;
    unsigned dest=s->length?s->pos+1:0;
    for (unsigned j=s->length;j>dest;--j) s->row[j]=s->row[j-1];
    s->row[dest]=entry;
    ++s->length;
    s->ended=0;
    song_select(m,dest);
    m->changed=1;
}

static void snapshot(Snapshot *dst,const Machine *m,unsigned track);

// In the stopped list BS opens a one-shot picker. Intercept the same
// physical keys as on stage before P/N can reach the output selector.
static void pick_scene(Machine *m,uint64_t down) {
    Song *s=&m->song;
    m->notice=NORMAL;
    if (!m->scene_pick) {
        if (!m->scenes.used) m->notice=NO_SCENES;
        else if (s->length==SONG_ROWS) m->notice=SONG_FULL;
        else m->scene_pick=1;
        return;
    }
    if (down==1ull<<BACK || down==1ull<<ENTER) { m->scene_pick=0; return; }
    if (down==1ull<<SHIFT && m->column5) { m->scene_pick=3-m->scene_pick; return; }
    if (s->length>=SONG_ROWS) { m->notice=SONG_FULL; m->scene_pick=0; return; }
    for (unsigned i=0;i<SCENES;++i) {
        if (down!=(1ull<<scene_keys[layout(m)].code[i])) continue;
        if (!(m->scenes.used&(1u<<i))) { m->notice=EMPTY_SCENE; return; }
        snapshot(&m->undo,m,m->track);
        m->history=1;
        int chain=m->scene_pick==2;
        unsigned bars=s->length?s->row[s->pos].bars:chain?4:1;
        insert_row(m,(Entry){.scene=i+1,.bars=bars});
        m->scene_pick=chain && s->length<SONG_ROWS?2:0;
        return;
    }
}

static void set_tone(Patch *p,unsigned tone) {
    if (is_pcm(tone) && !is_pcm(p->tone)) {
        p->octave=1; // C3, original speed and clean playback.
        p->drive=p->crush=0;
    }
    if (tone==WTAB) p->color&=WAVES-1;
    if (p->crush>max_crush(tone)) p->crush=max_crush(tone);
    p->tone=tone;
}

static void cycle_tone(Patch *p,int delta,int wrap) {
    int i=p->tone;
    do {
        i+=delta;
        if (i<0 || i>=MODELS) {
            if (!wrap) return;
            i=0;
        }
    } while (is_pcm(i) && !pcm_length[i-TONES]);
    set_tone(p,i);
}

// The two rows of live pads double as direct oscillator selectors in the
// editor. Consume every pad here, including those shared with HP controls.
static Patch *tone_picker_patch(Machine *m) {
    Pattern *p=current(m);
    return m->tone_target==TONE_MAIN?&p->live:patch_at(p,m->cursor);
}
static unsigned install_preset(Machine *m,const Preset *preset,int factory,unsigned target);

static void tone_bank(Machine *m,unsigned bank) {
    const Patch p=*tone_picker_patch(m);
    m->tone_pick=bank;
    if (bank==TONE_FACTORY) {
        int i=factory_match(p);
        m->tone_choice=i<0?0:i;
    } else if (bank==TONE_EXTRA) m->tone_choice=p.tone>=TONES?p.tone:TONES;
    else m->tone_choice=p.tone<TONES?p.tone:0;
}

static void tone_open(Machine *m,unsigned target) {
    m->notice=NORMAL;
    m->tone_target=target;
    m->tone_track=m->track;
    m->tone_slot=m->tracks[m->track].slot;
    m->tone_step=m->cursor;
    tone_bank(m,tone_picker_patch(m)->tone<TONES?TONE_SYNTH:TONE_EXTRA);
}

static unsigned pick_tone(Machine *m,uint64_t down) {
    m->notice=NORMAL;
    if (!m->tone_pick) {
        tone_open(m,TONE_CURRENT);
        return 0;
    }
    if (down==1ull<<BACK || down==1ull<<ERASE || down==1ull<<V) {
        m->tone_pick=0;
        return down==1ull<<V?1u<<V:0;
    }
    if (down==1ull<<C) {
        if (m->tone_pick==TONE_FACTORY) tone_bank(m,tone_picker_patch(m)->tone<TONES?TONE_SYNTH:TONE_EXTRA);
        else tone_bank(m,TONE_FACTORY);
        return 0;
    }
    if (down==1ull<<SHIFT) {
        tone_bank(m,m->tone_pick==TONE_SYNTH?TONE_EXTRA:TONE_SYNTH);
        return 0;
    }
    if (m->tone_pick==TONE_FACTORY) {
        unsigned i=m->tone_choice;
        if (down==1ull<<UP || down==1ull<<SPACE_OR_DOWN) {
            m->tone_choice=(i+(down==1ull<<UP?FACTORY_COUNT-1:1))%FACTORY_COUNT;
        } else if (down==1ull<<LEFT || down==1ull<<RIGHT) {
            m->tone_choice=(i+(down==1ull<<LEFT?FACTORY_COUNT-8:8))%FACTORY_COUNT;
        } else if (down==1ull<<SYMBOL) {
            if (!m->playing) return 1u<<LISTEN;
            m->notice=STOP_FIRST;
        } else if (down==1ull<<ENTER) {
            if (m->playing && (m->track!=m->tone_track || m->tracks[m->track].slot!=m->tone_slot ||
                m->cursor!=m->tone_step)) { m->notice=WAIT_BAR; return 0; }
            if (install_preset(m,&factory_preset[i],1,m->tone_target)==LIB_OK) {
                m->tone_pick=0;
                m->field=OCTAVE;
            } else m->notice=NO_WAVE_SLOT;
        }
        return 0;
    }
    unsigned first=m->tone_pick==2?TONES:0;
    unsigned i=m->tone_choice;
    if (down==(1ull<<UP) || down==(1ull<<SPACE_OR_DOWN) || down==(1ull<<LEFT) || down==(1ull<<RIGHT)) {
        for (unsigned side=0;side<2;++side) {
            unsigned rows=tone_rows(m->tone_pick,side);
            for (unsigned row=0;row<rows;++row) {
                if (i!=tone_cell(m->tone_pick,side,row)) continue;
                if (down==(1ull<<UP)) row=(row+rows-1)%rows;
                else if (down==(1ull<<SPACE_OR_DOWN)) row=(row+1)%rows;
                else {
                    side^=1;
                    unsigned last=tone_rows(m->tone_pick,side)-1;
                    if (row>last) row=last;
                }
                m->tone_choice=tone_cell(m->tone_pick,side,row);
                return 0;
            }
        }
        return 0;
    }
    if (down==1ull<<SYMBOL) {
        if (m->playing) { m->notice=STOP_FIRST; return 0; }
        if (is_pcm(i) && !pcm_length[i-TONES]) { m->notice=NO_SAMPLE; return 0; }
        return 1u<<LISTEN;
    }
    for (unsigned j=first;j<(first?MODELS:TONES);++j) {
        unsigned key=pads[layout(m)].code[(j/8)&1][j%8];
        if (down==1ull<<ENTER ? i!=j : down!=1ull<<key) continue;
        i=j;
        if (is_pcm(i) && !pcm_length[i-TONES]) { m->notice=NO_SAMPLE; return 0; }
        m->tone_pick=0;
        if (m->playing && m->tone_target!=TONE_CURRENT &&
            (m->track!=m->tone_track || m->tracks[m->track].slot!=m->tone_slot || m->cursor!=m->tone_step)) {
            m->notice=WAIT_BAR;
            return 0;
        }
        Pattern *pat=current(m);
        Patch *p=tone_picker_patch(m);
        unsigned bit=1u<<m->cursor;
        int lock=m->tone_target==TONE_STEP && pat->note[m->cursor] && !(pat->locks&bit);
        if (!lock && p->tone==i) break;
        snapshot(&m->undo,m,m->track);
        m->history=m->changed=1;
        if (lock) {
            pat->locks|=bit;
            p=&pat->stored[m->cursor];
            *p=pat->live;
        }
        set_tone(p,i);
        break;
    }
    return 0;
}

static void fx_input(Machine *m,uint64_t down) {
    Effects *fx=&m->fx;
    if (down==1u<<BACK) { m->fx_page=0; return; }
    if (down==1u<<ENTER) {
        fx->bypass^=1;
        m->changed=1;
        return;
    }
    if (down==(1ull<<(m->column5?L:SHIFT))) {
        if (fx->enabled) m->changed=1;
        fx->enabled=0;
        return;
    }
    const uint8_t (*code)[TRACKS]=pads[layout(m)].code;
    for (unsigned t=0;t<TRACKS;++t) {
        if (down&(1ull<<code[0][t])) m->muted^=1u<<t;
        if (down&(1ull<<code[1][t])) {
            m->track=t;
            fx->enabled^=1u<<t;
            m->changed=1;
        }
    }
    uint8_t *value=0;
    int lo=0,hi=8,delta=0;
    if (m->column5 && (down==1ull<<S_OR_O || down==1ull<<P))
        down=1ull<<(down==1ull<<P?NEXT_TRACK:PREV_TRACK);
    if (down==1u<<PREV_TRACK || down==1u<<NEXT_TRACK) {
        value=&fx->send[m->track];
        lo=1;
        delta=down==1u<<NEXT_TRACK?1:-1;
    }
    for (unsigned i=0;i<SCENES;++i) {
        if (down!=1ull<<scene_keys[layout(m)].code[i]) continue;
        uint8_t *controls[]={&fx->steps,&fx->feedback,&fx->drive,&fx->comp};
        value=controls[i/2];
        if (i<2) { lo=1; hi=4; }
        else if (i<4) hi=7;
        delta=i&1?1:-1;
    }
    if (value && *value+delta>=lo && *value+delta<=hi) {
        *value+=delta;
        m->changed=1;
    }
}

// MOTION edits a single pattern. One undo snapshot per completed key or CC
// assignment, including a ramp across a whole lane. Never store incoming data.
static void motion_change(Machine *m,Motion v) {
    Motion *dst=&current(m)->motion;
    const uint8_t *a=(const uint8_t *)dst,*b=(const uint8_t *)&v;
    for (unsigned i=0;i<sizeof v;++i) if (a[i]!=b[i]) {
        snapshot(&m->undo,m,m->track);
        *dst=v;
        m->changed=m->history=1;
        return;
    }
}

void learn_cc(Machine *m,unsigned number) {
    if (!m->motion_page || !m->learn || number>=120) return;
    Motion v=current(m)->motion;
    v.cc[m->learn-1]=number+1;
    m->learn=0;
    motion_change(m,v);
}

static int bound(int value,int lo,int hi) {
    return value<lo?lo:value>hi?hi:value;
}

#include "workflow.inc"

static void edit_mod(Motion *v,unsigned lane,unsigned pos,int delta,int set) {
    static const uint8_t defaults[]={81,33,65,1,1,3,8};
    static const uint8_t maximum[]={128,128,128,3,3,6,15};
    uint8_t *controls[]={&v->filter,&v->wave,&v->rate,&v->heat};
    uint8_t *value=lane<3?&v->mod[lane][pos]:controls[lane-3];
    int old=lane<3?mod_value(v,lane,pos)+1:*value;
    *value=delta?bound(old+delta,lane<3,maximum[lane]):set?defaults[lane]:0;
    if (lane!=FILTER && !v->filter && (set || delta)) v->filter=1;
}

static void edit_groove(Motion *v,unsigned lane,unsigned pos,uint64_t k,int delta) {
    uint8_t *code=&v->time[pos];
    unsigned link=step_link(v,pos);
    int set=k==1u<<C;
    if (k==1u<<J || k==1u<<L) {
        lane=k==1u<<J?TIE:SLIDE;
        set=1;
    } else if (lane==SWING || lane==GLIDE) {
        uint8_t *value=lane==SWING?&v->swing:&v->glide;
        *value=delta?bound(*value+delta,0,lane==SWING?MAX_SWING:7):
            set?(lane==SWING?8:3):0;
        return;
    } else if (lane==NUDGE) {
        int shift=delta?nudge(*code)+delta:0;
        *code=(link<<5)|(bound(shift,pos?-MAX_SHIFT:0,MAX_SHIFT)&31);
        return;
    }
    if (pos) {
        if (set) link=link==lane?0:lane;
        else if (delta>0) link=lane;
        else if (link==lane) link=0;
        *code=(*code&31)|(link<<5);
    }
}

static void edit_trig(Rhythm *r,unsigned lane,unsigned pos,uint64_t k) {
    unsigned length=steps_in(r->length);
    if (k==1u<<UP) { r->pulses=r->length; return; }
    if (k==1u<<J || k==1u<<L) lane=RATCHET;
    int coarse=k==1u<<G || k==1u<<H;
    int delta=k==1u<<E || k==1u<<G || k==1u<<J?-1:
              k==1u<<R || k==1u<<H || k==1u<<L?1:0;
    int set=k==1u<<C;
    if (!delta && !set && k!=1u<<D && k!=1u<<Y && k!=1u<<I) return;
    if (lane<3) {
        Trigger *s=&r->step[pos];
        if (k==1u<<I || k==1u<<Y) {
            unsigned from=k==1u<<I?pos:pos?pos-1:length-1;
            for (unsigned i=0;i<16;++i) {
                if (k==1u<<I?i>=length:i!=pos) continue;
                Trigger *d=&r->step[i],*src=&r->step[from];
                if (lane==CHANCE) d->skip=src->skip;
                if (lane==CONDITION) d->condition=src->condition;
                if (lane==RATCHET) d->extra=src->extra;
            }
        } else if (lane==CHANCE) {
            s->skip=delta?bound(s->skip-delta*(coarse?25:5),0,100):set?50:0;
        } else if (lane==CONDITION) {
            s->condition=delta?bound(s->condition+delta*(coarse?5:1),0,CONDITIONS-1):set?PERIODIC+1:0;
        } else s->extra=delta?bound(s->extra+delta*(coarse?3:1),0,MAX_HITS-1):set;
    } else if (k!=1u<<Y && k!=1u<<I) {
        if (lane==SEED) {
            r->seed=delta?bound(r->seed+delta*(coarse?10:1),0,99):set?(r->seed+1)%100:0;
        } else {
            uint8_t *value=lane==LENGTH?&r->length:&r->pulses;
            int n=steps_in(*value);
            *value=delta?(unsigned)bound(n+delta*(coarse?4:1),1,16)%16:
                set?(lane==LENGTH?(pos+1)%16:r->length):0;
        }
    }
}

static unsigned motion_key(Machine *m,uint64_t k) {
    m->notice=NORMAL;
    if (m->learn) {
        m->learn=0;
        if (k==1u<<I || k==1u<<BACK) return 0;
    }
    if (k==1u<<BACK || k==1ull<<SPACE_OR_DOWN) {
        m->motion_page=m->studio=0;
        if (m->monitor_key) m->monitor_key=m->audition_note=0;
        return 0;
    }
    if (k==1u<<V || k==1u<<PREV_TRACK || k==1u<<NEXT_TRACK ||
        k==1u<<FLIP || k==1u<<MUTE_TRACK ||
        (!m->playing && (k==1u<<LISTEN || (!m->column5 && (k==1u<<P || k==1u<<N))))) return (unsigned)k;
    if (k==1u<<ENTER) {
        if (!m->playing) edit(m,1u<<BACK);
        return 0;
    }
    if (k==1u<<Z || k==1u<<X) {
        m->cursor=(m->cursor+(k==1u<<Z?15:1))&15;
        return 0;
    }
    if (k==1u<<A || k==1ull<<ERASE) {
        // A and ERASE are a true pair: forward and reverse tab walks over
        // all four tabs (L1 grammar; the old TRIG<->MIDI jump is gone).
        m->motion_tab=k==1ull<<ERASE?(m->motion_tab+MOTION_TABS-1)%MOTION_TABS:
            (m->motion_tab+1)%MOTION_TABS;
        m->lane=0;
        return 0;
    }
    unsigned lane=m->lane,tab=m->motion_tab;
    unsigned fields=tab==MOTION_TRIG?TRIG_FIELDS:tab==MOTION_GROOVE?GROOVE_FIELDS:MOTION_FIELDS;
    if (k==1u<<LEFT || k==1u<<RIGHT) {
        m->lane=(lane+(k==1u<<LEFT?fields-1:1))%fields;
        return 0;
    }
    if (k==1u<<SHIFT) {
        m->lane=tab!=MOTION_MIDI?(lane<3?3:0):
            lane==AUTO_A || lane==NUMBER_A?AUTO_B:AUTO_A;
        return 0;
    }
    if (tab==MOTION_MIDI && k==1u<<I && (lane==AUTO_A || lane==AUTO_B || lane==NUMBER_A || lane==NUMBER_B)) {
        if (m->ports&MIDI_RX) m->learn=lane==AUTO_A || lane==NUMBER_A?1:2;
        else m->notice=NEED_INPUT;
        return 0;
    }
    Motion v=current(m)->motion;
    unsigned pos=m->cursor;
    if (tab==MOTION_TRIG) edit_trig(&v.rhythm,lane,pos,k);
    else if (tab==MOTION_GROOVE) {
        int delta=k==1u<<E?-1:k==1u<<R?1:k==1u<<G?-4:k==1u<<H?4:0;
        if (k==1u<<Y && pos && lane<3) v.time[pos]=v.time[pos-1];
        else if (delta || k==1u<<C || k==1u<<D || k==1u<<J || k==1u<<L)
            edit_groove(&v,lane,pos,k,delta);
    } else if (tab==MOTION_MOD && k==1u<<I && lane<3) {
        for (unsigned i=0;i<16;++i) v.mod[lane][i]=v.mod[lane][pos];
    } else if (k==1u<<UP && lane<=AUTO_B) {
        uint8_t *row=tab==MOTION_MOD?v.mod[lane]:v.lane[lane];
        if (!row[0] || !row[15]) { m->notice=NEED_ENDS; return 0; }
        for (unsigned i=1;i<15;++i) row[i]=(row[0]*(15-i)+row[15]*i+7)/15;
    } else if (k==1u<<Y && lane<=AUTO_B) {
        uint8_t *row=tab==MOTION_MOD?v.mod[lane]:v.lane[lane];
        row[pos]=row[(pos+15)&15];
    } else {
        int delta=k==1u<<E?-1:k==1u<<R?1:k==1u<<G?-8:k==1u<<H?8:0;
        if (!delta && k!=1u<<C && k!=1u<<D) return 0;
        if (tab==MOTION_MOD) edit_mod(&v,lane,pos,delta,k==1u<<C);
        else if (lane==TRANSPOSE) {
            int val=delta?v.transpose+delta:0;
            v.transpose=val< -24?-24:val>24?24:val;
        } else {
            static const uint8_t init[]={96,65,65,75,72,1};
            static const uint8_t limit[]={127,128,128,120,120,128};
            uint8_t *value=lane<=AUTO_B?&v.lane[lane][pos]:
                lane==PROGRAM?&v.program:&v.cc[lane-NUMBER_A];
            int val=delta?*value+delta:k==1u<<C?init[lane]:0;
            *value=val<0?0:val>limit[lane]?limit[lane]:val;
            if ((lane==AUTO_A || lane==AUTO_B) && *value && !v.cc[lane-1])
                v.cc[lane-1]=init[NUMBER_A+lane-1];
        }
    }
    motion_change(m,v);
    return 0;
}

static void reset_audio(Machine *m);
static void wave_audition(Machine *m) {
    if (m->playing) return;
    m->audition=(Patch){WTAB,1,6,0,0,0,m->wave_no,0};
    m->audition_note=5;
    m->audition_tick=0;
    reset_audio(m);
    m->notice=AUDITION;
}

// The WAVE editor: one 32-point table fills the screen, the cursor walks
// point by point and every edit auditions immediately (LSDJ grammar).
// Z/X walk, E/R set the value, G/H coarsely, U/D change the bank slot,
// I cycles a factory shape into the slot, DEL zeroes it, BACK returns.
static unsigned wave_key(Machine *m,uint64_t k) {
    m->notice=NORMAL;
    m->wave_drag=0;
    int8_t *w=m->waves[m->wave_no];
    if (k==1ull<<BACK) { m->wave_page=0; return 0; }
    if (k==1ull<<ENTER) {
        Patch *p=patch_at(current(m),m->cursor);
        if (p->tone==WTAB && p->color!=m->wave_no) { p->color=m->wave_no; m->changed=1; }
        m->wave_page=0;
        return 0;
    }
    if (k==1ull<<Z || k==1ull<<LEFT) m->wave_pos=(m->wave_pos-1)&(WAVE_POINTS-1);
    else if (k==1ull<<X || k==1ull<<RIGHT) m->wave_pos=(m->wave_pos+1)&(WAVE_POINTS-1);
    else if (k==1ull<<UP) m->wave_no=(m->wave_no-1)&(WAVES-1);
    else if (k==1ull<<SPACE_OR_DOWN) m->wave_no=(m->wave_no+1)&(WAVES-1);
    else if (k==1ull<<E || k==1ull<<R || k==1ull<<G || k==1ull<<H) {
        int delta=k==1ull<<E?-1:k==1ull<<R?1:k==1ull<<G?-16:16;
        int v=w[m->wave_pos]+delta;
        w[m->wave_pos]=(int8_t)(v>127?127:v<-127?-127:v);
        m->changed=1;
        wave_audition(m);
    }
    else if (k==1ull<<I) {
        int cur=-1;
        for (int s=0;s<WAVES;++s) {
            unsigned j=0;
            while (j<WAVE_POINTS && w[j]==factory_waves[s][j]) ++j;
            if (j==WAVE_POINTS) { cur=s; break; }
        }
        __builtin_memcpy(w,factory_waves[(cur+1)&(WAVES-1)],WAVE_POINTS);
        m->changed=1;
        wave_audition(m);
    }
    else if (k==1ull<<ERASE) {
        __builtin_memset(w,0,WAVE_POINTS);
        m->changed=1;
        wave_audition(m);
    }
    else if (k==1ull<<SYMBOL) wave_audition(m);
    return 0;
}

static void voice_sample(Machine *m) {
    unsigned tone=patch_at(current(m),m->cursor)->tone;
    sample_open(m,is_pcm(tone)?tone-TONES:0);
}

static void voice_engine_panel(Machine *m) {
    m->engine_panel^=1;
    m->field=VCOLOR;
    m->voice_drag.field=0;
}

static void voice_field_step(Machine *m,int back) {
    do {
        m->field=(m->field+(back?FIELDS-1:1))%FIELDS;
    } while ((m->engine_panel && m->field>=VTYPE && m->field<=LEVEL) ||
             (!m->engine_panel && m->field>=VATTACK));
}

// Consume pads before forwarding transport / hardware actions. This runs
// once per debounced edge, never inside the sample loop or undo snapshots.
unsigned stage_input(Machine *m,uint64_t down) {
    if (m->studio==PREP && (down&(down-1))) return 0;
    if (m->motion_page) return motion_key(m,down);
    if (m->wave_page) return wave_key(m,down);
    if (m->fx_page && !m->playing) {
        if (down==1ull<<V) return 1u<<V;
        fx_input(m,down);
        return 0;
    }
    if (m->sound_page && !m->tone_pick && !m->scene_pick && !m->route_page &&
        (!m->playing || m->studio)) {
        if (down==(1ull<<Q)) { voice_engine_panel(m); return 0; }
        if (down==(1ull<<UP) || (m->model==5 && down==(1ull<<SPACE_OR_DOWN))) {
            voice_field_step(m,m->model==5 && down==(1ull<<UP));
            return 0;
        }
        if (down==(1ull<<LEFT)) return 1u<<E;
        if (down==(1ull<<RIGHT)) return 1u<<R;
        if (down==(1ull<<ERASE) && (m->field==VCUT || m->field==VRES)) {
            uint8_t *lane=&current(m)->motion.mod[m->field==VCUT?CUTOFF:RESONANCE][m->cursor];
            if (*lane) {
                snapshot(&m->undo,m,m->track);
                *lane=0;
                m->history=m->changed=1;
            }
            return 0;
        }
        if (!m->playing && down==(1ull<<P)) {
            voice_sample(m);
            return 0;
        }
    }
    if (!m->route_page && (!m->song.mode || m->studio) && !m->tone_pick && (!m->playing || m->studio) &&
        down==1ull<<SPACE_OR_DOWN) {
        // SH4's Space shortcut still reaches MOD from VOICE.
        if (m->sound_page) m->motion_tab=MOTION_MOD;
        m->motion_page=1;
        m->notice=m->sound_page=0;
        return 0;
    }
    if (!m->playing && !m->tone_pick && !m->scene_pick && down==1ull<<TEMPO_DEC) {
        if (m->tx.preview) midi_stop(m);
        m->route_page^=1;
        return 0;
    }
    if (m->route_page) {
        Routing *r=&m->routing;
        const uint8_t (*code)[TRACKS]=pads[layout(m)].code;
        if (down==1u<<BACK || down==1u<<ENTER) m->route_page=0;
        else if (down==1u<<C) midi_panic(m);
        else if (down==1u<<SHIFT) { r->clock^=1; m->changed=1; }
        else if (down==1u<<LEFT || down==1u<<RIGHT) {
            r->channel[m->track]=(r->channel[m->track]+(down==1u<<LEFT?15:1))&15;
            m->changed=1;
        }
        else if (down==1u<<G || down==1u<<H) {
            // The coarse pair, as everywhere else: +-4, wrapping like L/R.
            r->channel[m->track]=(r->channel[m->track]+(down==1u<<G?12:4))&15;
            m->changed=1;
        } else for (unsigned t=0;t<TRACKS;++t) {
            if (down==1ull<<code[0][t]) m->track=t;
            if (down==1ull<<code[1][t]) {
                m->track=t;
                r->route[t]=(r->route[t]+1)%3;
                m->changed=1;
            }
        }
        return 0;
    }
    if ((!m->playing || m->studio) && (!m->song.mode || m->studio) &&
        (m->tone_pick || down==1ull<<ERASE)) return pick_tone(m,down);
    if (!m->playing && m->song.mode && !m->bits &&
        (m->scene_pick || down==1ull<<ERASE)) {
        pick_scene(m,down);
        return 0;
    }
    if (!m->playing && !m->song.mode && down==(1ull<<F_OR_K)) return 1u<<MUTE_TRACK;
    if (!m->playing || m->studio) return down>>T_OR_U?0:(unsigned)down;
    m->notice=NORMAL;
    Scenes *s=&m->scenes;
    s->stored=s->empty=0;
    if (down==1u<<LISTEN) {
        s->armed=0;
        m->fx_page^=1;
        return 0;
    }
    if (m->column5 && down==1ull<<SPACE5) return 1u<<V;
    if (m->fx_page) {
        // Preserve transport, output and BPM on both stage pages.
        if ((!m->column5 && down==1u<<V) || down==1u<<SYMBOL || down==1u<<MUTE_TRACK) return (unsigned)down;
        if (down==1u<<LEFT) return 1u<<Q;
        if (down==1u<<RIGHT) return 1u<<W;
        fx_input(m,down);
        return 0;
    }
    if (m->column5 && down==1u<<BACK) {
        if (s->armed) s->armed=0;
        else if (s->pending) s->pending=0;
        else for (int i=0;i<TRACKS;i++) {
            m->tracks[i].next=m->tracks[i].slot;
            m->tracks[i].reverse_next=0;
        }
        return 0;
    }
    if (down==1u<<ENTER) {
        if (m->flow.armed) return 0;
        s->armed^=1;
        if (s->armed) {
            for (unsigned t=0;t<TRACKS;++t) s->capture.slot[t]=m->tracks[t].slot;
            s->capture.muted=m->muted|row_cuts(m);
            s->capture.fx=m->fx;
        }
        return 0;
    }
    for (unsigned i=0;i<SCENES;++i)
        if (down==(1ull<<scene_keys[layout(m)].code[i])) {
            scene_key(m,i);
            return 0;
        }
    s->armed=0;
    // Absolute launch: repeat presses keep the destination. Per-track
    // overrides after this gesture still apply at the same bar boundary.
    if (m->column5 && (down==1ull<<S_OR_O || down==1ull<<P)) {
        unsigned side=down==1ull<<P;
        unsigned row=m->song.mode?next_row(&m->song):0;
        if (row==SONG_ROWS) return 0;
        s->pending=0;
        for (unsigned t=0;t<TRACKS;t++) {
            Track *tr=m->tracks+t;
            if (!m->song.mode) tr->next=(tr->slot&~1u)|side;
            else if (!(m->song.row[row].silent&(1u<<t)))
                tr->reverse_next^=(song_next(m,t)&1)^side;
        }
        return 0;
    }
    unsigned mute=0,flip=0;
    for (unsigned t=0;t<TRACKS;++t) {
        const uint8_t (*code)[TRACKS]=pads[layout(m)].code;
        if (down & (1ull<<code[0][t])) mute|=1u<<t;
        if (down & (1ull<<code[1][t])) flip|=1u<<t;
    }
    if (mute || flip) {
        m->muted^=mute;
        unsigned row=m->song.mode?next_row(&m->song):0;
        for (unsigned t=0;t<TRACKS;++t) {
            if (!(flip & (1u<<t))) continue;
            if (m->song.mode && (row==SONG_ROWS || (m->song.row[row].silent & (1u<<t)))) continue;
            s->pending=0;
            if (!m->song.mode) m->tracks[t].next^=1;
            else m->tracks[t].reverse_next^=1;
        }
        return 0;
    }
    if (down & (down-1)) return 0;
    if (down==1u<<LEFT) return 1u<<Q;
    if (down==1u<<RIGHT) return 1u<<W;
    if (down==1u<<UP && m->song.mode) return 1u<<A;
    return (unsigned)down & ((1u<<V)|(1u<<LEFT)|(1u<<RIGHT)|(1u<<SHIFT)|
           (1u<<BACK)|(1u<<LISTEN)|(1u<<PREV_TRACK)|(1u<<NEXT_TRACK)|
           (1u<<MUTE_TRACK)|(1u<<SYMBOL));
}

// Capture a fader at pen-down. Motion cannot jump to the next channel,
// switch pages or retrigger a key even if the stylus crosses a divider.
static int fx_touch(Machine *m,unsigned x,unsigned y,int edge) {
    static unsigned drag;
    if (edge) {
        drag=0;
        if (y>=429 && y<475) {
            if (x>=700) m->fx_page=0;
            else if (x>=452 && x<678) fx_input(m,1u<<ENTER);
            else if (x>=238 && x<428) fx_input(m,1ull<<(m->column5?L:SHIFT));
            else return 0;
            return 1;
        }
        for (unsigned i=0;i<8;i++) {
            unsigned top=110+35*i+9*(i/4);
            if (y<top || y>=top+34 || x<16 || x>=416) continue;
            if (x<60) m->track=i;
            else if (x<114) fx_input(m,1ull<<pads[layout(m)].code[0][i]);
            else if (x<167) fx_input(m,1ull<<pads[layout(m)].code[1][i]);
            else if (x<368) { m->track=i; drag=i+1; break; }
            else m->track=i;
            return 1;
        }
        for (unsigned i=0;i<4;i++) {
            unsigned top=110+165*(i/2)+66*(i&1);
            if (y<top || y>=top+64 || x<438 || x>=844) continue;
            if (x>=744) {
                fx_input(m,1ull<<scene_keys[layout(m)].code[2*i+(x>=790)]);
                return 1;
            }
            drag=9+i;
        }
    }
    if (!drag) return 0;
    Effects *f=&m->fx;
    uint8_t *v;
    unsigned n;
    if (drag<=8) {
        unsigned t=drag-1;
        v=&f->send[t];
        n=x<=176?1:x>=360?8:1+(x-176)/23;
    } else {
        unsigned i=drag-9;
        uint8_t *p[]={&f->steps,&f->feedback,&f->drive,&f->comp};
        v=p[i];
        unsigned lo=!i,hi=i==0?4:i==1?7:8;
        n=x<=448?lo:x>=736?hi:lo+((x-448)*(hi-lo)+144)/288;
    }
    if (n==*v) return edge;
    *v=n;
    m->changed=1;
    return 1;
}

static int voice_touch(Machine *m,unsigned x,unsigned y,int edge);

// Latch the row on contact. A drag changes each crossed pad once,
// even if the pen doubles back. Scene recalls are tap-only.
int stage_touch(Machine *m,unsigned x,unsigned y,int edge) {
    static unsigned lane,visited,last;
    unsigned hit=0,t=8;
    if (edge) lane=visited=0;
    if (m->flow.page) return flow_touch(m,x,y,edge);
    if (flow_touch(m,x,y,edge)) return 1;
    if (m->wave_page) {
        if (edge) m->wave_drag=0;
        if (edge && y>=366 && y<400 && x>=356 && x<356+58*WAVES && (x-356)%58<50) {
            m->wave_no=(x-356)/58;
            return 1;
        }
        if (x<WAVE_X || x>=WAVE_X+WAVE_DX*WAVE_POINTS || y<84 || y>=352) return 0;
        if (edge) m->wave_drag=m->wave_no+1;
        if (m->wave_drag!=m->wave_no+1) return 0;
        int pos=(x-WAVE_X)/WAVE_DX,prev=m->wave_pos,val=bound(WAVE_Y-(int)y,-127,127);
        int8_t *wave=m->waves[m->wave_no];
        if (!edge && pos!=prev) {
            int step=pos>prev?1:-1,first=wave[prev];
            for (int i=prev+step;i!=pos;i+=step) {
                int n=first+(val-first)*(i-prev)/(pos-prev);
                if (wave[i]!=n) { wave[i]=n; m->changed=1; }
            }
        }
        if (wave[pos]!=val) { wave[pos]=val; m->changed=1; }
        m->wave_pos=pos;
        if (edge) wave_audition(m);
        return 1;
    }
    if (m->fx_page && !m->playing) {
        if (edge && header_fx_hit(x,y)) { m->fx_page=0; return 1; }
        return fx_touch(m,x,y,edge);
    }
    if (m->scene_pick && !m->playing) {
        if (!edge || x<451 || x>=831 || y<125 || y>=400) return 0;
        unsigned dx=x-451,dy=y-125;
        if (dx%96>=90 || dy%143>=132) return 0;
        unsigned i=dx/96+4*(dy/143);
        pick_scene(m,1ull<<scene_keys[layout(m)].code[i]);
        return 1;
    }
    if (m->tone_pick && (!m->playing || m->studio)) {
        if (!edge) return 0;
        if (x>=TONE_TAB_X && x<TONE_TAB_X+3*TONE_TAB_DX && y>=TONE_TAB_Y && y<TONE_TAB_Y+TONE_TAB_H) {
            tone_bank(m,TONE_SYNTH+(x-TONE_TAB_X)/TONE_TAB_DX);
            return 1;
        }
        if (x%427<24 || x%427>=404 || y<115) return 0;
        unsigned row=(y-115)/38;
        if (m->tone_pick==TONE_FACTORY) {
            unsigned choice=(m->tone_choice&~15u)+(x/427)*8+row;
            if (row>=8 || choice>=FACTORY_COUNT) return 0;
            m->tone_choice=choice;
            return 2;
        }
        if (row>=tone_rows(m->tone_pick,x/427)) return 0;
        m->tone_choice=tone_cell(m->tone_pick,x/427,row);
        return 2;
    }
    if (m->sound_page && !m->tone_pick && !m->scene_pick && !m->route_page && !m->motion_page &&
        !m->home && (!m->playing || m->studio)) return voice_touch(m,x,y,edge);
    if (m->studio==PREP && m->playing) {
        unsigned side=m->tracks[m->track].slot^1u;
        if (!edge || x/427!=(side&1) || x%427<24 || y<133) return 0;
        unsigned dx=x%427-24,dy=y-133;
        if (dx>=384 || dy>=260 || dx%96>=91 || dy%65>=60) return 0;
        m->cursor=(dy/65)*4+dx/96;
        edit(m,1u<<(m->bank[m->track][side].note[m->cursor]?D:C));
        return 1;
    }
    if (!m->playing || m->studio || m->play.page || m->home ||
        m->route_page || m->motion_page || m->scenes.armed) return 0;
    static int started_fx;
    if (edge) started_fx=m->fx_page;
    if (edge && header_fx_hit(x,y)) { m->fx_page^=1; return 1; }
    if (started_fx!=m->fx_page) return 0;
    if (m->fx_page) return fx_touch(m,x,y,edge);
    // Allow for edge compression of an uncalibrated resistive panel.
    if (y>=((m->song.mode || x>=163)?390u:412u) && y<480) hit=3;
    else if (m->song.mode) {
        // SH5 without calibration measured MUTE at 300..315 and
        // A/B at 331..345. Once started, allow vertical drift.
        int raw=m->model==5 && !m->device.calibrated;
        if (!edge && (lane==1 || lane==2) && y>=280 && y<379) hit=lane;
        else if (y>=(raw?289u:303u) && y<370) hit=y<(raw?324u:337u)?1:2;
    } else if (x>=64 && x<163) hit=x<115?1:2;
    if (!hit || (!edge && (hit!=lane || lane==3))) return 0;
    for (unsigned i=0;i<8;i++) {
        int start=92+91*i+12*(i/4);
        int top=112+36*i+14*(i/4);
        if ((hit==3 || m->song.mode)?((int)x>=start-(i==4?8:2) && (int)x<start+(i==3?95:89)):
            ((int)y>=top && (int)y<top+32)) { t=i; break; }
    }
    // A tap on a row label sends the whole mask before the sequencer
    // can advance. Leave a dead strip between the label and track 1.
    int all=edge && m->song.mode && hit!=3 && x>=10 && x<85;
    if (all) t=0;
    if (t==8) return 0;
    if (edge) { lane=hit; last=t; }
    unsigned lo=last<t?last:t,hi=last<t?t:last;
    last=t;
    unsigned mask=all?255u:(((2u<<hi)-(1u<<lo))&~visited);
    if (!mask) return 0;
    visited|=mask;
    uint64_t keys_down=0;
    if (hit==3) keys_down=1ull<<scene_keys[layout(m)].code[t];
    else for (unsigned i=0;i<8;i++)
        if (mask&(1u<<i)) keys_down|=1ull<<pads[layout(m)].code[hit-1][i];
    stage_input(m,keys_down);
    ++live_log.touches;
    live_log.tap=(hit<<8)|mask;
    return 1;
}

static unsigned mix_level(const Machine *m,unsigned t,unsigned velocity) {
    if (m->muted&(1u<<t)) return 0;
    unsigned g=4*m->tracks[t].level;
    return velocity?(g*velocity+127)>>7:g;
}

static unsigned initial_gain(Machine *m,unsigned t) {
    Pattern *p=&m->bank[t][m->tracks[t].slot];
    unsigned velocity=m->voice[t].tail_note?m->voice[t].tail_velocity:p->motion.lane[VELOCITY][m->step];
    return mix_level(m,t,velocity);
}

static void reset_audio(Machine *m) {
    m->monitor_key=m->monitor_velocity=0;
    if (m->tx.running || m->tx.preview) midi_stop(m);
    m->fx_page=0;
    m->bus=(FxState){.mix=m->fx.bypass?0:64,.drive=m->fx.drive*16};
    m->edge=m->strikes=0;
    for (unsigned t=0;t<TRACKS;++t) m->head[t]=(Playhead){0};
    m->odd=m->held=m->previous=0;
    for (unsigned t=0;t<TRACKS;++t) {
        voice_reset(&m->voice[t]);
        m->gain[t]=initial_gain(m,t);
    }
}

// Stopped, monophonic audition only. Never echo incoming notes or touch the
// score, transport or audio route. Keys outside the built-in range are ignored.
void monitor_note(Machine *m,unsigned channel,unsigned key,unsigned velocity) {
    if (m->playing || !m->motion_page || key<36 || key>71) return;
    if (!velocity) {
        if (m->monitor_key==key && m->monitor_channel==channel)
            m->monitor_key=m->audition_note=0;
        return;
    }
    reset_audio(m);
    m->monitor_key=key;
    m->monitor_channel=channel;
    m->monitor_velocity=velocity;
    m->audition=*patch_at(current(m),m->cursor);
    m->audition.octave=(key-36)/12;
    m->audition_note=1+(key-36)%12;
    m->audition_tick=0;
}

// Entry edits happen while stopped. Playback reads the same array in place.
static void song_edit(Machine *m,unsigned k) {
    Song *s=&m->song;
    unsigned i=s->pos;
    if (k==(1u<<A)) {
        s->loop^=1;
        if (next_row(s)==SONG_ROWS) {
            m->scenes.pending=0;
            for (unsigned t=0;t<TRACKS;++t) m->tracks[t].reverse_next=0;
        }
        m->changed=1;
        return;
    }
    if (!m->playing && s->length && s->row[i].scene) {
        Entry *e=&s->row[i];
        if (k==1u<<SHIFT || k==1u<<LISTEN) { m->notice=UNLINK_FIRST; return; }
        if (k==1u<<FLIP) {
            const Scene *scene=&m->scenes.bank[e->scene-1];
            e->scene=0;
            e->silent=scene->muted;
            for (unsigned t=0;t<TRACKS;++t) e->part[t]=part_for(scene->slot[t]);
            song_select(m,i);
            s->ended=0;
            m->changed=1;
            m->notice=UNLINKED;
            return;
        }
        if (k==1u<<Z || k==1u<<X) {
            unsigned id=e->scene-1;
            for (unsigned j=1;j<SCENES;++j) {
                id=(id+(k==1u<<Z?SCENES-1:1))%SCENES;
                if (!(m->scenes.used&(1u<<id))) continue;
                e->scene=id+1;
                song_select(m,i);
                s->ended=0;
                m->changed=1;
                break;
            }
            return;
        }
    }
    if (k==1u<<LISTEN) {
        if (m->playing) { m->notice=STOP_FIRST; return; }
        if (!s->length) { m->notice=SONG_EMPTY; return; }
        s->row[i].silent^=1u<<m->track;
        s->ended=0;
        song_select(m,i);
        m->changed=1;
        return;
    }
    if (m->playing && k==1u<<FLIP) {
        if (next_row(s)!=SONG_ROWS) m->tracks[m->track].reverse_next^=1;
        return;
    }
    if (m->bits && !m->playing && s->length && k==1u<<UP) {
        Entry *e=&s->row[i];
        unsigned src=side_at(e,m->track,m->bit),dst=src^1;
        if (!available(m,dst)) { m->notice=SIDE_BUSY; return; }
        m->bank[m->track][dst]=m->bank[m->track][src];
        e->part[m->track].sides^=1u<<m->bit;
        if (m->bit>=e->bars) e->bars=m->bit+1;
        for (unsigned t=0;t<TRACKS;++t)
            m->tracks[t].slot=m->tracks[t].next=side_at(e,t,m->bit);
        s->mode=s->ended=s->pass=m->bits=m->cursor=0;
        m->changed=1;
        m->notice=COPY_OK;
        return;
    }
    if (k==(1u<<V) || k==(1u<<UP)) {
        if (!s->length) { m->notice=SONG_EMPTY; return; }
        if (m->playing && k==(1u<<UP)) { m->notice=STOP_FIRST; return; }
        m->bits=0;
        m->playing^=1;
        m->tick=m->step=0;
        s->ended=0;
        song_select(m,m->playing && k==(1u<<V)?0:i);
        if (m->playing) scene_mix(m,s->row[s->pos].scene);
        reset_audio(m);
        return;
    }
    if (k==(1u<<SHIFT)) {
        if (m->playing) { m->notice=STOP_FIRST; return; }
        if (!s->length) { m->notice=SONG_EMPTY; return; }
        m->bits^=1;
        m->bit=s->ended?s->pass&7:0;
        s->ended=0;
        song_select(m,i);
        return;
    }
    if (!(k&((1u<<FLIP)|(1u<<C)|(1u<<D)|(1u<<LEFT)|(1u<<RIGHT)|(1u<<Z)|(1u<<X)|
             (1u<<E)|(1u<<R)|(1u<<G)|(1u<<H)|(1u<<J)|(1u<<L)|(1u<<Y)|(1u<<I)))) return;
    if (m->playing) { m->notice=STOP_FIRST; return; }
    s->ended=0;
    s->pass=0;
    if (s->length && k==(1u<<FLIP)) s->row[i].part[m->track].sides^=255;
    else if (s->length && m->bits && (k&((1u<<C)|(1u<<D)|(1u<<J)|(1u<<L)|(1u<<Z)|(1u<<X)))) {
        if (k==(1u<<Z) || k==(1u<<X)) {
            m->bit=(m->bit+(k==(1u<<X)?1:7))&7;
            return;
        }
        uint8_t old=s->row[i].part[m->track].sides;
        if (k==(1u<<C)) {
            s->row[i].part[m->track].sides^=1u<<m->bit;
            if (m->bit>=s->row[i].bars) s->row[i].bars=m->bit+1;
        }
        if (k==(1u<<D)) s->row[i].part[m->track].sides=0xaa;
        if (k==(1u<<J)) s->row[i].part[m->track].sides=0;
        if (k==(1u<<L)) s->row[i].part[m->track].sides=255;
        if (old==s->row[i].part[m->track].sides) return;
    } else if (k==(1u<<C)) {
        if (s->length==SONG_ROWS) { m->notice=SONG_FULL; return; }
        Entry row={.bars=1};
        if (s->length) row=s->row[i];
        else for (unsigned t=0;t<TRACKS;++t) row.part[t]=part_for(m->tracks[t].slot);
        insert_row(m,row);
        return;
    } else if (!s->length) {
        m->notice=SONG_EMPTY;
        return;
    } else if (k==(1u<<D)) {
        --s->length;
        for (unsigned j=i;j<s->length;++j) s->row[j]=s->row[j+1];
        s->row[s->length]=(Entry){0};
        if (i && i==s->length) --i;
    } else if (k==(1u<<Y) || k==(1u<<I)) {
        if (k==(1u<<Y)) i=i>=8?i-8:0;
        else i=i+8<s->length?i+8:s->length-1u;
        song_select(m,i);
        return;
    } else if (k==(1u<<LEFT) || k==(1u<<RIGHT)) {
        if (k==(1u<<LEFT) && i) --i;
        if (k==(1u<<RIGHT) && i+1<s->length) ++i;
        song_select(m,i);
        return;
    } else if (k==(1u<<J) || k==(1u<<L)) {
        if (k==(1u<<J)?!i:i+1>=s->length) return;
        unsigned dest=k==(1u<<J)?i-1:i+1;
        Entry tmp=s->row[i];
        s->row[i]=s->row[dest];
        s->row[dest]=tmp;
        i=dest;
    } else if (k==(1u<<Z) || k==(1u<<X)) {
        s->row[i].part[m->track].pair=(s->row[i].part[m->track].pair+(k==(1u<<Z)?3:1))%4;
    } else if (k==(1u<<G)) s->row[i].bars=bound((int)s->row[i].bars-4,1,MAX_BARS);
    else if (k==(1u<<H)) s->row[i].bars=bound((int)s->row[i].bars+4,1,MAX_BARS);
    else if (k==(1u<<E) && s->row[i].bars>1) --s->row[i].bars;
    else if (k==(1u<<R) && s->row[i].bars<MAX_BARS) ++s->row[i].bars;
    else return;
    song_select(m,i);
    m->changed=1;
}

static void bar_end(Machine *m) {
    if (m->notice==WAIT_BAR) m->notice=0;
    ++live_log.bars;
    take_bar(m);
    unsigned flips=0;
    if (!queued_scene(m)) for (unsigned t=0;t<TRACKS;t++) {
        Track *tr=&m->tracks[t];
        if (m->song.mode?tr->reverse_next:(tr->slot^tr->next)==1) flips|=1u<<t;
    }
    if (flips) { ++live_log.flips; live_log.flip_mask=flips; }
    Song *s=&m->song;
    m->scenes.stored=m->scenes.empty=0;
    if (!s->mode) {
        if (queued_scene(m)) { apply_scene(m); return; }
        for (unsigned t=0;t<TRACKS;++t) {
            Track *tr=&m->tracks[t];
            if (tr->slot!=tr->next && t==m->track &&
                !m->flow.beat && (!m->studio || (tr->slot^tr->next)!=1)) m->cursor=0;
            if (m->flow.beat && tr->slot!=tr->next && t==m->track) {
                m->flow.old=16;
                m->flow.drag=0;
            }
            tr->slot=tr->next;
        }
        return;
    }
    unsigned row=next_row(s);
    // Keep knob moves over repeats of the same arranged row, but never
    // carry a one-bar override into the arrangement or across a loop.
    int repeat=m->scenes.current && !m->scenes.manual && s->pass+1<s->row[s->pos].bars;
    Effects live=m->fx;
    end_scene(m);
    if (row==SONG_ROWS) {
        m->scenes.pending=m->scenes.armed=0;
        m->notice=NORMAL;
        take_finish(m);
        s->ended=1;
        m->fx_page=0;
        m->bus=(FxState){0};
        m->playing=m->tick=0;
        return;
    }
    unsigned pass=s->pass+1<s->row[s->pos].bars?s->pass+1:0;
    if (queued_scene(m)) apply_scene(m);
    else {
        for (unsigned t=0;t<TRACKS;++t) {
            Track *tr=&m->tracks[t];
            tr->slot=tr->next=song_next(m,t);
            tr->reverse_next=0;
        }
        scene_mix(m,s->row[row].scene);
        if (repeat) m->fx=live;
    }
    s->pos=row;
    s->pass=pass;
    if (!pass) m->cursor=0;
}

static void adjust(Patch *p,unsigned field,int delta) {
    if (field==MODEL) { cycle_tone(p,delta,0); return; }
    uint8_t *values[]={&p->tone,&p->octave,&p->gate,&p->drive,&p->crush,&p->decay,&p->color};
    static const int maximum[]={TONES-1,2,8,15,15,15,15};
    int lo=field==GATE?1:0,hi=maximum[field];
    if (field==CRUSH && hi>(int)max_crush(p->tone)) hi=max_crush(p->tone);
    if (field==VCOLOR && p->tone==WTAB) hi=WAVES-1; // COLOR selects the wave
    int cur=field==GATE?(int)gate_units(*p):*values[field];
    if (field==VCOLOR && p->tone==WTAB) cur&=WAVES-1;
    // Clamp instead of rejecting, so a coarse step still lands on the
    // boundary value instead of feeling dead near the end of a range.
    int n=cur+delta;
    if (n>hi) n=cur>hi?cur:hi;
    if (n<lo) n=lo;
    *values[field]=field==GATE?n%8:n;
}

static void shape_set(Patch *p,unsigned field,unsigned value) {
    unsigned shift=field==VATTACK?4:0;
    p->shape=(p->shape&~(15u<<shift))|(value<<shift);
}

static int voice_touch(Machine *m,unsigned x,unsigned y,int edge) {
    Track *tr=&m->tracks[m->track];
    unsigned side=x/VOICE_SIDE,local=x%VOICE_SIDE;
    Pattern *pat=current(m);
    Patch *p=patch_at(pat,m->cursor);
    if (edge) {
        m->voice_drag.field=0;
        if (!m->playing && y>=437 && y<465 && x>=VOICE_MIC_X && x<VOICE_MIC_X+VOICE_MIC_W) {
            voice_sample(m);
            return 1;
        }
        if (y>=402 && y<420) {
            for (unsigned i=0;i<16;++i) {
                unsigned left=24+49*i+9*(i/4);
                if (x>=left && x<left+44) { m->cursor=i; return 1; }
            }
        }
        if (side!=(tr->slot&1)) {
            if (!m->playing && !m->flow.linked && y>=89 && y<115 && local>=VOICE_X && local<VOICE_X+34) {
                tr->slot=tr->next=(tr->slot&~1u)|side;
                return 1;
            }
            return 0;
        }
        if (y>=89 && y<VOICE_PLOT_TOP && local>=VOICE_X+43 && local<VOICE_X+186) {
            m->field=MODEL;
            pick_tone(m,0);
            return 1;
        }
        if (y>=186 && y<VOICE_Y && local>=VOICE_PRESET_X && local<VOICE_PRESET_X+VOICE_PRESET_W) {
            tone_open(m,TONE_CURRENT);
            tone_bank(m,TONE_FACTORY);
            return 1;
        }
        if (y>=186 && y<VOICE_Y && local>=VOICE_X+VOICE_COL &&
            local<VOICE_X+VOICE_COL+VOICE_ROW_W) {
            voice_engine_panel(m);
            return 1;
        }
        unsigned field=FIELDS;
        if (y>=VOICE_PLOT_TOP && y<VOICE_PLOT_END && local>=VOICE_X && local<VOICE_X+VOICE_W) {
            if (p->tone==WTAB) { edit(m,1u<<ENTER); return 1; }
            if (is_pcm(p->tone) && !m->playing) { voice_sample(m); return 1; }
            m->field=DRIVE;
        } else if (y>=VOICE_Y && y<VOICE_Y+5*VOICE_DY && local>=VOICE_X) {
            unsigned col=local>=VOICE_X+VOICE_COL;
            unsigned offset=local-VOICE_X-col*VOICE_COL;
            if (offset>=VOICE_ROW_W || (y-VOICE_Y)%VOICE_DY>=35) return 0;
            field=voice_row(m->engine_panel,col,(y-VOICE_Y)/VOICE_DY);
            if (field==FIELDS) return 0;
            m->field=field;
            if ((y-VOICE_Y)%VOICE_DY<18) return 1;
        } else return 0;
        m->voice_drag.field=field;
        m->voice_drag.track=m->track;
        m->voice_drag.slot=tr->slot;
        m->voice_drag.step=m->cursor;
        m->voice_drag.dirty=0;
    }
    unsigned field=m->voice_drag.field;
    if (!field || m->voice_drag.track!=m->track || m->voice_drag.slot!=tr->slot ||
        m->voice_drag.step!=m->cursor || m->field!=(field==FIELDS?DRIVE:field)) {
        m->voice_drag.field=0;
        return 0;
    }
    if (field==VTYPE) m->voice_drag.field=0; // TYPE is tap-only.
    int px=(int)x-VOICE_X-VOICE_SIDE*(tr->slot&1);
    if (field!=FIELDS) px-=VOICE_SLIDER_X+(field>=VCOLOR?VOICE_COL:0);
    if (field==VATTACK || field==VFOLD) {
        unsigned n=(bound(px,0,VOICE_SLIDER_W)*15+VOICE_SLIDER_W/2)/VOICE_SLIDER_W;
        unsigned old=field==VATTACK?p->shape>>4:p->shape&15;
        if (n!=old) {
            if (!m->voice_drag.dirty) {
                snapshot(&m->undo,m,m->track);
                m->voice_drag.dirty=1;
            }
            shape_set(p,field,n);
            m->history=m->changed=1;
        }
        return 1;
    }
    uint8_t *values[]={&p->tone,&p->octave,&p->gate,&p->drive,&p->crush,&p->decay,&p->color,
        &pat->motion.filter,&pat->motion.mod[CUTOFF][m->cursor],&pat->motion.mod[RESONANCE][m->cursor],&tr->level};
    const unsigned limit[]={0,2,8,15,max_crush(p->tone),15,p->tone==WTAB?WAVES-1:15,3,127,127,16};
    unsigned n,index=field==FIELDS?DRIVE:field;
    if (field==FIELDS) n=(bound(px,0,VOICE_W-1)*15+(VOICE_W-1)/2)/(VOICE_W-1);
    else if (field==VTYPE) n=bound(px,0,163)/41;
    else {
        n=(bound(px,0,VOICE_SLIDER_W)*limit[field]+VOICE_SLIDER_W/2)/VOICE_SLIDER_W;
        if (field==GATE) n=n==8?0:n?n:1;
        if (field==VCUT || field==VRES) ++n;
    }
    int enable=(field==VCUT || field==VRES) && !pat->motion.filter;
    if (n!=*values[index] || enable) {
        if (!m->voice_drag.dirty) {
            snapshot(&m->undo,m,m->track);
            m->voice_drag.dirty=1;
            m->history=1;
        }
        *values[index]=n;
        if (enable) pat->motion.filter=1;
        m->changed=1;
        return 1;
    }
    return edge;
}

static void change(Machine *m,unsigned pressed) {
    if (pressed==(1u<<SYMBOL)) {
        if (m->playing) { m->notice=STOP_FIRST; return; }
        if (m->song.mode && m->bits && m->song.length)
            for (unsigned t=0;t<TRACKS;++t)
                m->tracks[t].slot=m->tracks[t].next=side_at(&m->song.row[m->song.pos],t,m->bit);
        m->bits=m->sound_page=0;
        m->song.mode^=1;
        m->song.ended=0;
        if (m->song.mode) song_select(m,m->song.pos);
        return;
    }
    // Tempo is not on G/H any more: it is a SHIFT-chord macro in
    // panel_key, so plain value keys can never change it by accident.
    int sound=(!m->playing || m->studio) && m->sound_page;
    if ((pressed & (1u<<V)) || (m->song.mode && pressed==(1u<<UP)))
        m->audition_note=0;
    // A playing song is not a dead end: SHIFT enters the same studio the
    // pattern player gets (VOICE over the sounding pattern, then GRID),
    // SPACE reaches MOTION from there, and HOME returns to the song.
    if (m->song.mode && m->playing && pressed==(1u<<SHIFT)) {
        if (!m->studio) m->studio=m->sound_page=1;
        else m->sound_page^=1;
        return;
    }
    if (m->song.mode && (pressed==(1u<<V) || (!m->studio && !sound))) {
        if (pressed==(1u<<V)) m->studio=m->sound_page=m->wave_page=0;
        if (!(m->playing && (pressed==(1u<<G) || pressed==(1u<<H))))
            song_edit(m,pressed);
        return;
    }
    if (pressed==(1u<<SHIFT)) {
        if (m->playing && !m->studio) m->studio=m->sound_page=1;
        else m->sound_page^=1;
        return;
    }
    int studio=!m->playing || m->studio;
    if (pressed==(1u<<FLIP)) {
        m->tracks[m->track].next^=1;
        if (!m->playing) m->tracks[m->track].slot=m->tracks[m->track].next;
        return;
    }
    if (pressed==(1u<<UP)) { duplicate(m); return; }
    if (pressed==(1u<<LEFT) || pressed==(1u<<RIGHT)) {
        if (sound) {
            voice_field_step(m,pressed==(1u<<LEFT));
            return;
        }
        m->tracks[m->track].next=(m->tracks[m->track].next+(pressed==(1u<<LEFT)?SLOTS-1:1))%SLOTS;
        if (!m->playing) select_slot(m);
        return;
    }
    // Keep current() and all playback/MIDI readers on the sounding slot.
    Pattern *pat=m->studio==PREP?&m->bank[m->track][m->tracks[m->track].slot^1]:current(m);
    if (pressed & (1u<<Z)) m->cursor=(m->cursor+15)&15;
    if (pressed & (1u<<X)) m->cursor=(m->cursor+1)&15;
    uint8_t *v=&pat->note[m->cursor];
    uint8_t before_note=*v;
    uint16_t before_locks=pat->locks;
    Patch before=*patch_at(pat,m->cursor);
    if (pressed & (1u<<C)) *v=(*v==12)?0:*v+1;
    if (pressed & (1u<<D)) *v=0;
    unsigned bit=1u<<m->cursor;
    if (!*v) pat->locks &= ~bit;
    else if (pressed & (1u<<Y)) {
        if (!(pat->locks & bit)) pat->stored[m->cursor]=pat->live;
        pat->locks ^= bit;
    }
    Patch *p=patch_at(pat,m->cursor);
    if (sound && pressed==(1u<<ENTER) && p->tone==WTAB) {
        m->wave_page=1;
        m->wave_no=p->color&(WAVES-1);
        m->wave_pos=0;
        m->wave_drag=0;
        return;
    }
    if (pressed & (1u<<A)) cycle_tone(p,1,1);
    // On the VOICE filter fields, I is FILL (as on the MOTION pages),
    // not the GRID octave cycle.
    int fill_field=sound && (m->field==VCUT || m->field==VRES);
    if ((pressed & (1u<<I)) && !fill_field) p->octave=p->octave==2?0:p->octave+1;
    if (studio && fill_field && pressed==(1u<<I)) {
        unsigned lane=m->field==VCUT?CUTOFF:RESONANCE;
        Motion *mo=&pat->motion;
        uint8_t value=mo->mod[lane][m->cursor],before_filter=mo->filter;
        int dirty=0;
        for (unsigned i=0;i<16;++i)
            if (mo->mod[lane][i]!=value) { mo->mod[lane][i]=value; dirty=1; }
        if (value && !mo->filter) mo->filter=1;
        if (dirty || mo->filter!=before_filter) m->changed=1;
        return;
    }
    if (studio && pressed==(1u<<J)) {
        m->clip=(Clip){.patch=*p,.valid=1,.note=*v,.locked=!!(pat->locks&bit),
                       .send=pat->motion.send[m->cursor],.dual=pat->motion.dual[m->cursor],.time=pat->motion.time[m->cursor],.trigger=pat->motion.rhythm.step[m->cursor]};
        for (unsigned i=0;i<3;++i) {
            m->clip.lane[i]=pat->motion.lane[i][m->cursor];
            m->clip.mod[i]=pat->motion.mod[i][m->cursor];
        }
        m->notice=COPY_OK;
        return;
    }
    if (studio && pressed==(1u<<L)) {
        Clip clip=m->clip;
        if (!clip.valid) { m->notice=NO_CLIP; return; }
        if (sound) *p=clip.patch;
        else {
            for (unsigned i=0;i<3;++i) {
                uint8_t *dst=&pat->motion.lane[i][m->cursor];
                if (*dst!=clip.lane[i]) m->changed=1;
                *dst=clip.lane[i];
                dst=&pat->motion.mod[i][m->cursor];
                if (*dst!=clip.mod[i]) m->changed=1;
                *dst=clip.mod[i];
            }
            if (pat->motion.send[m->cursor]!=clip.send) m->changed=1;
            pat->motion.send[m->cursor]=clip.send;
            if (pat->motion.dual[m->cursor]!=clip.dual) m->changed=1;
            pat->motion.dual[m->cursor]=clip.dual;
            if (!m->cursor) clip.time=bound(nudge(clip.time),0,MAX_SHIFT);
            if (pat->motion.time[m->cursor]!=clip.time) m->changed=1;
            pat->motion.time[m->cursor]=clip.time;
            Trigger *trig=&pat->motion.rhythm.step[m->cursor];
            if (trig->skip!=clip.trigger.skip || trig->condition!=clip.trigger.condition ||
                trig->extra!=clip.trigger.extra) m->changed=1;
            *trig=clip.trigger;
            *v=clip.note;
            pat->locks&=~bit;
            if (*v && (clip.locked || patch_id(clip.patch)!=patch_id(pat->live))) {
                pat->stored[m->cursor]=clip.patch;
                pat->locks|=bit;
            }
            p=patch_at(pat,m->cursor);
        }
    }
    if (studio && (pressed==1u<<E || pressed==1u<<R ||
                   (sound && (pressed==1u<<G || pressed==1u<<H)))) {
        int delta=pressed==1u<<E?-1:pressed==1u<<R?1:pressed==1u<<G?-4:4;
        if (sound && m->field==LEVEL) {
            Track *tr=&m->tracks[m->track];
            int level=bound((int)tr->level+delta,0,16);
            if (level!=(int)tr->level) {
                tr->level=level;
                m->changed=1;
            }
        } else if (sound && m->field==MODEL) {
            int step=delta<0?-1:1;
            for (int i=0;i<(pressed==1u<<G || pressed==1u<<H?4:1);++i) adjust(p,MODEL,step);
        } else if (sound && m->field==VTYPE) {
            // The filter type lives on the pattern, like its lanes; VOICE
            // edits it in place so sound design completes on one page (L2).
            Motion *mo=&pat->motion;
            uint8_t before=mo->filter;
            edit_mod(mo,3,m->cursor,delta,0);
            if (mo->filter!=before) m->changed=1;
        } else if (sound && (m->field==VCUT || m->field==VRES)) {
            // The pattern filter is edited in place, with MOTION / MOD
            // semantics: stored value is display+1, 0 inherits the default,
            // and touching a lane enables the filter (LP) when it was off.
            // G/H are the +-8 coarse keys here, as on the MOD page itself.
            unsigned lane=m->field==VCUT?CUTOFF:RESONANCE;
            Motion *mo=&pat->motion;
            uint8_t before=mo->mod[lane][m->cursor],before_filter=mo->filter;
            edit_mod(mo,lane,m->cursor,(pressed==1u<<G || pressed==1u<<H)?delta*2:delta,0);
            if (mo->mod[lane][m->cursor]!=before || mo->filter!=before_filter)
                m->changed=1;
        } else if (sound && (m->field==VATTACK || m->field==VFOLD)) {
            int value=m->field==VATTACK?p->shape>>4:p->shape&15;
            shape_set(p,m->field,bound(value+delta,0,15));
        } else if (sound) adjust(p,m->field,delta);
        else if (*v) *v=1+(*v-1+12+delta)%12;
        else *v=delta<0?12:1;
    }
    if (!studio && (pressed & (1u<<E)) && p->drive) --p->drive;
    if (!studio && (pressed & (1u<<R)) && p->drive<15) ++p->drive;
    if (!studio && (pressed & (1u<<J)) && p->crush) --p->crush;
    if (!studio && (pressed & (1u<<L)) && p->crush<max_crush(p->tone)) ++p->crush;
    if (*v!=before_note || pat->locks!=before_locks ||
        patch_id(*p)!=patch_id(before)) m->changed=1;
    if (pressed & (1u<<V)) {
        for (unsigned t=0;t<TRACKS;++t) m->tracks[t].next=m->tracks[t].slot;
        m->studio=0;
        m->playing^=1;
        m->tick=m->step=0;
        reset_audio(m);
    }
}

// History is deliberately independent of the oscillator, DMA clock and SD.
static void snapshot(Snapshot *dst,const Machine *m,unsigned track) {
    for (unsigned i=0;i<SLOTS;++i) dst->bank[i]=m->bank[track][i];
    dst->song=m->song;
    dst->track=track;
    for (unsigned t=0;t<TRACKS;++t) dst->tracks[t]=m->tracks[t];
    dst->cursor=m->cursor;
    dst->bpm=m->bpm;
}

static void undo_edit(Machine *m) {
    if (!m->history) { m->notice=NO_UNDO; return; }
    Snapshot tmp;
    m->track=m->undo.track;
    snapshot(&tmp,m,m->track);
    for (unsigned i=0;i<SLOTS;++i) m->bank[m->track][i]=m->undo.bank[i];
    m->song=m->undo.song;
    m->bpm=m->undo.bpm;
    m->cursor=m->undo.cursor;
    for (unsigned t=0;t<TRACKS;++t) {
        Track *tr=&m->tracks[t];
        *tr=m->undo.tracks[t];
        tr->next=tr->slot;
        tr->reverse_next=0;
    }
    m->song.ended=m->song.pass=0;
    if (m->song.mode) song_select(m,m->song.pos);
    m->undo=tmp;
    m->notice=m->history==1?UNDONE:REDONE;
    m->history=3-m->history;
    m->audition_note=0;
    m->changed=1;
}

void edit(Machine *m,unsigned pressed) {
    m->notice=NORMAL;
    if (pressed==1u<<V) {
        if (m->playing) take_finish(m);
        end_scene(m);
        m->scenes.pending=m->scenes.armed=m->scenes.stored=m->scenes.empty=0;
    }
    if (pressed==1u<<FLIP || (!m->song.mode && !m->sound_page &&
        (pressed==1u<<LEFT || pressed==1u<<RIGHT))) m->scenes.pending=0;
    if (pressed==1u<<PREV_TRACK || pressed==1u<<NEXT_TRACK) {
        m->track=(m->track+(pressed==1u<<NEXT_TRACK?1:TRACKS-1))%TRACKS;
        return;
    }
    if (pressed==1u<<LISTEN && m->playing) {
        m->track^=4;
        return;
    }
    if (pressed==1u<<MUTE_TRACK) {
        m->muted^=1u<<m->track;
        return;
    }
    if (pressed==1u<<LISTEN && !m->song.mode) {
        if (m->playing) return;
        Pattern *p=current(m);
        m->audition=m->tone_pick?*tone_picker_patch(m):*patch_at(p,m->cursor);
        if (m->tone_pick==TONE_FACTORY) m->audition=factory_preset[m->tone_choice].patch;
        else if (m->tone_pick) set_tone(&m->audition,m->tone_choice);
        m->audition_note=p->note[m->cursor]?p->note[m->cursor]:1;
        m->audition_tick=0;
        reset_audio(m);
        m->monitor_velocity=p->motion.lane[VELOCITY][m->cursor];
        m->notice=AUDITION;
        if (m->tone_pick) return; // Local audition never triggers a MIDI note.
        unsigned route=m->routing.route[m->track];
        if (route!=LOCAL && (m->ports&MIDI_TX)) midi_preview(m);
        if (route==EXTERNAL) {
            m->audition_note=0;
            if (!(m->ports&MIDI_TX)) m->notice=NEED_MIDI;
        }
        return;
    }
    if (pressed==1u<<BACK) {
        if (m->playing) {
            if (!m->song.mode) m->studio^=1;
            return;
        }
        if (m->sound_page || m->bits) { m->sound_page=m->bits=0; return; }
        undo_edit(m);
        return;
    }
    if (pressed==1u<<V || pressed==1u<<SYMBOL || pressed==1u<<SHIFT ||
        pressed==1u<<LEFT || pressed==1u<<RIGHT || pressed==1u<<P ||
        pressed==1u<<Q || pressed==1u<<W || pressed==1u<<N ||
        pressed==1u<<ENTER || (pressed==1u<<FLIP && (!m->song.mode || m->playing))) {
        change(m,pressed);
        return;
    }
    Snapshot prior;
    snapshot(&prior,m,m->track);
    unsigned was_dirty=m->changed;
    m->changed=0;
    change(m,pressed);
    if (m->changed) { m->undo=prior; m->history=1; }
    m->changed|=was_dirty;
}

#include "instrument.inc"
#include "sampler.inc"

// A rhythm is independent of the mixer and of every other lane. Derive the
// roll from the local cycle, not the number of DMA refills or audible voices.
static int passes(const Rhythm *r,unsigned t,unsigned slot,unsigned i,unsigned cycle,int previous) {
    Trigger trig=r->step[i];
    switch (trig.condition) {
    case ALWAYS: break;
    case FIRST: if (cycle) return 0; break;
    case LATER: if (!cycle) return 0; break;
    case PREV: if (!previous) return 0; break;
    case ELSE: if (previous) return 0; break;
    default: {
        unsigned phase,period=period_of(trig.condition,&phase);
        if (cycle%period!=phase) return 0;
        break;
    }
    }
    if (!trig.skip) return 1;
    if (trig.skip==100) return 0;
    uint32_t x=cycle*0x9e3779b9u+(1+i+16*slot+128*t+1024*r->seed)*0x85ebca6bu;
    x^=x>>16;
    x*=0x7feb352du;
    x^=x>>15;
    return ((x>>16)*100>>16)>=trig.skip;
}

// Anchor all nominal onsets to the bar. A fractional pulse period never
// accumulates rounding error. At 16 pulses the common path needs no divide.
static int onset(const Machine *m,const Motion *a,const Playhead *h) {
    if (h->pulse==h->pulses) return (16-m->step)*STEP_TICKS;
    int shift=offset_at(a,h->next);
    if (!h->pulse && shift<0) shift=0;
    int at=h->pulse*STEP_TICKS+shift*MICRO;
    return (h->pulses==16?at:at*16/h->pulses)-m->step*STEP_TICKS;
}

// Split refills at the master grid and local strikes. A ratchet is one
// decision, one CC setup and up to eight actual attacks, on all routes.
static void launch(Machine *m,unsigned t) {
    Playhead *h=&m->head[t];
    Voice *v=&m->voice[t];
    if (h->part+1>=h->hits) select_variant(m,t,h);
    Pattern *p=sounding(m,t);
    const Motion *a=&p->motion;
    const Rhythm *r=&a->rhythm;
    unsigned i=h->index,link=0;
    h->origin=h->due;
    if (h->part+1<h->hits) {
        ++h->part;
    } else {
        i=h->next;
        if (h->index!=16 && !i) ++h->cycle;
        h->allowed=passes(r,t,h->slot,i,h->cycle,h->previous);
        unsigned extra=r->step[i].extra;
        if (h->allowed && !extra && i && h->hold && p->note[h->pitch])
            link=step_link(a,i);
        if (link==SLIDE && !p->note[i]) link=0;
        h->index=i;
        h->part=0;
        h->hits=1+(h->allowed && p->note[i]?extra:0);
        h->next=i+1<h->length?i+1:0;
        ++h->pulse;
        int span=onset(m,h->variant==2?a:&m->bank[t][h->slot].motion,h)-h->origin;
        h->spacing=span;
        h->spare=0;
        if (h->hits>1) {
            h->spacing=span/h->hits;
            h->spare=span-h->spacing*h->hits;
        }
        h->gate_unit=h->pulses==16 && h->hits==1?75000:1200000/(h->pulses*h->hits);
        ++m->movement;
    }
    unsigned note=h->allowed?p->note[i]:0;
    if (!link) {
        int tail=v->tail_note && h->slot==v->tail_slot && !note &&
            !(((m->muted|row_cuts(m))>>t)&1) && (v->pos>>16)<pcm_length[v->tail.tone-TONES];
        if (!tail) voice_reset(v);
        h->age=0;
        h->source=h->pitch=i;
        m->gain[t]=mix_level(m,t,tail?v->tail_velocity:a->lane[VELOCITY][i]);
    } else {
        h->age+=h->duration;
        if (link==SLIDE) {
            h->pitch=i;
            Patch patch=*patch_at(p,h->source);
            patch.octave=patch_at(p,i)->octave;
            note=shifted(m,&patch,note);
            slide_voice(v,patch,note,(STEP_TICKS*(1+a->glide))/(h->pulses*m->bpm));
        }
    }
    v->divider=0;
    v->ramp=h->hits==1?0:h->hits==2?2:h->hits<=4?3:4;
    h->link=link;
    if (link!=TIE || a->lane[VELOCITY][i]) h->accent=i;
    h->previous=h->allowed && p->note[h->pitch];
    h->hold=0;
    // Only the final subdivision can sustain into the following cell.
    // An inactive destination must not lengthen a short gate.
    if (h->previous && h->part+1==h->hits && h->pulse<h->pulses && h->next) {
        unsigned next=step_link(a,h->next);
        if ((next==TIE || (next==SLIDE && p->note[h->next])) && !r->step[h->next].extra)
            h->hold=passes(r,t,h->slot,h->next,h->cycle,1);
    }
    h->duration=h->spacing+(h->part<h->spare);
    h->due=h->origin+(int)h->duration;
    m->strikes|=1u<<t;
}

static void fire_due(Machine *m,int boundary) {
    unsigned edge=STEP_TICKS;
    int keep=m->bus.left!=0;
    for (unsigned t=0;t<TRACKS;++t) {
        Playhead *h=&m->head[t];
        if (h->due<=(int)m->tick) launch(m,t);
        else if (h->index!=16) keep=1;
        if (h->link || m->voice[t].tail_note) keep=1;
        if (h->due<(int)edge) edge=h->due;
    }
    if (boundary && !keep) m->odd=m->held=m->previous=0;
    m->edge=edge;
}

static void begin_bar(Machine *m) {
    for (unsigned t=0;t<TRACKS;++t) {
        unsigned slot=m->tracks[t].slot;
        const Motion *a=m->play.audition && m->play.focus==t?&m->play.draft.motion:&m->bank[t][slot].motion;
        Playhead *h=&m->head[t];
        unsigned length=steps_in(a->rhythm.length),pulses=steps_in(a->rhythm.pulses);
        // The same slot carries its loop position through scene and song
        // boundaries, even while muted. Structural changes latch at a bar.
        int carry=h->slot==slot && h->length==length && h->pulses==pulses && h->pulse==pulses;
        unsigned pulse=m->step?m->step*pulses/16:0;
        *h=(Playhead){.index=16,.slot=slot,.length=length,.pulses=pulses,.pulse=pulse,
                      .cycle=carry?h->cycle+!h->next:0,.previous=carry?h->previous:0,
                      .next=carry?h->next:pulse?pulse%length:0};
        h->due=onset(m,a,h);
    }
    fire_due(m,1);
}

static void step_end(Machine *m) {
    m->tick-=STEP_TICKS;
    m->step=(m->step+1)&15;
    m->tx.pulse=0;
    if (!m->step) {
        bar_end(m);
        if (m->playing) begin_bar(m);
        return;
    }
    for (unsigned t=0;t<TRACKS;++t) {
        m->head[t].origin-=STEP_TICKS;
        m->head[t].due-=STEP_TICKS;
    }
    fire_due(m,1);
}

// Integer headroom for four full-level voices in the dry mix.
static int master(int total) {
    int mag=total<0?-total:total;
    mag=(mag+128)>>8;
    if (mag>768) mag=768+((mag-768)>>2);
    if (mag>1024) mag=1024;
    return total<0?-mag:mag;
}

// A gradual knee on the parallel-driven mix, with the same output ceiling.
static int driven_master(int total) {
    int mag=total<0?-total:total;
    mag=(mag+128)>>8;
    if (mag>640) mag=640+((mag-640)>>1);
    if (mag>832) mag=832+((mag-832)>>2);
    if (mag>1024) mag=1024;
    return total<0?-mag:mag;
}

// All delay samples use the internal 22.05 kHz clock. At 50 BPM the
// longest tap (one beat) is 26460 samples. A validity count avoids a
// synchronous 64 KiB clear on song start or live bypass.
_Static_assert(DELAY_SIZE>26460 && !(DELAY_SIZE&(DELAY_SIZE-1)), "delay ring");

static void set_tap(FxState *b,unsigned bpm,unsigned steps) {
    unsigned key=bpm*8+steps;
    if (b->tempo==key) return;
    b->tempo=key;
    b->old=b->distance;
    b->distance=(330750*steps+bpm/2)/bpm;
    b->fade=b->left?128:0;
}

static int tap(const Machine *m,const FxState *b,unsigned distance) {
    return b->valid>=distance?m->delay[(b->write-distance)&(DELAY_SIZE-1)]:0;
}

static int echo(Machine *m,FxState *b,int sent) {
    int wet=tap(m,b,b->distance);
    if (b->fade) {
        wet+=((tap(m,b,b->old)-wet)*(int)b->fade)>>7;
        --b->fade;
    }
    // One track contributes at most 256 at full send. Feedback <= 7/8
    // bounds the ring at +/-16384. Truncate toward zero on both polarities.
    int input=sent/2048+wet*m->fx.feedback/8;
    m->delay[b->write]=input;
    b->write=(b->write+1)&(DELAY_SIZE-1);
    if (b->valid<DELAY_SIZE) ++b->valid;
    if (input) b->left=26460;
    else if (b->left && !--b->left) b->valid=0;
    return wet;
}

// Q11 rectified envelope, fast attack and slow release. Compute 4:1
// above the threshold once per 32 points, then slew the Q8 gain.
static int compress_bus(FxState *b,int x,unsigned amount) {
    int level=(x<0?-x:x)*2048;
    int diff=level-b->envelope;
    b->envelope+=diff>>(diff>0?7:11);
    if (!b->divider) {
        int peak=b->envelope>>11;
        int threshold=576-64*(int)amount;
        b->target=amount && peak>threshold?192*(peak-threshold)/peak:0;
    }
    b->divider=(b->divider+1)&31;
    if (b->reduction!=b->target) b->reduction+=b->reduction<b->target?1:-1;
    return x*(256-b->reduction)/256;
}

static int process_bus(Machine *m,FxState *b,int dry,int sent) {
    const Effects *fx=&m->fx;
    if (fx->bypass) {
        if (!b->mix || !--b->mix) {
            if (b->valid || b->envelope || b->drive) *b=(FxState){0};
            return master(dry);
        }
    } else if (b->mix<64) ++b->mix;
    int total=dry;
    if (sent || b->left) total+=echo(m,b,sent)*256;
    // Colour a parallel low-mid band. The direct mix keeps its transient
    // and the sub stays independent of the driven branch.
    int target=fx->drive*16;
    if (b->drive!=target) b->drive+=b->drive<target?1:-1;
    if (b->drive) {
        int body=b->bass_body-b->bass_dc;
        b->bass_body=(59*b->bass_body+5*total)/64; // ~285 Hz
        b->bass_dc=(127*b->bass_dc+total)/128;      // ~28 Hz
        int mag=bound(body<0?-body:body,0,262144);
        mag=(mag*(64+b->drive))>>6;
        if (mag>32768) mag=32768+((mag-32768)>>2);
        if (mag>81920) mag=81920+((mag-81920)>>3);
        total+=(((body<0?-mag:mag)*b->drive)>>7);
    } else {
        b->bass_body=b->bass_dc=0;
    }
    int x=b->drive?driven_master(total):master(total);
    if (fx->comp || b->reduction || b->target) {
        x=compress_bus(b,x,fx->comp);
        if (!fx->comp && !b->reduction && !b->target) b->envelope=b->divider=0;
    }
    if (b->mix==64) return x;
    int clean=master(dry);
    return clean+((x-clean)*b->mix>>6);
}

static uint32_t mono(int v) {
    uint32_t word=(uint16_t)v;
    return word|(word<<16);
}

static void mix_span(Machine *m,uint32_t *out,unsigned n) {
    unsigned tick=m->tick;
    if (m->odd) {
        *out++=mono(m->held);
        m->odd=0;
        --n;
        tick+=m->bpm;
    }
    if (!n) return;
    int sum[64],send[64];
    unsigned points=(n+1)/2;
    FxState *bus=&m->bus;
    unsigned sends=m->fx.bypass?0:m->fx.enabled;
    int active=m->fx.bypass?bus->mix!=0:
        sends || bus->left || m->fx.drive || m->fx.comp || bus->drive || bus->reduction || bus->target;
    if (active) {
        if (sends || bus->left) set_tap(bus,m->bpm,m->fx.steps);
        for (unsigned j=0;j<points;++j) sum[j]=send[j]=0;
    }
    unsigned cuts=row_cuts(m);
    if (m->play.page==ALTER_VIEW && m->play.pad==12) {
        unsigned keep=0;
        for (unsigned t=0;t<TRACKS;++t) {
            const Playhead *h=&m->head[t];
            if (is_kick(patch_at(sounding(m,t),h->index==16?0:h->source)->tone))
                keep|=1u<<t;
        }
        cuts|=(keep?~keep:254u);
    }
    int any=active;
    unsigned voices=0;
    for (unsigned t=0;t<TRACKS;++t) {
        if ((cuts&(1u<<t)) || m->routing.route[t]==EXTERNAL) continue;
        Track *tr=&m->tracks[t];
        Pattern *p=sounding(m,t);
        Voice *v=&m->voice[t];
        const Playhead *h=&m->head[t];
        if (h->index==16) continue;
        unsigned age=tick-h->origin;
        unsigned note=h->allowed?p->note[h->pitch]:0;
        Patch patch=*patch_at(p,h->source);
        patch.octave=patch_at(p,h->pitch)->octave;
        if (!note && v->tail_note) {
            note=v->tail_note;
            patch=v->tail;
        }
        unsigned velocity=v->tail_note && (!h->allowed || !p->note[h->pitch])?v->tail_velocity:p->motion.lane[VELOCITY][h->accent];
        int target=mix_level(m,t,velocity);
        if (!note || (!target && !m->gain[t])) {
            m->gain[t]=target;
            continue;
        }
        if (is_pcm(patch.tone) && !patch.gate) {
            if ((v->pos>>16)>=pcm_length[patch.tone-TONES]) continue;
            v->tail=patch;
            v->tail_note=note;
            v->tail_slot=tr->slot;
            v->tail_velocity=velocity;
        } else {
            v->tail_note=0;
            if (!h->hold && age>=gate_units(patch)*h->gate_unit) continue;
        }
        if (!any) {
            for (unsigned j=0;j<points;++j) sum[j]=0;
            any=1;
        }
        if (m->play.page==TOUCH_VIEW || h->blend || p->motion.dual[h->index] || v->color || patch.color)
            color_patch(m,t,p,h,&patch);
        unsigned amount=(sends>>t)&1?m->fx.send[t]:0;
        unsigned lock=p->motion.send[h->index];
        if (amount && lock) amount=lock-1;
        note=shifted(m,&patch,note);
        ++voices;
        add_voice(m,t,patch,note,age,sum,points,target,send,amount);
    }
    if (voices>m->voices) m->voices=voices;
    int previous=m->previous;
    if (!any) {
        if (previous) { *out++=mono(previous>>1); --n; }
        while (n--) *out++=0;
        m->previous=0;
        return;
    }
    // Localize filter, drive, compressor and delay indices. Keep the
    // 64 KiB delay line in SDRAM and publish state before the next event.
    FxState working;
    if (active) working=*bus;
    for (unsigned j=0;j<points;++j) {
        int sample=active?process_bus(m,&working,sum[j],send[j]):master(sum[j]);
        *out++=mono((previous+sample)>>1);
        previous=sample;
        if (2*j+1<n) *out++=mono(sample);
        else { m->held=sample; m->odd=1; }
    }
    if (active) *bus=working;
    m->previous=previous;
}

void render(Machine *m,uint32_t *out,unsigned count) {
    m->voices=m->audition_note?1:0;
    if (m->tx.preview) {
        unsigned elapsed=count*m->bpm;
        if (elapsed>=m->tx.preview) midi_stop(m);
        else m->tx.preview-=elapsed;
    }
    if (!out && count && (m->bus.left || m->bus.envelope)) m->bus=(FxState){0};
    while (count && m->playing) {
        if (!m->edge) begin_bar(m);
        if (m->tick>=m->edge) fire_due(m,0);
        unsigned n=count>128?128:count;
        if (m->tick+n*m->bpm>=m->edge)
            n=(m->edge-m->tick+m->bpm-1)/m->bpm;
        if (m->ports&MIDI_TX) midi_span(m,m->tick+n*m->bpm);
        m->strikes=0;
        if (out) {
            mix_span(m,out,n);
            out+=n;
        }
        m->tick+=n*m->bpm;
        count-=n;
        if (m->tick>=STEP_TICKS) {
            step_end(m);
            if (m->tx.running && !m->playing) midi_stop(m);
        }
    }
    if (!out) return;
    if (m->audition_note && m->audition.tone==WTAB)
        m->voice[0].wave=m->tone_pick==TONE_FACTORY?factory_waves[m->audition.color&(WAVES-1)]:
            m->waves[m->audition.color&(WAVES-1)];
    while (count && m->audition_note) {
        int sample;
        if (m->odd) { sample=m->held; m->odd=0; }
        else {
            int v=synth(&m->voice[0],&m->audition,m->audition_note,m->audition_tick);
            const Motion *a=&current(m)->motion;
            if (!m->sampler.open && a->filter) v=filter_point(&m->voice[0],a,m->cursor,
                m->cursor*STEP_TICKS+m->audition_tick,v);
            unsigned gain=m->monitor_velocity?(m->monitor_velocity+1)/2:64;
            m->held=master(v*(int)gain);
            sample=(m->previous+m->held)>>1;
            m->previous=m->held;
            m->odd=1;
        }
        *out++=mono(sample);
        --count;
        m->audition_tick+=m->bpm;
        if (is_pcm(m->audition.tone) && !m->audition.gate) {
            if (!m->odd && (m->voice[0].pos>>16)>=pcm_length[m->audition.tone-TONES])
                m->audition_note=0;
        } else if (m->audition_tick>=600000) m->audition_note=0;
    }
    while (count--) *out++=0;
}

uint32_t frame(Machine *m) {
    uint32_t out;
    render(m,&out,1);
    return out;
}

// Physical SH5 front panel. Keep raw matrix identities for KEY TEST and
// translate single edges only, before the shared sequencer handles actions.
#define BUTTON(id) (1ull<<(id))
// Close every page family and return to the stage root. Used by the
// top-row origin keys; the sampler draft is discarded exactly as BACK
// discards it, and a pad page is reset the way the HOME key resets it.
static void close_pages(Machine *m) {
    if (m->sampler.open) {
        sample_render(m->sampler.slot,&m->cuts[m->sampler.slot],0);
        m->sampler.open=0;
    }
    if (m->play.page) instrument_reset(m);
    m->studio=0;
    library.page=0;
    m->home=0;
    m->tone_pick=m->scene_pick=m->route_page=m->motion_page=m->fx_page=0;
    m->wave_page=m->bits=m->flow.page=m->flow.detail=m->flow.linked=m->learn=0;
    m->sound_page=m->scenes.armed=m->notice=0;
}

unsigned panel_origin(const Machine *m,uint64_t k) {
    if (!m->column5 || m->play.page==TEST_VIEW || m->play.audition || library.action ||
        (library.page && library.mode!=LIB_BROWSE) || m->flow.page==TAKE_VIEW ||
        (m->flow.beat && (m->playing || m->flow.add || k==BUTTON(LIST_KEY)))) return 0;
    return k==BUTTON(PREV_TRACK)?1:k==BUTTON(NEXT_TRACK)?2:k==BUTTON(EIWA)?3:
        k==BUTTON(MUTE_TRACK)?4:k==BUTTON(TEMPO_DEC)?5:k==BUTTON(TOOLS_KEY)?6:
        k==BUTTON(LIST_KEY)?7:0;
}

// The seven top-row keys are screen origins (user direction 2026-12-27):
// left to right they follow the workflow — LIBRARY, GRID, VOICE, MOTION,
// SONG, PARTS, LIVE/FX — and jump there from anywhere, playing or not.
// The LIVE/FX key cycles FX -> pad pages -> live root inside its family.
static uint64_t origin_go(Machine *m,unsigned origin,int off) {
    // Pressing the VOICE origin while already in VOICE opens the tone
    // picker, the family's front door; pressing it in the picker returns
    // to VOICE (the close_pages path below).
    if (origin==3 && m->sound_page && !m->motion_page && !m->wave_page &&
        !m->flow.page && !library.page && !m->home && !m->route_page &&
        !m->scene_pick && !m->sampler.open && !m->tone_pick) {
        pick_tone(m,0);
        return 0;
    }
    // The SONG origin arms TAKE at the live root without changing transport.
    if (origin==5 && m->playing && !m->fx_page &&
        !m->play.page && !m->motion_page && !m->sound_page && !m->wave_page &&
        !library.page && !m->home && !m->route_page && !m->tone_pick &&
        !m->scene_pick && !m->sampler.open) {
        flow_key(m,BUTTON(LIST_KEY));
        return 0;
    }
    if (origin==7 && m->playing && !m->motion_page && !m->sound_page &&
        !m->wave_page && !m->flow.page && !library.page && !m->home &&
        !m->route_page && !m->tone_pick && !m->scene_pick && !m->sampler.open) {
        if (m->play.page) { instrument_reset(m); m->fx_page=0; return 0; }
        if (m->fx_page) { m->fx_page=0; return BUTTON(MUTE_TRACK); }
    }
    int playing=m->playing;
    if (playing && (origin==1 || origin==6)) {
        m->notice=STOP_FIRST;
        return 0;
    }
    int song_root=m->song.mode && !m->scene_pick && !m->route_page && !m->motion_page &&
        !m->flow.page && !m->home && !m->fx_page && !m->play.page && !m->bits;
    if (m->flow.beat) beat_key(m,BUTTON(BACK));
    close_pages(m);
    if (!playing) m->song.ended=0;
    switch (origin) {
    case 1:
        // The library is a HOME-attached page: main.c only routes keys
        // to it while home is open, so the origin must open both. It
        // must also be initialised the way the HOME menu initialises
        // it — a fresh scan, or the locked notice while the output is
        // live. Setting .page alone left a stale, un-scanned list in
        // which nothing could be chosen.
        if (off && !playing && !m->midi)
            library=(Library){.page=FILES_VIEW,.action=LIB_SCAN};
        else
            library=(Library){.page=FILES_VIEW,.message=LIB_LOCKED};
        m->home=1;
        break;
    case 2:
        if (!playing) m->song.mode=0;
        else m->studio=1;
        break;
    case 3:
        m->sound_page=1;
        if (playing) m->studio=1;
        else m->song.mode=0;
        break;
    case 4:
        m->motion_page=1;
        m->motion_tab=MOTION_MOD;
        if (playing) m->studio=1;
        break;
    case 5:
        if (!playing) {
            m->song.mode=1;
            if (m->song.length) song_select(m,m->song.pos);
            if (song_root) pick_scene(m,BUTTON(ERASE));
        }
        break;
    case 6:
        if (m->song.length) parts_open(m);
        else m->song.mode=1;
        break;
    case 7: m->fx_page=1; break;
    }
    return 0;
}

uint64_t panel_key(Machine *m,uint64_t k,int off) {
    if (!k || m->play.page==TEST_VIEW) return k;
    if (m->model!=5) {
        if (m->sampler.open) { sample_key(m,k,off); return 0; }
        return k;
    }
    // Tempo is a macro (user direction 2026-12-27): it changes rarely and
    // must never change by accident, so it lives behind SHIFT chords in
    // every context — arrows step 1, G/H step 5.
    if (m->column5 && k==(BUTTON(SHIFT)|BUTTON(UP))) {
        if (m->bpm<200) { m->bpm++; m->changed=1; }
        return 0;
    }
    if (m->column5 && k==(BUTTON(SHIFT)|BUTTON(SPACE_OR_DOWN))) {
        if (m->bpm>50) { m->bpm--; m->changed=1; }
        return 0;
    }
    if (m->column5 && k==(BUTTON(SHIFT)|BUTTON(H))) {
        m->bpm=m->bpm>195?200:m->bpm+5; m->changed=1;
        return 0;
    }
    if (m->column5 && k==(BUTTON(SHIFT)|BUTTON(G))) {
        m->bpm=m->bpm<55?50:m->bpm-5; m->changed=1;
        return 0;
    }
    // Undo is a macro too: SHIFT+BACK delivers the old Rireki (TEMPO_DEC)
    // press to the flow pages, whose undo it drives. Inside the FINE
    // detail the press is rewritten and left to the detail block below.
    if (m->column5 && k==(BUTTON(SHIFT)|BUTTON(BACK))) {
        if (m->flow.detail) k=BUTTON(TEMPO_DEC);
        else if (m->flow.page) { flow_key(m,BUTTON(TEMPO_DEC)); return 0; }
        else {
            if (!m->playing && !m->home && !m->tone_pick && !m->scene_pick &&
                !m->wave_page && !m->sampler.open && !m->play.page && !m->fx_page && !m->route_page)
                undo_edit(m);
            return 0;
        }
    }
    if (k&(k-1)) return k;
    if (m->column5 && k==BUTTON(V) && !m->scene_pick &&
        !(m->playing && !m->studio && !m->play.page && !m->motion_page && !m->route_page)) return 0;
    if (k==BUTTON(TEMPO_INC)) return BUTTON(VOL_UP);
    if (k==BUTTON(MINUS5)) return BUTTON(VOL_DOWN);
    if (k==BUTTON(UNUSED56)) return 0;
    unsigned origin=panel_origin(m,k);
    if (origin) {
        int grid_root=(!m->song.mode || m->studio) && (!m->playing || m->studio) &&
            !m->sound_page && !m->motion_page && !m->wave_page && !m->bits &&
            !m->tone_pick && !m->scene_pick && !m->route_page && !m->home &&
            !m->sampler.open && !m->play.page && !m->flow.page && !m->fx_page;
        if (origin!=2 || !grid_root) return origin_go(m,origin,off);
    }
    if (m->flow.detail) {
        if (k==BUTTON(BACK) || k==BUTTON(B_OR_M)) {
            m->motion_page=m->flow.detail=m->learn=0;
            m->flow.page=DRAW_VIEW; m->flow.old=16; m->flow.drag=0;
        } else if (k==BUTTON(SPACE5) && m->flow.beat) edit(m,1u<<V);
        else if (k==BUTTON(ENTER) || k==BUTTON(TEMPO_DEC)) {
            m->flow.page=DRAW_VIEW; m->motion_page=0;
            flow_key(m,BUTTON(TEMPO_DEC));
            m->motion_page=1; m->flow.page=0;
        } else if (k==BUTTON(LEFT) || k==BUTTON(RIGHT) || k==BUTTON(A) ||
                   k==BUTTON(ERASE) || k==BUTTON(SHIFT) || k==BUTTON(UP) ||
                   (k&(BUTTON(Z)|BUTTON(X)|BUTTON(C)|BUTTON(D)|BUTTON(E)|BUTTON(R)|
                   BUTTON(G)|BUTTON(H)|BUTTON(I)|BUTTON(Y)|BUTTON(J)|BUTTON(L))))
            motion_key(m,k);
        return 0;
    }
    if (m->wave_page) {
        if (k==BUTTON(SPACE5) && m->playing) { m->wave_page=0; return BUTTON(V); }
        return wave_key(m,k);
    }
    if (flow_key(m,k)) return 0;
    if (m->sampler.open) { sample_key(m,k,off); return 0; }
    if (m->column5 && !m->playing && !m->play.page && !m->home && !m->song.mode &&
        !m->motion_page && !m->route_page &&
        ((m->tone_pick==2 && m->tone_target==TONE_CURRENT) || (!m->tone_pick && m->sound_page)) &&
        k==BUTTON(B_OR_M)) {
        unsigned tone=m->tone_pick?m->tone_choice:patch_at(current(m),m->cursor)->tone;
        sample_open(m,is_pcm(tone)?tone-TONES:0);
        return 0;
    }
    if (k==BUTTON(TOOLS_KEY) && !m->column5) k=BUTTON(HOME_KEY);
    if (m->studio==PREP) {
        Track *tr=&m->tracks[m->track];
        Pattern *dst=&m->bank[m->track][tr->slot^1];
        m->notice=NORMAL;
        if (k==BUTTON(FLIP) || k==BUTTON(BACK) || k==BUTTON(HOME_KEY)) {
            if (k==BUTTON(FLIP)) tr->next=tr->slot^1;
            m->studio=0;
            return 0;
        }
        if (k==BUTTON(SPACE5)) return BUTTON(V);
        if (k==BUTTON(S_OR_O)) {
            if (!available(m,tr->slot^1)) m->notice=SIDE_BUSY;
            else {
                snapshot(&m->undo,m,m->track);
                *dst=*current(m);
                m->changed=m->history=1;
                m->notice=COPY_OK;
            }
        }
        if (k==BUTTON(ENTER)) return dst->note[m->cursor]?BUTTON(D):BUTTON(C);
        if (k==BUTTON(ERASE)) return BUTTON(D);
        if (k==BUTTON(LEFT)) return BUTTON(Z);
        if (k==BUTTON(RIGHT)) return BUTTON(X);
        if (k==BUTTON(UP) || k==BUTTON(SPACE_OR_DOWN))
            m->cursor=(m->cursor+(k==BUTTON(UP)?12:4))&15;
        if (k==BUTTON(E) || k==BUTTON(R) || k==BUTTON(Y) || k==BUTTON(A) ||
            k==BUTTON(I) || k==BUTTON(J) || k==BUTTON(L)) return k;
        return 0;
    }
    if (k==BUTTON(LIST_KEY) && !m->column5) {
        if (m->playing || m->play.page || m->bits || m->route_page || m->motion_page) return 0;
        m->home=0;
        return BUTTON(ERASE);
    }
    if (k==BUTTON(SPACE5)) {
        if (m->column5 && m->playing && m->studio && m->tone_pick) return BUTTON(V);
        if (m->home || m->tone_pick || m->scene_pick || m->route_page) return 0;
        if (m->column5 && m->playing && !m->studio && !m->play.page && !m->motion_page) return k;
        return BUTTON(V);
    }
    if (k==BUTTON(EIWA) && !m->column5) {
        if (m->play.page || m->home || m->tone_pick || m->scene_pick || m->route_page || m->motion_page) return 0;
        return m->playing?BUTTON(LISTEN):BUTTON(SYMBOL);
    }
    if (k==BUTTON(L) && m->column5 && m->playing && !m->studio && !m->play.page &&
        !m->fx_page && !m->motion_page && !m->route_page && !m->song.mode) {
        // Do not let a queued scene or flip move the target under the cursor.
        Track *tr=&m->tracks[m->track];
        if (tr->next!=tr->slot || m->scenes.pending) m->notice=WAIT_BAR;
        else {
            m->studio=PREP;
            m->scenes.armed=m->sound_page=m->notice=0;
        }
        return 0;
    }
    if (m->home) {
        if (m->column5 && k==BUTTON(C)) { library_new_from_home(); return 0; }
        if (k==BUTTON(UP) || k==BUTTON(SPACE_OR_DOWN)) {
            unsigned n=10;
            m->home=1+(m->home+(k==BUTTON(UP)?n-2:0))%n;
            return 0;
        }
        unsigned item=m->home;
        m->home=0;
        if (k==BUTTON(ERASE)) return BUTTON(ERASE);
        if (k!=BUTTON(ENTER)) return 0;
        // Fixed menu (M9): each row keeps its destination in both modes;
        // a row belonging to the other mode is inert here.
        switch (item) {
            case 2: return m->song.mode?0:BUTTON(ERASE);        // TONES
            case 3: return m->song.mode?BUTTON(ERASE):0;        // SCENES
            case 6: return m->song.mode?0:BUTTON(SPACE_OR_DOWN); // MOTION
            case 7: return m->song.mode?BUTTON(LISTEN):0;       // ROW MUTE
        }
        const unsigned actions[]={ENTER,0,0,P,SYMBOL,0,0,TEMPO_DEC,TEMPO_INC,T_OR_U};
        return BUTTON(actions[item-1]);
    }
    if (k==BUTTON(HOME_KEY)) {
        if (m->play.page) {
            if (m->play.audition) return BUTTON(BACK);
            instrument_reset(m);
        }
        if (m->motion_page) motion_key(m,BUTTON(BACK));
        m->scene_pick=m->tone_pick=m->route_page=m->bits=m->sound_page=0;
        m->fx_page=m->studio=m->scenes.armed=m->wave_page=0;
        if (!m->playing) m->home=1;
        return 0;
    }
    if (m->play.page) {
        if (m->play.page==TOUCH_VIEW) {
            if (k==BUTTON(UP)) return BUTTON(X);
            if (k==BUTTON(SPACE_OR_DOWN)) return BUTTON(Z);
        }
        return k;
    }
    if (m->motion_page && k==BUTTON(B_OR_M)) return BUTTON(SPACE_OR_DOWN);
    if (m->scene_pick || m->tone_pick || m->route_page || m->motion_page || m->fx_page) return k;
    if (m->column5 && m->playing && !m->studio) {
        if (k==BUTTON(UP) || k==BUTTON(SPACE_OR_DOWN)) {
            m->track=(m->track+(k==BUTTON(UP)?7:1))&7;
            return 0;
        }
        if (k==BUTTON(TEMPO_DEC)) return 0;
        return k;
    }
    if (m->column5 && (k==BUTTON(P) || k==BUTTON(N)) &&
        !(k==BUTTON(P) && m->sound_page && !m->playing)) return 0;
    if (m->column5 && k==BUTTON(SYMBOL) && !m->playing && !m->song.mode) return BUTTON(LISTEN);
    if (m->playing && !m->studio) {
        if (k==BUTTON(UP)) return BUTTON(TEMPO_INC);
        return k;
    }
    if (!m->playing && !m->column5 && k==BUTTON(KEY_S)) return BUTTON(ENTER);
    if (!m->playing && k==BUTTON(TEMPO_DEC)) {
        m->bits=m->sound_page=0;
        return BUTTON(BACK);
    }
    if (!m->playing && k==BUTTON(BACK) && !m->bits && !m->sound_page)
        return m->song.mode && !m->column5?BUTTON(SYMBOL):0;
    if (!m->playing && k==BUTTON(LISTEN) && (m->song.mode || (off && m->routing.route[m->track]!=EXTERNAL)))
        return BUTTON(P);
    if (m->song.mode && !m->studio) {
        if (m->bits) {
            if (k==BUTTON(LEFT)) return BUTTON(Z);
            if (k==BUTTON(RIGHT)) return BUTTON(X);
            if (k==BUTTON(ENTER)) return BUTTON(C);
            if (k==BUTTON(SPACE_OR_DOWN)) return BUTTON(SHIFT);
            if (k==BUTTON(ERASE)) return 0;
        } else {
            if (k==BUTTON(UP)) return BUTTON(LEFT);
            if (k==BUTTON(SPACE_OR_DOWN)) return BUTTON(RIGHT);
            if (k==BUTTON(LEFT)) return BUTTON(E);
            if (k==BUTTON(RIGHT)) return BUTTON(R);
            if (k==BUTTON(ENTER)) return BUTTON(UP);
            if (k==BUTTON(ERASE)) return BUTTON(D);
        }
        return k;
    }
    if (k==BUTTON(KEY_T) && grid_touchable(m)) {
        tone_open(m,current(m)->note[m->cursor]?TONE_STEP:TONE_MAIN);
        return 0;
    }
    if (k==BUTTON(KEY_T)) return BUTTON(ERASE);
    if (k==BUTTON(KEY_F)) return BUTTON(SHIFT);
    if (k==BUTTON(KEY_B)) return BUTTON(FLIP);
    if (k==BUTTON(B_OR_M)) return BUTTON(SPACE_OR_DOWN);
    if (k==BUTTON(S_OR_O)) return BUTTON(UP);
    if (m->playing && m->studio==1 && k==BUTTON(BACK)) {
        m->studio=m->sound_page=0;
        return 0;
    }
    if (m->sound_page) {
        if (k==BUTTON(ENTER)) {
            if (patch_at(current(m),m->cursor)->tone!=WTAB) return BUTTON(SHIFT);
            edit(m,1u<<ENTER);
            return 0;
        }
        if (k==BUTTON(BACK)) {
            if (m->playing) m->studio=0;
            m->sound_page=0;
            return 0;
        }
        return k;
    }
    if (k==BUTTON(UP) || k==BUTTON(SPACE_OR_DOWN)) {
        m->cursor=(m->cursor+(k==BUTTON(UP)?12:4))&15;
        return 0;
    }
    if (k==BUTTON(LEFT)) return BUTTON(Z);
    if (k==BUTTON(RIGHT)) return BUTTON(X);
    if (k==BUTTON(Z)) return BUTTON(LEFT);
    if (k==BUTTON(X)) return BUTTON(RIGHT);
    if (k==BUTTON(ENTER)) return current(m)->note[m->cursor]?BUTTON(D):BUTTON(C);
    if (k==BUTTON(ERASE)) return BUTTON(D);
    return k;
}
#include "library.inc"
#undef BUTTON
