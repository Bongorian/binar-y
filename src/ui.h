#pragma once
#include "board.h"

enum { WIDTH=854, HEIGHT=480 };
extern uint16_t pixels[HEIGHT][WIDTH];
void service(void);
void ui_splash(unsigned model);
void ui_draw(Machine *m, enum output sound, unsigned volume, unsigned fault);
void ui_keys(unsigned model,const uint8_t raw[7],const uint32_t sd[3],unsigned tick);
void ui_audio_fault(unsigned fault,unsigned peak,unsigned gap);
void ui_trace(unsigned phase);

// 44 pixels per step. Saturate while crossing the step boundary.
static inline unsigned song_pixel(unsigned tick) {
    return tick>=STEP_TICKS?43:tick*44u/STEP_TICKS;
}
extern unsigned ui_budget,ui_pending;
