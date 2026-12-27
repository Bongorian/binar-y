#include "perf.h"

Payload perf_payload;
Monitor monitor;
Machine bench;
static int16_t saved[8192];
static uint32_t length;
static uint64_t next_window, next_frame, uptime;

void perf_clock(uint32_t now) {
    static uint32_t previous;
    static int initialized;
    if (initialized) uptime+=now-previous;
    previous=now;
    initialized=1;
    if (monitor.active) report.uptime=uptime;
}

const char *perf_name(unsigned mode,unsigned stage) {
    static const char *const names[CASES]={
        "BASIC","POLY","RASP","BEND","FOLD","RUST","SUB","SYNC","WIRE","BITE",
        "KICK","SNAR","CLAP","HAT","ACID","REES","PLUK","ZAP",
        "PCM","MOD","FX","RHYTHM","STRESS"
    };
    return mode==PERF_CLOCK?"CLOCK":mode==PERF_LIVE?"LIVE":names[stage];
}

// Only the scratch transport changes between tests. Keep the delay and PCM
// storage allocated, invalidate tails by resetting the transport metadata.
static void configure(unsigned stage) {
    Machine *m=&bench;
    m->playing=0;
    m->bpm=stage==STRESS?200:120;
    m->muted=stage==BASIC?254:0;
    m->fx=(Effects){.steps=3,.feedback=6};
    if (stage==EFFECTS || stage==STRESS) {
        m->fx.enabled=255;
        m->fx.drive=m->fx.comp=8;
    }
    for (unsigned t=0;t<TRACKS;++t) {
        m->fx.send[t]=8;
        Pattern *p=&m->bank[t][0];
        unsigned tone=stage>=OSC && stage<SAMPLE?stage-OSC:stage==SAMPLE?TONES:
            stage==STRESS?FOLD:stage==BASIC?RASP:t;
        p->live=(Patch){tone,1,9,0,0,0,0,0};
        Motion *v=&p->motion;
        *v=(Motion){0};
        if (stage==MODULATED || stage==STRESS) {
            v->filter=1+t%3; v->rate=6; v->wave=t&3; v->heat=12;
        }
        if (stage>=RHYTHM) {
            v->rhythm=(Rhythm){.length=9+t,.pulses=16-t,.seed=7*t};
            v->swing=8;
        }
        for (unsigned i=0;i<16;++i) {
            p->note[i]=1+t;
            if (v->filter) {
                v->mod[CUTOFF][i]=32+6*i;
                v->mod[RESONANCE][i]=80;
                v->mod[DEPTH][i]=96;
            }
            if (stage>=RHYTHM) {
                v->rhythm.step[i]=(Trigger){i&1?20:0,i==5?PERIODIC:ALWAYS,7};
                v->time[i]=(i&1)?3:0;
            }
        }
    }
    edit(m,1u<<V);
}

void perf_begin(unsigned model,unsigned mode) {
    __builtin_memset(&perf_payload,0,sizeof perf_payload);
    monitor=(Monitor){.page=monitor.page,.choice=monitor.choice,.usb=monitor.usb,
                      .active=1,.run_id=monitor.run_id+1};
    report.uptime=uptime;
    report.model=model;
    report.mode=mode;
    report.state=RUNNING;
    report.link=monitor.usb;
    next_window=5000000;
    next_frame=1000000;
    if (mode==PERF_LIVE) return;
    __builtin_memset(&bench,0,sizeof bench);
    machine_init(&bench);
    if (mode==PERF_BENCH) {
        length=pcm_length[0];
        for (unsigned i=0;i<8192;++i) {
            saved[i]=pcm_data[0][i];
            pcm_data[0][i]=((int)(i&127)-64)*128;
        }
        pcm_length[0]=8192;
    }
    if (mode==PERF_SOAK) report.stage=STRESS;
    if (mode!=PERF_CLOCK) configure(report.stage);
}

// 120 BPM, 4/4. The codec remains muted unless explicitly raised by the user.
void perf_click(uint32_t *out,unsigned count) {
    while (count--) {
        unsigned i=monitor.click%22050;
        int v=i<128?(int)(128-i)*(monitor.click<128?8:4):0;
        if (i&16) v=-v;
        *out++=(uint16_t)v*65537u;
        if (++monitor.click==88200) monitor.click=0;
    }
}

static void flush(void) {
    Window *w=&monitor.window;
    if (!w->count) return;
    w->ms=report.elapsed/1000;
    w->stage=report.stage;
    if (report.windows<POINTS) report.trend[report.windows++]=*w;
    else report.full=1;
    *w=(Window){0};
}

void perf_finish(unsigned state) {
    if (!monitor.active) return;
    monitor.active=monitor.collecting=0;
    flush();
    report.state=report.fault?FAILED:state;
    if (report.mode==PERF_BENCH) {
        __builtin_memcpy(pcm_data[0],saved,sizeof saved);
        pcm_length[0]=length;
    }
}

static void record(Metrics *s,unsigned cost,unsigned gap,unsigned voices) {
    s->total+=cost;
    ++s->count;
    if (cost>s->peak) s->peak=cost;
    if (gap>s->gap) s->gap=gap;
    if (voices>s->voices) s->voices=voices;
    s->warn+=cost>=2032;
    s->hot+=cost>=2467;
    s->late+=cost>DEADLINE;
    ++s->bins[cost>=2950?59:cost/50];
}

void perf_fault(unsigned code) {
    if (!monitor.active || report.fault) return;
    report.fault=code;
    monitor.warning=3;
}

void perf_tick(uint32_t now,unsigned cost,unsigned voices) {
    unsigned gap=monitor.collecting?now-monitor.last:0;
    if (!monitor.collecting) ++report.segments;
    monitor.collecting=1;
    monitor.last=now;
    report.elapsed+=gap;
    report.poly[voices].total+=cost;
    report.poly[voices].count++;
    if (cost>report.poly[voices].peak) report.poly[voices].peak=cost;
    record(&report.all,cost,gap,voices);
    record(&report.cases[report.stage],cost,gap,voices);
    Window *w=&monitor.window;
    ++w->count;
    w->total+=cost;
    if (cost>w->peak) w->peak=cost;
    if (gap>w->gap) w->gap=gap;
    if (voices>w->voices) w->voices=voices;
    if (!report.fault && !report.overflow) {
        unsigned level=cost>=2467?3:cost>=2032?2:1;
        if (level>=monitor.warning || now-monitor.blink>=1000000) {
            monitor.warning=level;
            monitor.blink=now;
        }
    }
    if (report.elapsed>=next_frame) {
        monitor.fps=report.draws-monitor.frames;
        monitor.frames=report.draws;
        next_frame+=1000000;
    }
    if (report.elapsed>=next_window && !report.fault) {
        flush();
        next_window+=5000000;
        if (report.mode==PERF_BENCH && report.stage+1<CASES) configure(++report.stage);
        else if (report.mode==PERF_BENCH ||
                 (report.mode==PERF_SOAK && report.elapsed>=7200000000ull) ||
                 (report.mode==PERF_CLOCK && report.elapsed>=600000000ull))
            monitor.next=DONE;
    }
}

void perf_scan(unsigned interval,unsigned debounce) {
    if (!monitor.collecting) return;
    if (interval>report.scan) report.scan=interval;
    if (interval>monitor.window.scan) monitor.window.scan=interval;
    if (debounce) {
        ++report.keys;
        if (debounce>report.key) report.key=debounce;
        if (debounce>monitor.window.key) monitor.window.key=debounce;
    }
}

void perf_draw(void) {
    if (monitor.collecting) { ++report.draws; ++monitor.window.draws; }
}

unsigned perf_avg(const Metrics *s) { return s->count?s->total/s->count:0; }
unsigned perf_p99(const Metrics *s) {
    unsigned left=s->count-s->count/100;
    if (!left) return 0;
    for (unsigned i=0;i<BINS-1;++i) {
        if (left<=s->bins[i]) return s->peak<(i+1)*50-1?s->peak:(i+1)*50-1;
        left-=s->bins[i];
    }
    return s->peak;
}
