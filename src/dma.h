#pragma once
#include "board.h"

enum { DMA_FRAMES=128, DMA_DEPTH=8 };
enum dma_fault {
    DMA_OK, DMA_SETUP, DMA_BUS, DMA_FIFO, DMA_STARVED, DMA_STALL, DMA_DRAIN
};
struct dma_stats {
    enum dma_fault fault;
    uint32_t periods, longest_gap_us, max_render_us, peak_pcm, low_water, render_us, retries, start_status;
};
extern struct dma_stats tx_stats;

void dma_reset_stats(void);
int dma_start(void);
void dma_pcm_gain(void);
int dma_service(Machine *source); // NULL renders silence, including during codec startup
int dma_full(void);
int dma_stop(void);
