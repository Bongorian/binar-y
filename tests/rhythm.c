// Host-side timing and signal probes using the production transport.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "machine.h"
#include "midi.h"

enum { BAR=16*STEP_TICKS };

static uint32_t pop(Machine *m) {
    MidiOut *q=&m->tx;
    assert(q->count && !q->overflow);
    unsigned v=q->packet[q->rd];
    q->rd=(q->rd+1)%EVENTS;
    --q->count;
    return v;
}

static void key(Machine *m,unsigned code) {
    unsigned action=stage_input(m,1ull<<code);
    if (action) edit(m,action);
}

static void editor(void) {
    for (unsigned model=4;model<=5;++model) {
        Machine m={.model=model};
        machine_init(&m);
        Rhythm *r=&current(&m)->motion.rhythm;
        key(&m,SPACE_OR_DOWN);
        key(&m,ERASE);
        assert(m.motion_tab==MOTION_TRIG && !m.lane);
        for (unsigned i=0;i<4;++i) key(&m,X);
        key(&m,SHIFT); key(&m,C);
        assert(m.lane==LENGTH && r->length==5 && !r->pulses);
        key(&m,UP);
        assert(r->pulses==5);
        key(&m,RIGHT); key(&m,R); key(&m,RIGHT); key(&m,C);
        assert(r->pulses==6 && r->seed==1);
        key(&m,SHIFT); key(&m,C); key(&m,E); key(&m,I);
        for (unsigned i=0;i<16;++i) assert(r->step[i].skip==(i<5?55:0));
        key(&m,ENTER);
        assert(!r->step[0].skip && r->step[4].skip==55);
        key(&m,ENTER);
        key(&m,RIGHT); key(&m,C); key(&m,L); key(&m,L);
        assert(r->step[4].condition==PERIODIC+1 && r->step[4].extra==2);
        key(&m,RIGHT); key(&m,X); key(&m,Y);
        assert(r->step[5].extra==2 && !r->step[5].skip);
        key(&m,Z); key(&m,A);
        assert(m.motion_tab==MOTION_MIDI);
        key(&m,BACK);
        edit(&m,1u<<J); edit(&m,1u<<Z); edit(&m,1u<<L);
        assert(!memcmp(&r->step[3],&r->step[4],sizeof(Trigger)));
        edit(&m,1u<<UP);
        assert(!memcmp(r,&current(&m)->motion.rhythm,sizeof *r));
    }
    puts("TRIG editor: SH4/5, fit, seed, fill, undo, paste and clone OK");
}

static void independent(void) {
    for (unsigned bank=0;bank<2;++bank) {
        Machine m={.ports=MIDI_TX};
        machine_init(&m);
        m.bpm=185;
        m.routing.clock=1;
        m.song=(Song){.mode=1,.length=1,.row={{.bars=5}}};
        unsigned starts[8]={0},ends[8]={0},clocks=0,elapsed=0;
        for (unsigned t=0;t<8;++t) {
            Pattern *p=&m.bank[t][0];
            p->motion.rhythm=(Rhythm){.length=(5+3*t+8*bank)%16,.pulses=(1+t+8*bank)%16};
            for (unsigned j=0;j<16;++j) p->note[j]=1+j%12;
            m.routing.route[t]=LAYER;
        }
        edit(&m,1u<<V);
        while (m.playing) {
            render(&m,0,128);
            while (m.tx.count) {
                uint32_t packet=pop(&m);
                unsigned t=(packet>>8)&15;
                if (packet==0xf80f) { ++clocks; continue; }
                if ((packet&15)==8) { ++ends[t]; continue; }
                if ((packet&15)!=9) continue;
                unsigned n=starts[t]++,pace=1+t+8*bank;
                unsigned target=(n/pace)*BAR+(n%pace)*BAR/pace;
                unsigned frame=(target+184)/185;
                assert(frame>=elapsed && frame<elapsed+128);
                unsigned length=1+(4+3*t+8*bank)%16;
                assert(((packet>>16)&127)==36+n%length%12);
            }
            elapsed+=128;
        }
        for (unsigned t=0;t<8;++t) assert(starts[t]==5*(1+t+8*bank) && ends[t]==starts[t]);
        assert(clocks==480);
    }
    puts("POLY: all 16 pulse rates, 8 independent lengths, 5 bars, 480 clocks, no drift OK");
}

static void persistence(void) {
    Machine m={0};
    machine_init(&m);
    current(&m)->motion.rhythm.length=5;
    m.bank[0][1].motion.rhythm.length=5;
    m.scenes.used=3;
    m.scenes.bank[0].muted=1;
    m.scenes.bank[1].slot[0]=1;
    edit(&m,1u<<V);
    m.scenes.pending=1;
    render(&m,0,88200);
    Playhead *h=&m.head[0];
    assert(m.muted && h->index==1 && h->cycle==3);
    render(&m,0,88200);
    assert(h->index==2 && h->cycle==6);
    m.scenes.pending=2;
    render(&m,0,88200);
    assert(!m.muted && h->index==0 && !h->cycle && h->slot==1);
    render(&m,0,100);
    current(&m)->motion.rhythm.length=7;
    render(&m,0,88099);
    assert(h->length==5);
    render(&m,0,1);
    assert(!h->index && h->length==7 && !h->cycle);
    render(&m,0,88200);
    assert(h->index==2 && h->cycle==2);
    edit(&m,1u<<V); edit(&m,1u<<V);
    frame(&m);
    assert(!h->index && !h->cycle);
    puts("POLY: mute, scene continuity, slot reset, bar-latched length and transport restart OK");
}

static unsigned decisions(unsigned code,unsigned skip,unsigned seed,unsigned chunk) {
    Machine m={.ports=MIDI_TX};
    machine_init(&m);
    Pattern *p=current(&m);
    p->note[0]=1;
    p->motion.rhythm=(Rhythm){.length=1,.seed=seed,.step={{skip,code,0}}};
    m.routing.route[0]=EXTERNAL;
    edit(&m,1u<<V);
    unsigned result=0;
    for (unsigned at=0;at<88200;) {
        unsigned n=chunk<88200-at?chunk:88200-at;
        render(&m,0,n);
        while (m.tx.count) {
            unsigned word=pop(&m);
            if ((word&15)==9) {
                // A chunk is shorter than one nominal step.
                unsigned pos=(at+n-1)*120/STEP_TICKS;
                result|=1u<<pos;
            }
        }
        at+=n;
    }
    return result;
}

static void conditions(void) {
    assert(decisions(ALWAYS,0,0,128)==65535);
    assert(decisions(FIRST,0,0,128)==1);
    assert(decisions(LATER,0,0,128)==65534);
    assert(!decisions(PREV,0,0,128));
    assert(decisions(ELSE,0,0,128)==0x5555);
    unsigned code=PERIODIC;
    for (unsigned n=2;n<=8;++n)
        for (unsigned phase=0;phase<n;++phase) {
            unsigned expected=0;
            for (unsigned i=phase;i<16;i+=n) expected|=1u<<i;
            assert(decisions(code++,0,0,128)==expected);
        }
    assert(code==CONDITIONS && !decisions(ALWAYS,100,0,128));
    unsigned first=decisions(ALWAYS,50,4,128);
    assert(first && first!=65535 && first==decisions(ALWAYS,50,4,63));
    assert(first!=decisions(ALWAYS,50,5,128));
    assert((first&0xaaaa)==decisions(PERIODIC+1,50,4,128));
    puts("TRIG: all 40 conditions, 0/50/100 percent, seed replay and condition AND probability OK");
}

static void ratchets(void) {
    for (unsigned hits=1;hits<=MAX_HITS;++hits) {
        Machine m={.ports=MIDI_TX};
        machine_init(&m);
        Pattern *p=current(&m);
        m.bpm=200;
        m.routing.route[0]=LAYER;
        p->note[1]=1;
        p->live.gate=1;
        Motion *a=&p->motion;
        a->swing=16;
        a->time[1]=12;
        a->time[2]=20;
        a->rhythm.step[1].extra=hits-1;
        a->cc[0]=75;
        a->lane[AUTO_A][1]=1;
        unsigned on=0,off=0,cc=0,peaks[MAX_HITS]={0};
        edit(&m,1u<<V);
        for (unsigned f=0;f<7000;++f) {
            int x=(int16_t)frame(&m);
            unsigned abs_x=x<0?-x:x,j=m.head[0].part;
            if (abs_x>peaks[j]) peaks[j]=abs_x;
            while (m.tx.count) {
                unsigned type=pop(&m)&15;
                if (type==11) ++cc;
                if (type==8) ++off;
                if (type==9) {
                    unsigned target=77*MICRO+(9*MICRO/hits)*on;
                    unsigned extra=9*MICRO%hits;
                    target+=extra<on?extra:on;
                    assert(f==(target+199)/200 && off==on);
                    assert(m.head[0].part==on && m.voice[0].phase<=25480119u);
                    ++on;
                }
            }
        }
        assert(on==hits && off==hits && cc==1);
        for (unsigned i=0;i<hits;++i) assert(peaks[i]>=100 && peaks[i]<=256);
    }
    puts("Ratchet: 1..8 strikes in the shortest swung interval, exact starts, releases and one CC OK");
}

static void rejected(void) {
    Machine m={.ports=MIDI_TX};
    machine_init(&m);
    m.routing.route[0]=LAYER;
    Pattern *p=current(&m);
    p->note[0]=p->note[1]=p->note[2]=1;
    p->live.gate=1;
    Motion *a=&p->motion;
    a->cc[0]=1;
    a->lane[AUTO_A][0]=64;
    a->rhythm.step[0]=(Trigger){100,ALWAYS,7};
    a->rhythm.step[1]=(Trigger){0,ELSE,1};
    a->rhythm.step[2]=(Trigger){100,PREV,0};
    a->time[2]=TIE<<5;
    edit(&m,1u<<V);
    for (unsigned i=0;i<5513;++i) assert(!frame(&m));
    assert(!m.tx.count && m.head[0].allowed);
    render(&m,0,5512);
    assert(m.tx.count==4);
    for (unsigned i=0;i<4;++i) assert((pop(&m)&15)==(i%2?8:9));
    for (unsigned i=0;i<5513;++i) assert(!frame(&m));
    assert(!m.tx.count && !m.tx.key[0]);
    puts("TRIG: suppressed notes, setup, ratchets and ties, ELSE recovery OK");
}

static void audio(void) {
    Machine m={0};
    machine_init(&m);
    m.bpm=185;
    pcm_length[0]=PCM_POINTS;
    for (unsigned i=0;i<PCM_POINTS;++i) pcm_data[0][i]=(int16_t)(i*23);
    for (unsigned t=0;t<TRACKS;++t) {
        Pattern *p=&m.bank[t][0];
        p->live=(Patch){t==7?TONES:2*t,1,8,1,0,0,0,0};
        Motion *a=&p->motion;
        a->filter=1+t%3;
        a->heat=13;
        a->swing=16;
        a->rhythm=(Rhythm){.length=3+t,.pulses=(unsigned[]){1,3,4,7,11,13,15,0}[t]};
        for (unsigned i=0;i<16;++i) {
            p->note[i]=1+i%12;
            a->rhythm.step[i]=(Trigger){i%3?25:0,i==2?ELSE:ALWAYS,i%3?0:t};
            a->time[i]=i?((i&1)?12:20)|((i%3)<<5):0;
            a->mod[2][i]=99;
        }
    }
    edit(&m,1u<<V);
    Machine single=m;
    uint32_t block[128];
    for (unsigned n=0;n<1060;++n) {
        render(&m,block,128);
        for (unsigned j=0;j<128;++j) {
            int sample=(int16_t)block[j];
            assert(sample>=-1024 && sample<=1024 && block[j]==frame(&single));
        }
    }
    pcm_length[0]=0;
    puts("POLY: 8-track synthesis, sample, links, probability, subdivision, MOD and frame equivalence OK");
}

int main(void) {
    setbuf(stdout,NULL);
    editor();
    independent();
    persistence();
    conditions();
    ratchets();
    rejected();
    audio();
    return 0;
}
