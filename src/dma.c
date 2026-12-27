// i.MX28 RM rev 2, chapters 7 and 35. APBX channel 4 is wired to SAIF0.
#include "board.h"
#include "dma.h"
#include "perf.h"

#define APBX       0x80024000u
#define CTRL1      (APBX+0x010)
#define CTRL2      (APBX+0x020)
#define CHANNEL    (APBX+0x030)
#define NEXT_CMD   (APBX+0x2d0)
#define SEMA       (APBX+0x300)
#define DEBUG1     (APBX+0x310)
#define CH4        (1u<<4)
#define RESET4     (CH4<<16)
#define SAIF       0x80042000u
#define STAT       (SAIF+0x10)
#define FIFO_ERR   0x60u
#define RUN        1u
#define SFTRST     (1u<<31)
#define CLKGATE    (1u<<30)

enum { DMA_READ=2, CHAIN=4, DEC_SEM=64 };
typedef struct {
    uint32_t next, command, buffer, pad;
} Descriptor;
static Descriptor ring[DMA_DEPTH] __attribute__((aligned(32)));
static uint32_t pcm[DMA_DEPTH][DMA_FRAMES] __attribute__((aligned(32)));
_Static_assert(sizeof pcm[0]==512 && sizeof(Descriptor)==16, "APBX layout");

struct dma_stats tx_stats;
static unsigned running, finished, pcm_scaled;

void dma_pcm_gain(void) { pcm_scaled=1; }
static uint32_t last;

static unsigned queued(void) {
    return (REG(SEMA)>>16)&255;
}

int dma_full(void) { return running && !tx_stats.fault && queued()==DMA_DEPTH; }

static int fault(enum dma_fault reason) {
    if (!tx_stats.fault) tx_stats.fault=reason;
    return 0;
}

static int reset_channel(void) {
    // Never reset an i.MX28 APBX channel in READ_FLUSH. Leave peers untouched.
    uint32_t start=us();
    while ((REG(DEBUG1)&31)==8)
        if (us()-start>10000) return 0;
    SET(CHANNEL)=RESET4;
    if (!idle(CHANNEL,RESET4) || queued()) return 0;
    CLR(CHANNEL)=CH4;
    CLR(CTRL1)=RESET4|CH4; // disable CPU completion IRQ, clear stale status
    CLR(CTRL2)=CH4;
    return 1;
}

void dma_reset_stats(void) {
    tx_stats.fault=DMA_OK;
    tx_stats.low_water=DMA_DEPTH;
    tx_stats.render_us=tx_stats.retries=tx_stats.start_status=0;
    tx_stats.periods=tx_stats.longest_gap_us=tx_stats.max_render_us=tx_stats.peak_pcm=0;
}

static int prime(void) {
    if (running) return 0;
    dma_reset_stats();
    CLR(APBX)=SFTRST;
    if (!idle(APBX,SFTRST)) return fault(DMA_SETUP);
    CLR(APBX)=CLKGATE;
    if (!idle(APBX,CLKGATE) || !reset_channel()) return fault(DMA_SETUP);

    // SAIF clock and pin mux were set by audio_start. Reset only our TX FIFO.
    // Unlike APBH, SAIF SFTRST does not assert CLKGATE (RM 35.3.1).
    SET(SAIF)=SFTRST;
    delay(2);
    CLR(SAIF)=SFTRST;
    if (!idle(SAIF,SFTRST)) return fault(DMA_SETUP);
    CLR(SAIF)=CLKGATE;
    if (!idle(SAIF,CLKGATE)) return fault(DMA_SETUP);
    REG(SAIF)=0x800; // I2S delay, master, two 16-bit slots
    CLR(STAT)=FIFO_ERR;
    for (unsigned i=0;i<DMA_DEPTH;++i) {
        for (unsigned j=0;j<DMA_FRAMES;++j) pcm[i][j]=0;
        ring[i].next=(uintptr_t)&ring[(i+1)%DMA_DEPTH];
        ring[i].command=(sizeof pcm[i]<<16)|DMA_READ|CHAIN|DEC_SEM;
        ring[i].buffer=(uintptr_t)pcm[i];
    }
    pcm_scaled=0;
    finished=0;
    dma_publish();
    REG(NEXT_CMD)=(uintptr_t)ring;
    // RM 35.2.2: an empty TX FIFO clocks null samples until data arrives.
    // Keep APBX parked until the request side is running and clocks settle.
    SET(SAIF)=RUN;
    delay(60);
    last=us();
    REG(SEMA)=DMA_DEPTH;
    running=1;
    return 1;
}

int dma_start(void) {
    unsigned flags=0;
    // Check before the first I2C transaction, with both outputs muted.
    // Never conceal errors after playback begins or retry a broken bus.
    for (unsigned attempt=0;attempt<3;++attempt) {
        if (!prime()) return 0;
        delay(250);
        unsigned status=REG(STAT)&FIFO_ERR;
        flags|=status;
        tx_stats.start_status=flags;
        tx_stats.retries=attempt;
        if (!status) return 1;
        if (!dma_stop()) return 0;
    }
    return fault(DMA_FIFO);
}

void render_dma(Machine *,uint32_t *,unsigned);

int dma_service(Machine *source) {
    if (tx_stats.fault) return 0;
    if (!running) return 1;
    if (REG(CTRL2)&CH4) return fault(DMA_BUS);
    if (REG(STAT)&FIFO_ERR) return fault(DMA_FIFO);
    unsigned n=queued();
    uint32_t now=us();
    if (n<tx_stats.low_water) tx_stats.low_water=n;
    if (!n || n>DMA_DEPTH) return fault(DMA_STARVED);
    if (now-last>45000) return fault(DMA_STALL);
    if (n==DMA_DEPTH) return 1;

    // The oldest released block stays outside the queued window until we
    // publish a new token. A late producer therefore cannot race a DMA read.
    int track=source && monitor.active && !monitor.next &&
        (report.mode!=PERF_LIVE || source->playing || source->audition_note);
    if (track && report.mode==PERF_CLOCK) perf_click(pcm[finished],DMA_FRAMES);
    else if (source) {
        render_dma(source,pcm[finished],DMA_FRAMES);
        if (source->play.page) instrument_audio(source,pcm[finished],DMA_FRAMES);
    }
    else for (unsigned i=0;i<DMA_FRAMES;++i) pcm[finished][i]=0;
    // The mixer and performance pads are bounded to +/-1024. Scale
    // both signed halfwords independently, keeping 6 dB headroom.
    if (source && pcm_scaled && !(track && report.mode==PERF_CLOCK)) {
        for (unsigned i=0;i<DMA_FRAMES;++i)
            pcm[finished][i]=(pcm[finished][i]&0x0fff0fffu)<<4;
    }
    // Measure the first non-silent block only, before publishing it.
    if (source && !tx_stats.peak_pcm && source->playing) {
        unsigned peak=0;
        for (unsigned i=0;i<DMA_FRAMES;++i) {
            int v=(int16_t)pcm[finished][i];
            unsigned a=v<0?-v:v;
            if (a>peak) peak=a;
        }
        tx_stats.peak_pcm=peak;
    }
    dma_publish();
    uint32_t cost=us()-now;
    if (cost>tx_stats.max_render_us) tx_stats.max_render_us=cost;
    tx_stats.render_us+=cost;
    unsigned left=queued();
    if (left<tx_stats.low_water) tx_stats.low_water=left;
    unsigned error=(!left || left>n)?DMA_STARVED:(REG(CTRL2)&CH4)?DMA_BUS:
                   (REG(STAT)&FIFO_ERR)?DMA_FIFO:0;
    if (error) {
        if (track) { perf_fault(error); perf_tick(now,cost,source->voices); }
        return fault(error);
    }
    REG(SEMA)=1;
    finished=(finished+1)%DMA_DEPTH;
    if (now-last>tx_stats.longest_gap_us) tx_stats.longest_gap_us=now-last;
    last=now;
    ++tx_stats.periods;
    // Return ownership before taking statistics or preparing another test.
    if (track) perf_tick(now,cost,source->voices);
    else monitor.collecting=0;
    return 1;
}

int dma_stop(void) {
    if (!running) return 1;
    running=0;
    // Mute first in audio_stop, then let all tokens expire with RUN still set.
    uint32_t start=us();
    int ok=1;
    while (queued()) {
        if (us()-start>45000) {
            ok=0;
            if (!reset_channel()) SET(CHANNEL)=CH4;
            break;
        }
    }
    CLR(SAIF)=RUN;
    if (!idle(STAT,1)) ok=0;
    if (!ok) return fault(DMA_DRAIN);
    return 1;
}
