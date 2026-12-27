// Boot SD on SSP1 only. Inherit the card selection, four data pins and
// power from U-Boot. No writes to SSP0 (eMMC) or clock roots.
#include "board.h"
#include "storage.h"

#define SSP1 0x80012000u
#define CTRL REG(SSP1)
#define MODE REG(SSP1+0x80)
#define DATA REG(SSP1+0x90)
#define STATUS REG(SSP1+0x100)
enum {
    RUN=1u<<29, READ=1u<<25, TRANSFER=1u<<24, FOUR=1u<<22,
    WAIT_IRQ=1u<<21, RESPONSE=1u<<17, ENABLE=1u<<16,
    BUSY=13, FULL=1u<<8, EMPTY=1u<<5, ERRORS=0x1f210
};

// SH5 only. Both SSP1 and the keyboard are foreground-only. Never call
// service() with column 5 high. Restore low output before any SD access.
#define C5 (1u<<21)
static int inhibit;
static int idle5(void) {
    return (REG(MUX(5))&(3u<<10))==(3u<<10) && (REG(DOE(2))&C5) &&
           !((REG(DOUT(2))|REG(DIN(2)))&C5);
}
int sd_ready(void) {
    if (inhibit) return 0;
    // SH5 U-Boot leaves CTRL1=0x154122f3 (WORD_LENGTH=15).
    // Accept only the two known idle SD/MMC modes. Always program
    // 8-bit words for the actual transfer (i.MX28 RM 17.10).
    if ((CTRL&0xe0c00000u)!=FOUR) return 0;
    unsigned mode=MODE&0x7ff;
    return (mode==0x273 || mode==0x2f3) &&
           (STATUS&0x2000000d)==0x20000000;
}

// Single-sector PIO at ~1.5 MHz given the board's 96 MHz SSP1 clock.
// Keep the conservative timing between requests. No bus access while playing.
static int transfer(uint32_t block,Sector *dest,const Sector *src) {
    if (!sd_ready()) return 0;
    REG(SSP1+0x70)=0xffff4000u;
    MODE=0x273;  // SD/MMC, 8-bit words, polarity, no DMA or CPU IRQ
    if ((MODE&0x27ff)!=0x273) return 0;
    REG(SSP1+0x10)=dest?17:24;
    REG(SSP1+0x20)=block;
    REG(SSP1+0x30)=512;
    REG(SSP1+0x40)=9;
    uint32_t start=us();
    CTRL=RUN|TRANSFER|FOUR|WAIT_IRQ|RESPONSE|ENABLE|(dest?READ:0);
    unsigned i=0;
    for (;;) {
        unsigned state=STATUS;
        if (state&ERRORS || us()-start>750000) return 0;
        if (i<128) {
            if (dest) {
                if (!(state&EMPTY)) dest->words[i++]=DATA;
            } else if (!(state&FULL)) DATA=src->words[i++];
        } else if (!(state&BUSY) && !(CTRL&RUN)) break;
    }
    // R1 card status, including write protection and address errors.
    unsigned r1=REG(SSP1+0xa0);
    return !(STATUS&ERRORS) && !(r1&0xfff9e008u) && (r1&0x1e00)==0x800;
}

int sd_read(uint32_t block,Sector *sector) { return transfer(block,sector,0); }
int sd_column_sample(void) {
    if (!sd_ready() || !idle5()) { inhibit=1; return -1; }
    SET(DOUT(2))=C5;
    delay(100);
    int rows=REG(DIN(4))&0xdf;
    int high=REG(DIN(2))&C5;
    CLR(DOUT(2))=C5;
    delay(2);
    if (!high || !idle5()) { inhibit=1; return -1; }
    return rows;
}

// Sample the selected line both low and high. Released columns may
// drift high, so a high sample alone is not evidence of a key press.
// Float all unselected columns before driving one high. Otherwise keys
// sharing a row connect a high output to one or more low outputs.
// The entire scan is synchronous, without DMA callbacks or card commands.
int sd_matrix_scan(uint8_t *rows,uint8_t *levels) {
    if (!sd_ready() || !idle5()) { inhibit=1; return 0; }
    for (unsigned j=0;j<7;j++) {
        unsigned mask=j==6?256u:1u<<(16+j);
        unsigned out=j==6?DOUT(4):DOUT(2);
        delay(3);
        CLR(DOE(2))=0x3f0000 & ~mask;
        if (j!=6) CLR(DOE(4))=256;
        delay(32);
        unsigned low=REG(DIN(4))&0xdf;
        SET(out)=mask;
        delay(j==5?100:24);
        unsigned high=REG(DIN(4))&0xdf;
        levels[j]=low;
        levels[8+j]=high;
        rows[j]=high&~low;
        unsigned ok=j!=5 || (REG(DIN(2))&C5);
        CLR(out)=mask;
        SET(DOE(2))=0x3f0000;
        SET(DOE(4))=256;
        if (!ok) { inhibit=1; return 0; }
    }
    delay(2);
    if (!idle5()) { inhibit=1; return 0; }
    return 1;
}

int sd_column_init(void) {
    Sector a,b;
    if (!idle5() || !sd_read(0,&a) || a.data[510]!=85 || a.data[511]!=170) return 0;
    if (sd_column_sample()<0 || !sd_read(0,&b)) { inhibit=1; return 0; }
    for (unsigned i=0;i<128;i++)
        if (a.words[i]!=b.words[i]) { inhibit=1; return 0; }
    return 1;
}
int sd_write(uint32_t block,const Sector *sector) {
#ifdef COLUMN_BENCH
    (void)block; (void)sector;
    return 0;
#else
    return transfer(block,0,sector);
#endif
}
