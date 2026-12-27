#include "midi.h"

// USB-MIDI 1.0, cable zero. Absolute controls are idempotent. No event
// can arm a store, write the SD, select an amplifier or change HP volume.
static int control(Machine *m,unsigned channel,unsigned cc,unsigned v) {
    Effects *fx=&m->fx;
    if (cc==80 && channel<TRACKS) {
        unsigned bit=1u<<channel;
        if (!!(m->muted&bit)==(v>=64)) return 0;
        m->muted^=bit;
        return 1;
    }
    if (cc==91 && channel<TRACKS) {
        unsigned bit=1u<<channel;
        unsigned amount=v?1+((v-1)>>4):fx->send[channel];
        if (!!(fx->enabled&bit)==!!v && fx->send[channel]==amount) return 0;
        fx->enabled=(fx->enabled&~bit)|(v?bit:0);
        fx->send[channel]=amount;
    } else {
        if (channel || cc<20 || cc>24) return 0;
        uint8_t *field[]={&fx->steps,&fx->feedback,&fx->drive,&fx->comp,&fx->bypass};
        unsigned levels[]={1+(v>>5),v>>4,(v*9)>>7,(v*9)>>7,v>>6};
        if (*field[cc-20]==levels[cc-20]) return 0;
        *field[cc-20]=levels[cc-20];
    }
    m->changed=1;
    return 1;
}

int midi_receive(Machine *m,const uint8_t *data,unsigned bytes) {
    if (bytes%4 || m->storage==SD_BUSY || m->tone_pick || m->scene_pick || m->route_page) return 0;
    int changed=0;
    for (;bytes;data+=4,bytes-=4) {
        unsigned status=data[1],a=data[2],b=data[3];
        if (m->motion_page) {
            if (data[0]==11 && (status&240)==0xb0 && m->learn && a<120 && b<128) {
                learn_cc(m,a);
                changed=1;
            } else if (!m->playing && (data[0]==8 || data[0]==9) &&
                       (status>>4)==data[0] && a<128 && b<128) {
                monitor_note(m,status&15,a,data[0]==9?b:0);
            }
            continue;
        }
        if (data[0]==0x0b && (status&240)==0xb0 && a<128 && b<128) {
            changed|=control(m,status&15,a,b);
        } else if (data[0]==0x0c && status==0xc0 && a<SCENES && !b &&
                   m->playing && !m->scenes.armed && (m->scenes.used&(1u<<a)) &&
                   (!m->song.mode || next_row(&m->song)!=SONG_ROWS)) {
            m->scenes.pending=a+1;
            m->scenes.stored=m->scenes.empty=0;
            changed=1;
        } else if (data[0]==0x0f && !m->routing.clock && !a && !b &&
                   ((status==0xfa && !m->playing) || (status==0xfc && m->playing))) {
            edit(m,1u<<V);
            changed=1;
        }
    }
    return changed;
}

// One virtual cable. Little-endian event packets for the host OUT endpoint.
static void emit(MidiOut *q,unsigned status,unsigned a,unsigned b) {
    if (q->count==EVENTS) { q->overflow=1; return; }
    q->packet[(q->rd+q->count++)&(EVENTS-1)]=(status>>4)|(status<<8)|(a<<16)|(b<<24);
}

static void release(Machine *m,unsigned t) {
    MidiOut *q=&m->tx;
    unsigned note=q->key[t],ch=m->routing.channel[t];
    if (!note) return;
    q->key[t]=0;
    // Two tracks in unison on the same destination share a single note.
    for (unsigned j=0;j<TRACKS;++j)
        if (q->key[j]==note && m->routing.channel[j]==ch) return;
    emit(q,0x80|ch,note,0);
}

void midi_stop(Machine *m) {
    for (unsigned t=0;t<TRACKS;++t) release(m,t);
    m->tx.pulse=0;
    if (m->tx.running && m->routing.clock) emit(&m->tx,0xfc,0,0);
    for (unsigned ch=0;ch<16;++ch) m->tx.program[ch]=0;
    m->tx.running=0;
    m->tx.preview=0;
}

// Send setup before attack, also on rests. At most one patch selection per
// destination per simultaneous group. The first explicit program wins.
static void setup_step(Machine *m,unsigned tracks,unsigned step) {
    MidiOut *q=&m->tx;
    unsigned claimed=0;
    for (unsigned t=0;t<TRACKS;++t) {
        if (!(tracks&(1u<<t))) continue;
        unsigned ch=m->routing.channel[t];
        unsigned pc=(step==16?sounding(m,t):&m->bank[t][m->tracks[t].slot])->motion.program;
        if (!pc || (claimed&(1u<<ch))) continue;
        claimed|=1u<<ch;
        if (q->program[ch]!=pc) {
            emit(q,0xc0|ch,pc-1,0);
            q->program[ch]=pc;
        }
    }
    for (unsigned t=0;t<TRACKS;++t) {
        if (!(tracks&(1u<<t))) continue;
        const Motion *v=&(step==16?sounding(m,t):&m->bank[t][m->tracks[t].slot])->motion;
        for (unsigned i=0;i<2;++i) {
            unsigned value=v->lane[AUTO_A+i][step==16?m->head[t].index:step];
            if (v->cc[i] && value)
                emit(q,0xb0|m->routing.channel[t],v->cc[i]-1,value-1);
        }
    }
}

// Called after reset_audio has released any previous test key. No transport
// or clock is emitted. Changing channels first exits the preview.
void midi_preview(Machine *m) {
    unsigned t=m->track;
    const Motion *v=&current(m)->motion;
    unsigned key=35+m->audition_note+12*m->audition.octave+v->transpose;
    unsigned velocity=v->lane[VELOCITY][m->cursor];
    setup_step(m,1u<<t,m->cursor);
    m->tx.key[t]=key;
    m->tx.preview=75000u*gate_units(m->audition);
    emit(&m->tx,0x90|m->routing.channel[t],key,velocity?velocity:96);
}

void midi_panic(Machine *m) {
    if (!(m->ports&MIDI_TX) || m->playing) return;
    m->tx=(MidiOut){0};
    emit(&m->tx,0xfc,0,0);
    for (unsigned ch=0;ch<16;++ch) {
        emit(&m->tx,0xb0|ch,120,0);
        emit(&m->tx,0xb0|ch,123,0);
    }
}

// The renderer calls this once per span of <=128 frames, including silent
// transport. Tick retains BPM remainder across steps. Each step has 6 clocks.
void midi_span(Machine *m,unsigned end) {
    MidiOut *q=&m->tx;
    const Routing *r=&m->routing;
    if (!q->running) {
        q->running=1;
        if (r->clock) emit(q,0xfa,0,0);
    }
    if (r->clock && q->pulse<6 && end-m->bpm>=110250u*q->pulse) {
        emit(q,0xf8,0,0);
        ++q->pulse;
    }
    unsigned cut=m->muted|row_cuts(m);
    unsigned mask=0,setup=0;
    for (unsigned t=0;t<TRACKS;++t) {
        if (r->route[t]==LOCAL) continue;
        if ((cut&(1u<<t)) || !m->tracks[t].level) { release(m,t); continue; }
        if (!(m->strikes&(1u<<t))) continue;
        if (m->head[t].allowed) {
            mask|=1u<<t;
            if (!m->head[t].part) setup|=1u<<t;
        }
        // A tie keeps the original key. A slide uses an ordinary destination
        // attack to avoid pitch-bending other parts on a shared channel.
        if (m->head[t].link!=TIE) release(m,t);
    }
    if (setup) setup_step(m,setup,16);
    for (unsigned t=0;t<TRACKS;++t) {
        if (r->route[t]==LOCAL) continue;
        const Playhead *h=&m->head[t];
        if (h->index==16) continue;
        Track *tr=&m->tracks[t];
        Pattern *p=sounding(m,t);
        if ((mask&(1u<<t)) && h->link!=TIE && p->note[h->pitch]) {
            Patch pitch=*patch_at(p,h->pitch);
            unsigned n=shifted(m,&pitch,p->note[h->pitch]);
            unsigned key=35+n+12*pitch.octave+p->motion.transpose;
            unsigned ch=r->channel[t],velocity=p->motion.lane[VELOCITY][h->index];
            unsigned strength=velocity?(velocity*tr->level+15)>>4:tr->level==16?127:8*tr->level;
            unsigned j=0;
            for (;j<TRACKS;++j) if (q->key[j]==key && r->channel[j]==ch) break;
            q->key[t]=key;
            if (j==TRACKS) emit(q,0x90|ch,key,strength);
        }
        if (q->key[t] && !h->hold) {
            unsigned gate=h->gate_unit*gate_units(*patch_at(p,h->source));
            unsigned elapsed=end-h->origin;
            if (elapsed>=gate || elapsed>=h->duration) release(m,t);
        }
    }
}
