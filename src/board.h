#pragma once
#include <stdint.h>
#include "machine.h"
#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define SET(a) REG((a)+4)
#define CLR(a) REG((a)+8)
#define PIN 0x80018000u
#define DOUT(n) (PIN+0x700+16*(n))
#define DIN(n)  (PIN+0x900+16*(n))
#define DOE(n)  (PIN+0xb00+16*(n))
#define MUX(n)  (PIN+0x100+16*(n))
static inline uint32_t us(void) { return REG(0x8001c0c0); }
static inline void delay(uint32_t n) {
    uint32_t then=us();
    while (us()-then<n) {}
}
static inline int idle(unsigned a, unsigned mask) {
    uint32_t then=us();
    while (REG(a)&mask) if (us()-then>100000) return 0;
    return 1;
}
enum output { FAULT=-1, OFF, SPK, HP };
enum { HP_DEFAULT=8, HP_MAX=24, SPK_DEFAULT=8, SPK_MAX=18 };
int usb_reset(void);
void power_candidates(uint32_t *v);
void power_release(void);
void eco_stats(uint32_t *v);
void eco_rest(void);
int charge_flow(void);
int power_charging(void);
void power_poll(unsigned now);
void power_snapshot(uint32_t *v);
int probe_open(void);
void probe_close(void);
void probe_poll(void);
void probe_commit(void);
extern uint32_t codec_status, speaker_status;
int audio_level(enum output route,unsigned level);
int audio_start(enum output route);
int audio_stop(void);
int mic_capture(void);
int speaker_volume(unsigned level, Machine *source);
int hp_volume(unsigned level, Machine *source);

static inline void dma_publish(void) {
    // MMU and D-cache are off. Drain the ARM926 write buffer before DMA owns RAM.
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
}

int diag_command(unsigned command);
int diag_status(uint32_t *values,unsigned page);
extern uint32_t diag_session;
#ifdef RAM_TRIAL
int trial_accept(unsigned block);
int trial_block(unsigned block,const uint8_t *data);
int trial_query(uint32_t *values);
const void *trial_read(unsigned block);
int trial_seal(unsigned crc);
void trial_cancel(void);
uint32_t trial_crc(const uint8_t *data,unsigned bytes);
void ui_trial(unsigned crc);
#endif
