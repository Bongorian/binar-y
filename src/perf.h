#pragma once
#include "machine.h"

// Little endian on disk and USB. The first 512 bytes commit a generation.
// No pointers, PCM, key codes or user patterns are exported.
enum { PERF_LIVE, PERF_BENCH, PERF_SOAK, PERF_CLOCK, PERF_MODES };
enum { BASIC, POLY, OSC, SAMPLE=OSC+TONES, MODULATED, EFFECTS, RHYTHM, STRESS, CASES };
enum { BINS=60, POINTS=1441, DEADLINE=2902, PERF_SIDE=128, PERF_BYTES=65024 };
enum { IDLE, RUNNING, DONE, STOPPED, FAILED };
enum { LOG_READY, LOG_BUSY, LOG_OK, LOG_ERROR, MIDI_FIRST, USB_FAILED };
typedef struct {
    uint64_t total;
    uint32_t count, peak, gap, voices, warn, hot, late, bins[BINS];
} Metrics;
typedef struct {
    uint32_t ms, stage, count, total, peak, gap, voices, draws, key, scan;
} Window;
typedef struct {
    uint64_t elapsed;
    uint32_t model, mode, state, stage, fault, overflow, draws, keys, key, scan,
             windows, full, link, segments;
    Metrics all, cases[CASES];
    Window trend[POINTS];
    uint64_t uptime;
    struct { uint64_t total; uint32_t count,peak; } poly[TRACKS+1];
} Report;
typedef union { Report data; uint8_t bytes[PERF_BYTES]; } Payload;
_Static_assert(sizeof(Metrics)==280 && sizeof(Window)==40 && sizeof(Payload)==PERF_BYTES,"PERF layout");
typedef struct {
    unsigned page, choice, message, usb, warning, fps, collecting, active;
    uint32_t last, blink, click, next, frames, run_id;
    Window window;
} Monitor;
extern Payload perf_payload;
#define report (perf_payload.data)
extern Monitor monitor;
extern Machine bench;
void perf_begin(unsigned model,unsigned mode);
void perf_tick(uint32_t now,unsigned cost,unsigned voices);
void perf_fault(unsigned code);
void perf_clock(uint32_t now);
void perf_finish(unsigned state);
void perf_scan(unsigned interval,unsigned debounce);
void perf_draw(void);
void perf_click(uint32_t *out,unsigned count);
unsigned perf_p99(const Metrics *s);
unsigned perf_avg(const Metrics *s);
const char *perf_name(unsigned mode,unsigned stage);
