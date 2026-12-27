// Shared by the ARM sequencer and the host renderer. No heap or second synth.
Touch touch;
static int16_t memory[32768];
static struct {
    unsigned wr, valid, phase, span, base, kind, gain, counter, speed, osc;
    int lp,bp,held;
} live;

static int target_track(const Surface *s,unsigned t) { return s->all || t==s->focus; }

static void select_variant(Machine *m,unsigned t,Playhead *h) {
    Surface *s=&m->play;
    unsigned v=0,i=h->next;
    h->blend=0;
    if (s->page==TOUCH_VIEW && s->active && s->mode==MORPH && target_track(s,t)) {
        // Bit-reversed order spreads each added cell across the bar.
        static const uint8_t rank[]={15,7,11,3,13,5,9,1,14,6,10,2,12,4,8,0};
        unsigned b=(s->x+8)>>4;
        unsigned j=(i+((s->y*13)>>8)*5)&15;
        unsigned side=rank[j]<b;
        if (s->y && ((73*i+29*t+11)&255)<s->y/2) side^=1;
        v=side^(h->slot&1);
        h->blend=b+1;
    } else if (t==s->focus && (s->audition || s->page==BIT_VIEW)) v=2;
    if (v!=h->variant) h->hold=0;
    h->variant=v;
}

static void color_patch(Machine *m,unsigned t,Pattern *p,const Playhead *h,Patch *patch) {
    Surface *s=&m->play;
    unsigned i=h->source;
    if (h->blend) {
        unsigned b=h->blend-1;
        Patch a=*patch_at(&m->bank[t][h->slot&6],i);
        Patch z=*patch_at(&m->bank[t][h->slot|1],i);
        patch->drive=(a.drive*(16-b)+z.drive*b+8)>>4;
        patch->crush=(a.crush*(16-b)+z.crush*b+8)>>4;
        if (patch->crush>max_crush(patch->tone)) patch->crush=max_crush(patch->tone);
    }
    unsigned d=p->motion.dual[h->index];
    if (s->page==TOUCH_VIEW && s->active && s->mode==DUAL_PAD && target_track(s,t))
        { d=s->x>>4; patch->drive+=((15-patch->drive)*s->y+128)>>8; }
    m->voice[t].color=d;
    m->voice[t].backwards=is_pcm(patch->tone) && d>=8;
    // A patch COLOR seeds the voice colour only when no DUAL/performance
    // colour is active; it never engages reverse playback or the drive /
    // crush morph above, which stay performance-only.
    if (!d && patch->color) m->voice[t].color=patch->color;
    if (!d) return;
    unsigned tone=patch->tone;
    patch->drive+=((15-patch->drive)*d+7)/15;
    patch->crush=(patch->crush*(15-d)+(tone>=TONES?max_crush(tone):tone==HAT?1:5)*d+7)/15;
    if (is_pcm(tone)) {
        if (d>=8) patch->octave=patch->octave?patch->octave-1:1;
    } else if (tone==KICK || tone==SUB || tone==REES) {
        if (d>=9 && patch->octave) --patch->octave;
    } else if (d>=10 && patch->octave<2) ++patch->octave;
}

static unsigned bits_of(const Pattern *p) {
    unsigned v=0;
    for (unsigned i=0;i<16;++i) if (p->note[i]) v|=1u<<i;
    return v;
}
static void write_bits(Machine *m,unsigned mask) {
    Surface *s=&m->play;
    Pattern *a=current(m),*b=&m->bank[m->track][m->tracks[m->track].slot^1];
    s->mask=mask;
    for (unsigned i=0;i<16;++i)
        s->draft.note[i]=mask&(1u<<i)?(a->note[i]?a->note[i]:b->note[i]?b->note[i]:1):0;
}

static void operate(Machine *m) {
    Surface *s=&m->play;
    unsigned a=s->mask,b=bits_of(&m->bank[m->track][m->tracks[m->track].slot^1]),r=0;
    switch (s->op) {
    case 0: a=~a; break;
    case 1: a^=b; break;
    case 2: a&=b; break;
    case 3: a|=b; break;
    case 4: a>>=1; break;
    case 5: a<<=1; break;
    case 6: a=(a>>1)|(a<<15); break;
    case 7: a=(a<<1)|(a>>15); break;
    case 8:
        for (unsigned i=0;i<16;++i) r|=((a>>i)&1)<<(15-i);
        a=r;
        break;
    default:
        ++s->seed;
        for (unsigned i=0;i<1+s->op-9u;++i) a^=1u<<((s->seed*13+i*7)&15);
    }
    write_bits(m,a);
}

static void ghost(Machine *m) {
    Surface *s=&m->play;
    Pattern *p=&s->draft;
    *p=*current(m);
    unsigned n=steps_in(p->motion.rhythm.length),last=1;
    for (unsigned i=0;i<n;++i) {
        unsigned r=((i+5)*137+(s->seed+1)*79+i*s->seed*11)&255;
        if (p->note[i]) last=p->note[i];
        switch (s->op) {
        case 0: if (r<100) p->note[i]=0; break;
        case 1:
            if (!p->note[i] && r<110) { p->note[i]=last; p->motion.lane[0][i]=45; }
            break;
        case 2:
            p->motion.time[i]=(p->motion.time[i]&96)|((i && r<128?-4:4)&31);
            break;
        case 3:
            if (i+4>=n) { p->note[i]=last; p->motion.rhythm.step[i].extra=1+(r%3); }
            break;
        case 4:
            if (r<132) {
                Patch v=*patch_at(p,i);
                v.drive=15-v.drive;
                if (v.tone<TONES) v.tone=(v.tone+1+r%5)%TONES;
                p->stored[i]=v; p->locks|=1u<<i;
            }
            break;
        case 5:
            p->motion.dual[i]=8+(r&7);
            p->motion.rhythm.step[i]=(Trigger){r%46,ALWAYS,r%8};
            if (r<125) p->note[i]=last;
        }
    }
    s->mask=bits_of(p);
    p->locks&=s->mask;
}

void instrument_reset(Machine *m) {
    for (unsigned t=0;t<TRACKS;++t) {
        m->head[t].variant=m->head[t].blend=0;
    }
    m->play=(Surface){0};
    live.wr=live.valid=live.gain=live.kind=live.phase=live.counter=0;
    live.lp=live.bp=live.held=0;
}

static void open_page(Machine *m,unsigned page) {
    instrument_reset(m);
    Surface *s=&m->play;
    s->page=page;
    s->focus=m->track;
    s->draft=*current(m);
    s->mask=bits_of(&s->draft);
    if (page==GHOST_VIEW) ghost(m);
}

static int pad_index(const Machine *m,uint64_t key) {
    for (unsigned i=0;i<16;++i)
        if (key==1ull<<pads[layout(m)].code[i/8][i%8]) return i;
    return -1;
}

static void commit_draft(Machine *m) {
    Surface *s=&m->play;
    snapshot(&m->undo,m,m->track);
    m->history=m->changed=1;
    unsigned dst=m->tracks[m->track].slot^(s->page==GHOST_VIEW);
    s->draft.locks&=bits_of(&s->draft);
    m->bank[m->track][dst]=s->draft;
    m->tracks[m->track].slot=m->tracks[m->track].next=dst;
    instrument_reset(m);
}

int instrument_key(Machine *m,uint64_t k,int off) {
    Surface *s=&m->play;
    if (s->page==TEST_VIEW) {
        if (k==1u<<BACK) { touch.phase=0; instrument_reset(m); }
        else if (k==1u<<ENTER) { touch.error=0; touch.phase=1; }
        else if (k==1ull<<ERASE) {
            touch.phase=touch.error=0;
            m->device.calibrated=0;
            m->changed=1;
        }
        else if (k==1u<<X) { m->device.unit^=1; m->changed=1; }
        return 1;
    }
    if (!s->page) {
        if (k!=1u<<MUTE_TRACK || m->fx_page || m->studio || m->tone_pick ||
            m->scene_pick || m->motion_page || m->route_page || (!m->playing && m->song.mode))
            return m->column5 && k==1u<<MUTE_TRACK;
        open_page(m,m->playing?TOUCH_VIEW:BIT_VIEW);
        return 1;
    }
    if (m->column5 && s->audition && k==1u<<V) {
        edit(m,1u<<V);
        s->audition=0;
        return 1; // Keep the draft available for ENTER or BACK.
    }
    if (k==1u<<V && !m->playing) {
        if (!off) { s->audition=1; edit(m,1u<<V); }
        return 1;
    }
    if (k==1u<<V || (k==1u<<SYMBOL && m->playing)) {
        instrument_reset(m);
        // SPACE has already been translated to the transport action.
        // Feeding it back to the live pad decoder would launch scene 4.
        if (m->column5 && k==1u<<V) { edit(m,1u<<V); return 1; }
        return 0;
    }
    if (s->audition) {
        if (k==1u<<LISTEN || k==1u<<BACK) { edit(m,1u<<V); s->audition=0; }
        return 1;
    }
    if (k==1u<<BACK) { instrument_reset(m); return 1; }
    if (k==1u<<MUTE_TRACK) {
        // Never cycle into TEST_VIEW: it is a diagnostic page, reachable
        // only from the PERF menu. Wrap DUAL back to BIT on both paths.
        open_page(m,s->page==DUAL_VIEW?BIT_VIEW:
                  m->playing && s->page==BIT_VIEW?TOUCH_VIEW:s->page+1);
        return 1;
    }
    int i=pad_index(m,k);
    int dir=k==1u<<LEFT?-1:k==1u<<RIGHT?1:0;
    if (s->page==TOUCH_VIEW) {
        if (i>=0 && i<8) { s->focus=i; s->all=0; }
        else if (i>=8 || k==1u<<SHIFT) {
            s->mode=i>=8?i-8:DUAL_PAD;
            s->active=s->hold=0;
        } else if (k==1u<<ENTER) { s->hold^=1; if (!s->hold) s->active=0; }
        else if (k==1u<<C) s->all^=1;
        else if (dir || k==1u<<Z || k==1u<<X) {
            if (dir) s->x=bound(s->x+dir*16,0,255);
            else s->y=bound(s->y+(k==1u<<Z?-16:16),0,255);
            s->hold=s->active=1;
        } else if (k==1ull<<ERASE) s->hold=s->active=0;
    } else if (s->page==ALTER_VIEW) {
        if (i>=0 && i<12) { s->pad=i+1; s->finger=0; }
        if (k==1ull<<ERASE) s->finger=s->pad=0;
    } else if (k==1u<<LISTEN && !m->playing && !off) {
        s->audition=1;
        edit(m,1u<<V);
    } else if (k==1u<<ENTER && !m->playing) commit_draft(m);
    else if (s->page==BIT_VIEW) {
        if (dir) s->op=(s->op+25+dir)%25;
        if (i>=0) write_bits(m,s->mask^(1u<<i));
        if (k==1u<<C) operate(m);
        if (k==1ull<<ERASE) write_bits(m,bits_of(current(m)));
    } else if (s->page==GHOST_VIEW) {
        if (dir) s->op=(s->op+dir+6)%6;
        if (k==1u<<C) ++s->seed;
        if (k==1ull<<ERASE) { s->op=0; s->seed=0; } // DEL RESET, as guided.
        ghost(m);
    } else if (s->page==DUAL_VIEW) {
        if (i>=0) s->op=i;
        unsigned d=s->draft.motion.dual[s->op];
        if (dir) s->draft.motion.dual[s->op]=bound((int)d+dir,0,15);
        if (k==1u<<C) for (int j=0;j<16;++j) s->draft.motion.dual[j]=d;
        if (k==1ull<<ERASE) s->draft.motion.dual[s->op]=0;
    }
    return 1;
}

void instrument_release(Machine *m,uint64_t held) {
    Surface *s=&m->play;
    if (!s->finger && s->pad && !(held & (1ull<<pads[layout(m)].code[(s->pad-1)/8][(s->pad-1)%8]))) s->pad=0;
}

int instrument_touch(Machine *m,unsigned x,unsigned y,int down) {
    Surface *s=&m->play;
    if (s->page==TOUCH_VIEW) {
        if (!down) { if (!s->hold) s->active=0; }
        else { s->active=1; s->x=x; s->y=y; }
    } else if (s->page==ALTER_VIEW) {
        if (down) {
            unsigned k=1+(x>>6)+4*(((255-y)*3)>>8);
            if (s->finger && s->pad==k) return 0;
            s->finger=1; s->pad=k;
        }
        else if (s->finger) s->finger=s->pad=0;
    } else if (s->page==DUAL_VIEW && down && !s->audition) {
        if (s->op==x>>4 && s->draft.motion.dual[s->op]==y>>4) return 0;
        s->op=x>>4;
        s->draft.motion.dual[s->op]=y>>4;
    } else if (s->page==BIT_VIEW && down) {
        unsigned bit=1u<<(x>>4);
        if (!!(s->mask&bit)==(y>=128)) return 0;
        write_bits(m,y>=128?s->mask|bit:s->mask&~bit);
    } else if (s->page==GHOST_VIEW && down) {
        // Same geometry as BIT: lower half sets the step, upper clears it.
        // Edits land on the draft and persist until the next ghost key op.
        unsigned i=x>>4;
        if (i<16 && !!(s->mask&(1u<<i))!=(y>=128)) {
            Pattern *p=&s->draft;
            p->note[i]=y>=128?(p->note[i]?p->note[i]:1):0;
            s->mask=bits_of(p);
            p->locks&=s->mask;
        }
    }
    return 1;
}

// 64 KiB mono history. Playback head can move freely while the sequencer and
// outgoing MIDI continue at the original tempo. Per-block setup, fixed point.
static int history_at(unsigned pos) { return memory[pos&32767]; }
void instrument_audio(Machine *m,uint32_t *data,unsigned n) {
    Surface *s=&m->play;
    if (s->page!=ALTER_VIEW && s->page!=TOUCH_VIEW) return;
    unsigned id=s->page==ALTER_VIEW?s->pad:s->active?13+s->mode:0;
    if (id==12 || id==13 || id==21) id=0;
    unsigned x=s->x,y=s->y;
    if (id!=live.kind && id) {
        live.phase=live.counter=live.gain=0;
        live.speed=65536;
        live.lp=live.bp=0;
        live.kind=id;
        live.base=live.wr;
        live.span=live.valid;
        unsigned size=0;
        if (id<=4) size=(2646000u/m->bpm)>>(id-1);
        else if (id==7 || id==10 || id==11) size=16384;
        else if (id==8) size=1536;
        else if (id==9) size=32768;
        if (size && live.span>size) live.span=size;
    }
    if (id && !live.span && (id<=4 || (id>=7 && id<=11) || id==17)) {
        live.kind=id=0;
    }
    if (id==17 && live.valid) {
        unsigned span=32768u>>(y>>5);
        if (span>live.valid) span=live.valid;
        live.span=span;
        live.base=live.wr-(((live.valid-span)*x)>>8);
    }
    unsigned effect=live.kind;
    unsigned delay=512+60*x,cycle=256u<<(x>>5);
    for (unsigned j=0;j<n;++j) {
        int dry=(int16_t)data[j],v=dry,save=dry;
        unsigned pos=live.wr;
        if (id && live.gain<64) ++live.gain;
        if (!id && live.gain) --live.gain;
        if (live.gain) {
            if (effect==14) {
                int f=2+(x>>1);
                int hp=dry-live.lp-((live.bp*(int)(300-y))>>8);
                live.bp=bound(live.bp+((hp*f)>>8),-4096,4096);
                v=live.lp=bound(live.lp+((live.bp*f)>>8),-4096,4096);
            } else if (effect==6 || effect==15) {
                if (!live.counter) {
                    unsigned bits=effect==6?6:1+(x>>5);
                    live.held=dry&~((1u<<bits)-1);
                    live.counter=effect==6?12:1+(y>>2);
                }
                --live.counter;
                v=live.held;
            } else if (effect==16 || effect==20) {
                int wet=live.valid>=delay?history_at(pos-delay):0;
                if (effect==20) {
                    int far=live.valid>=delay*2?history_at(pos-delay*2):0;
                    wet=(wet+far)/2;
                    v=dry+((wet*(int)x)>>8);
                } else v=dry+wet/2;
                save=bound(dry+((wet*(int)y*7)>>11),-1500,1500);
            } else if (effect==5 || effect==18) {
                unsigned period=effect==5?4096:cycle;
                unsigned duty=effect==5?2048:(period*(256-y))>>8;
                if ((pos&(period-1))>=duty) v=0;
            } else if (effect==19) {
                live.osc+=24000+3200*x;
                int saw=(int)(live.osc>>22)-512;
                int tri=2*(saw<0?-saw:saw)-512;
                v+=tri+(((saw-tri)*(int)y)>>8);
            } else if (live.span && effect) {
                unsigned a=live.phase>>16;
                if (a>=live.span) a=live.phase=0;
                unsigned idx=effect==7?live.base-1-a:live.base-live.span+a;
                v=history_at(idx);
                if (effect==9) {
                    if (live.speed>4) live.speed-=4;
                    else v=0;
                }
                live.phase+=effect==10?32768:effect==11?131072:live.speed;
            }
            v=dry+(((v-dry)*(int)live.gain)>>6);
            if (m->playing) data[j]=(uint16_t)bound(v,-1024,1024)*65537u;
        } else live.kind=0;
        // Lock the captured region until the momentary pad is released.
        if (!live.gain || effect==5 || effect==6 || (effect>=14 && effect!=17)) {
            memory[pos&32767]=save;
            live.wr=pos+1;
            if (live.valid<32768) ++live.valid;
        }
    }
}
