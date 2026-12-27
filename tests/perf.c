// Exercise the actual sequencer, kit restoration and aggregation. The timing
// fixture is deliberately synthetic. It is never a CPU speed measurement.
#include "storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int sd_ready(void) { return 0; }
int sd_read(uint32_t l,Sector *s) { (void)l; (void)s; return 0; }
int sd_write(uint32_t l,const Sector *s) { (void)l; (void)s; return 0; }

static uint32_t pcm[128];
static void emit(const char *path) {
    Sector s;
    FILE *f=fopen(path,"wb");
    perf_header(&s,&perf_payload,0,monitor.run_id);
    assert(f && fwrite(&s,512,1,f)==1 && fwrite(&perf_payload,PERF_BYTES,1,f)==1);
    assert(!fclose(f));
}

int main(int argc,char **argv) {
    (void)argv;
    pcm_length[0]=18123;
    for (unsigned i=0;i<PCM_POINTS;++i) pcm_data[0][i]=i;
    perf_clock(0xffff0000);
    perf_begin(5,PERF_BENCH);
    unsigned mask=0;
    for (unsigned i=0;!monitor.next;++i) {
        assert(i<40000);
        unsigned stage=report.stage;
        render(&bench,pcm,128);
        if (bench.voices==(stage==BASIC?1:8)) mask|=1u<<stage;
        if (stage>=OSC && stage<SAMPLE) assert(bench.bank[7][0].live.tone==stage-OSC);
        if (stage==SAMPLE) assert(pcm_length[0]==8192 && bench.bank[0][0].live.tone==TONES);
        unsigned cost=150+stage*70+(i*13%351)+((i%280==0)?718:0);
        perf_clock(0xffff0000u+(uint64_t)i*128000000/44100);
        perf_tick(0xffff0000u+(uint64_t)i*128000000/44100,cost,bench.voices);
        if (i%20==0) perf_draw();
        perf_scan(3200,i%2580==0?7210:0);
    }
    perf_finish(monitor.next);
    assert(report.uptime==report.elapsed && report.poly[8].count>20000);
    assert(report.state==DONE && report.windows==CASES && mask==(1u<<CASES)-1);
    assert(report.all.warn && report.all.hot && !report.all.late);
    for (unsigned j=0;j<CASES;++j) {
        Metrics *s=&report.cases[j];
        assert(s->count>1700 && report.trend[j].stage==j);
        assert(perf_avg(s)<perf_p99(s) && perf_p99(s)<=s->peak);
    }
    assert(pcm_length[0]==18123);
    for (unsigned i=0;i<PCM_POINTS;++i) assert(pcm_data[0][i]==(int)i);
    emit("build/perf-sim.bin");
    perf_begin(4,PERF_SOAK);
    unsigned blocks=7200u*44100/128;
    for (unsigned i=0;i<=blocks;++i) {
        if (argc>1 || i<5000) render(&bench,pcm,128);
        assert(!monitor.next);
        perf_tick((uint64_t)i*128000000/44100,1499,bench.voices);
    }
    assert(monitor.next==DONE && report.elapsed==7200000000ull);
    perf_finish(monitor.next);
    assert(!report.full && report.windows==1440 && !report.fault &&
           report.all.total==1499ull*(blocks+1));
    puts("PERF: 23 BENCH tests, 8 PCM voices and kit restore, 2h synthetic wrap and 1440 windows OK");
    perf_begin(4,PERF_CLOCK);
    for (unsigned j=0;j<88200;++j) {
        uint32_t v;
        perf_click(&v,1);
        assert(!!v==(j%22050<128) && (uint16_t)v==(v>>16));
    }
    assert(!monitor.click);
    for (unsigned i=0;!monitor.next;++i)
        perf_tick((uint64_t)i*128000000/44088,51,0);
    perf_finish(DONE);
    emit("build/clock-sim.bin");
    perf_begin(4,PERF_LIVE);
    assert(!perf_p99(&report.all));
    for (int i=0;i<99;++i) perf_tick(i*2902,101,1);
    perf_tick(99*2902,3061,8);
    assert(perf_p99(&report.all)==149 && monitor.warning==3 && report.all.late==1);
    perf_tick(100*2902,50,8);
    assert(monitor.warning==3);
    monitor.collecting=0;
    perf_tick(8000000,10,1);
    assert(monitor.warning==1 && report.elapsed==290200 && report.segments==2);
    perf_fault(3);
    perf_finish(STOPPED);
    assert(report.fault==3 && report.state==FAILED);
    puts("CLOCK: 4 clicks/bar, LIVE pause/resume, P99 bound, peak hold and fault latch OK");
}
