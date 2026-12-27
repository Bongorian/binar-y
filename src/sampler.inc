// A draft owns no playback state. Only explicit audition and commit rebuild
// the PCM cache. Cancel restores that cache from the last accepted recipe.
NamedTake named_takes[TAKE_SLOTS];
static char title_char(uint64_t key);

static void point_set(SampleCut *p,unsigned i,unsigned value) {
    unsigned shift=(i&1)*4;
    p->points[i/2]=(p->points[i/2]&~(15u<<shift))|(value<<shift);
}
void sample_open(Machine *m,unsigned slot) {
    if (m->playing || slot>=PCM_COUNT) return;
    m->tone_pick=m->home=m->audition_note=0;
    m->sampler=(SampleEditor){.open=1,.slot=slot,.draft=m->cuts[slot]};
    if (m->cuts[slot].flags&DRAW_CUT) m->sampler.field=CUT_DRAW;
}
static void draw_toggle(SampleEditor *s) {
    SampleCut *p=&s->draft;
    if (!(p->flags&HAS_POINTS)) {
        for (int j=0;j<32;j++) point_set(p,j,j<16?j:31-j);
        p->flags|=HAS_POINTS;
    }
    p->flags^=DRAW_CUT;
    s->field=(p->flags&DRAW_CUT)?CUT_DRAW:CUT_START;
    p->start=p->end=0;
}
static void trim(SampleEditor *s,int value) {
    SampleCut *p=&s->draft;
    int n=cut_length(s),end=p->end && p->end<n?p->end:n;
    if (!end) return;
    if (p->start>=end) p->start=0;
    if (s->field==CUT_START) p->start=value<0?0:value>=end?end-1:value;
    else p->end=value>=n?0:value<=p->start?p->start+1:value;
}
static unsigned clip_param(int v,int lo,int hi) { return v<lo?lo:v>hi?hi:v; }
static void set_param(SampleEditor *s,int value) {
    if (s->field<=CUT_END) trim(s,value);
    else if (s->field==CUT_IN) s->draft.attack=clip_param(value,0,127);
    else if (s->field==CUT_OUT) s->draft.release=clip_param(value,0,127);
    else if (s->field==CUT_GAIN) s->draft.gain=clip_param(value,1,200);
}
static unsigned param_value(const SampleEditor *s) {
    SampleCut p=s->draft;
    unsigned values[]={p.start,p.end?p.end:cut_length(s),p.attack,p.release,p.gain?p.gain:100,0,0};
    return values[s->field];
}
static void sample_record(SampleEditor *s) {
    s->message=CUT_RECORD;
    s->drag=0;
}
int sample_can_save(const SampleEditor *s) {
    return !(s->draft.flags&DRAW_CUT) && (s->take ||
        ((s->draft.flags&MIC_CUT) && (mic_slots&(1u<<s->slot))));
}
void sample_accept_take(SampleEditor *s) {
    if (!s->take) return;
    __builtin_memcpy(mic_pcm[s->slot],take_pcm,sizeof take_pcm);
    mic_name[s->slot][0]=0;
    mic_slots|=1u<<s->slot;
    s->draft.flags|=MIC_CUT;
    s->take=0;
}
void sample_use_archive(Machine *m,unsigned slot) {
    m->cuts[slot]=(SampleCut){.flags=MIC_CUT};
    sample_render(slot,&m->cuts[slot],0);
    *patch_at(current(m),m->cursor)=(Patch){.tone=TONES+slot,.octave=1};
    m->home=m->song.mode=m->bits=m->history=0;
    m->changed=m->sound_page=1;
    m->field=OCTAVE;
}
void sample_name_ready(SampleEditor *s) {
    unsigned i=0;
    while (i<TAKE_SLOTS && (!named_takes[i].ready || named_takes[i].name[0])) ++i;
    s->archive=i<TAKE_SLOTS?i:0;
    s->typed=0;
    __builtin_memcpy(s->name,"TAKE 00",8);
    s->name[5]='0'+(s->archive+1)/10;
    s->name[6]='0'+(s->archive+1)%10;
    s->message=CUT_NAME;
}

static void sample_name_key(SampleEditor *s,uint64_t k) {
    if (k==(1ull<<BACK)) {
        s->message=s->message==CUT_CONFIRM?CUT_NAME:s->take?CUT_TAKEN:CUT_IDLE;
        return;
    }
    if (s->message==CUT_CONFIRM) {
        if (k==(1ull<<ENTER)) s->message=CUT_SAVE;
        return;
    }
    if (k==(1ull<<UP) || k==(1ull<<SPACE_OR_DOWN)) {
        s->archive=(s->archive+(k==(1ull<<UP)?TAKE_SLOTS-1:1))%TAKE_SLOTS;
        if (!s->typed) {
            s->name[5]='0'+(s->archive+1)/10;
            s->name[6]='0'+(s->archive+1)%10;
        }
        return;
    }
    unsigned n=0;
    while (n<8 && s->name[n]) ++n;
    if (k==(1ull<<ENTER)) {
        while (n && s->name[n-1]==' ') s->name[--n]=0;
        if (n && named_takes[s->archive].ready) s->message=CUT_CONFIRM;
    } else if (k==(1ull<<ERASE)) {
        if (n) s->name[n-1]=0;
        s->typed=1;
    } else {
        char c=title_char(k);
        if (!c) return;
        if (!s->typed) { n=0; __builtin_memset(s->name,0,sizeof s->name); s->typed=1; }
        if (n<8 && (n || c!=' ')) { s->name[n++]=c; s->name[n]=0; }
    }
}
static int sample_switch_source(SampleEditor *s) {
    if (s->take || (s->draft.flags&DRAW_CUT) ||
        (!(s->draft.flags&MIC_CUT) && !(mic_slots&(1u<<s->slot)))) return 0;
    s->draft.flags^=MIC_CUT;
    s->draft.start=s->draft.end=0;
    return 1;
}

void sample_key(Machine *m,uint64_t k,int off) {
    SampleEditor *s=&m->sampler;
    unsigned i=s->slot;
    SampleCut *p=&s->draft;
    if (!s->open || m->playing || s->message==CUT_RECORD || s->message==CUT_SAVE || s->message==CUT_INDEX) return;
    if (s->message==CUT_NAME || s->message==CUT_CONFIRM) { sample_name_key(s,k); return; }
    if (k==(1ull<<P)) { m->audition_note=0; sample_record(s); return; }
    if (k==(1ull<<X) && sample_can_save(s)) {
        m->audition_note=s->drag=0;
        s->message=CUT_INDEX;
        return;
    }
    m->audition_note=0;
    ++s->revision;
    s->message=0;
    if (k==(1ull<<BACK)) {
        sample_render(i,&m->cuts[i],0);
        s->open=0;
    } else if (k==(1ull<<I)) sample_switch_source(s);
    else if (k==(1ull<<SYMBOL) || k==(1ull<<ENTER)) {
        if (k==(1ull<<SYMBOL) && off) { s->message=CUT_HP; return; }
        sample_render(i,p,s->take);
        if (!pcm_length[i]) { s->message=CUT_EMPTY; return; }
        if (k==(1ull<<ENTER)) {
            sample_accept_take(s);
            m->cuts[i]=*p;
            m->history=0;
            m->changed=1;
            set_tone(patch_at(current(m),m->cursor),TONES+i);
            s->open=0;
        } else {
            reset_audio(m);
            m->audition=(Patch){TONES+i,1,0,0,0,0,0,0};
            m->audition_note=1;
            m->audition_tick=0;
        }
    } else if (k==(1ull<<SHIFT)) draw_toggle(s);
    else if (k==(1ull<<R)) p->flags^=REVERSE_CUT;
    else if (k==(1ull<<ERASE)) { *p=(SampleCut){0}; s->field=0; }
    else if (k==(1ull<<UP) || k==(1ull<<SPACE_OR_DOWN))
        s->field=(s->field+(k==(1ull<<UP)?4:1))%5;
    else if (k==(1ull<<LEFT) || k==(1ull<<RIGHT)) {
        int v=param_value(s);
        set_param(s,v+(k==(1ull<<LEFT)?-1:1));
    } else if ((p->flags&DRAW_CUT) && (k==(1ull<<Z) || k==(1ull<<X) || k==(1ull<<C))) {
        SampleCut old=*p;
        for (unsigned j=0;j<32;j++) {
            unsigned a=sample_point(&old,j);
            unsigned value=k==(1ull<<Z)?15-a:k==(1ull<<X)?sample_point(&old,2*j):
                (sample_point(&old,j+31)+2*a+sample_point(&old,j+1)+2)/4;
            point_set(p,j,value);
        }
        s->field=CUT_DRAW;
    }
}
int sample_touch(Machine *m,unsigned x,unsigned y,int edge) {
    SampleEditor *s=&m->sampler;
    SampleCut *p=&s->draft;
    if (s->message==CUT_RECORD || s->message==CUT_SAVE || s->message==CUT_INDEX) return 0;
    if (s->message==CUT_NAME || s->message==CUT_CONFIRM) {
        if (edge && x>=689 && y>=437 && y<465) { sample_name_key(s,1ull<<BACK); return 1; }
        return 0;
    }
    if (edge && x>=SAMPLE_REC_X && x<SAMPLE_REC_X+SAMPLE_REC_W &&
        y>=SAMPLE_REC_Y && y<SAMPLE_REC_Y+SAMPLE_REC_H) {
        m->audition_note=0;
        sample_record(s);
        return 1;
    }
    if (edge && x>=SAMPLE_SAVE_X && x<830 && y>=SAMPLE_SAVE_Y-10 && y<SAMPLE_SAVE_Y+11 && sample_can_save(s)) {
        m->audition_note=s->drag=0;
        s->message=CUT_INDEX;
        return 1;
    }
    if (edge) {
        s->drag=0;
        if (y>=326 && y<399 && x>=27 && x<827) s->field=(x-27)/160;
        else if (y>=SAMPLE_REC_Y && y<SAMPLE_REC_Y+SAMPLE_REC_H) {
            if (x>=SAMPLE_DRAW_X && x<SAMPLE_DRAW_X+SAMPLE_DRAW_W) draw_toggle(s);
            else if (x>=SAMPLE_REV_X && x<SAMPLE_REV_X+SAMPLE_REV_W) p->flags^=REVERSE_CUT;
            else if (x>=SAMPLE_SRC_X && x<SAMPLE_SRC_X+SAMPLE_SRC_W) {
                if (!sample_switch_source(s)) return 0;
            }
            else return 0;
        } else if (y>=122 && y<317 && x>=27 && x<827) s->drag=1;
        else return 0;
        s->message=CUT_IDLE;
    }
    if (!edge && !s->drag) return 0;
    ++s->revision;
    m->audition_note=0;
    if (!s->drag) return 1;
    unsigned pos=clip_param((int)x-27,0,799);
    if (s->field==CUT_DRAW) {
        int cell=pos/25,val=clip_param((315-(int)y)*16/194,0,15);
        int from=edge?cell:(int)s->last;
        int first=sample_point(p,from),step=cell<from?-1:1;
        for (int j=from+step;j!=cell && from!=cell;j+=step)
            point_set(p,j,first+(val-first)*(j-from)/(cell-from));
        point_set(p,cell,val);
        s->last=cell;
    } else {
        unsigned top=s->field<2?cut_length(s):s->field==CUT_GAIN?200:127;
        set_param(s,(pos*top+399)/799);
    }
    return 1;
}
