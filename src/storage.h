#pragma once
#include "machine.h"

typedef union { uint32_t words[128]; uint8_t data[512]; } Sector;
enum { BANK_SIDE=6*TRACKS, BANK_SECTORS=2*BANK_SIDE };
int bank_restore(Machine *m,const Sector *a,const Sector *b);
int sd_ready(void);
int sd_column_init(void);
int sd_column_sample(void);
int sd_matrix_scan(uint8_t *rows,uint8_t *levels);
int sd_read(uint32_t block, Sector *sector);
int sd_write(uint32_t block, const Sector *sector);
void storage_load(Machine *m);
int request_save(Machine *m, int muted);
void storage_save(Machine *m);

#include "perf.h"
void perf_header(Sector *s,const Payload *p,unsigned slot,uint32_t generation);
int storage_perf(const Payload *p);
int storage_mic(unsigned slot,const int16_t *pcm);
int storage_list_takes(void);
int storage_save_take(unsigned entry,const char name[9],const int16_t *pcm);
int storage_use_take(unsigned entry,unsigned slot);

// Dedicated preallocated flight log. No FAT allocation on device.
int trace_open(void);
int trace_write(unsigned event,const uint32_t *values,unsigned count);
const Sector *trace_sector(unsigned slot);
void library_io(Machine *m,int muted);

// One compatible, explicit RAM trial. No pointers or executable state cross the jump.
#define HANDOFF_ADDR 0x42500000u
#define HANDOFF_TAG 0x4259570eu
typedef struct {
    Sector bank[BANK_SIDE];
    uint32_t mic, cursor;
    int16_t pcm[PCM_COUNT][PCM_POINTS];
} WorkTransfer;
int stage_work(const Machine *m,WorkTransfer *w);
int resume_work(Machine *m,const WorkTransfer *w);
