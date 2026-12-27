// i.MX28 RM 5.2.4, 23.4.11-13. IRQ/FIQ stay masked in CPSR.
// A periodic timer wakes the ARM without vectoring. Leave timer0 to U-Boot.
#include "board.h"
#define CPU 0x80040050u
#define IC 0x80000020u
#define RAW1 0x800000b0u
#define LINE 0x80000440u
#define ROT 0x80068000u
#define TIMER (ROT+0xa0)
#define COUNT (ROT+0xc0)
#define DONE (1u<<15)
#define IRQ50 (1u<<18)
#define FIQ (1u<<17)
#define WAIT (1u<<12)
#define MODE 0x40cbu
static unsigned state,old_ic,old_cpu,rests,elapsed,longest,shorts;
// No interrupt handlers in this image. Isolate only inherited normal IRQ
// routes for devices being polled. Never mask PMU, fault or FIQ sources.
static const unsigned char polled[]={10,16,17,18,19,20,21,22,23,24,25,28,38,48,49,51,58,59,80,81,82,83,84,85,86,92,93,94,95,122,123,124,125,126,127};
static unsigned routes[sizeof polled],used;
static void discover(void) {
    used=0;
    for (unsigned i=0;i<sizeof polled;i++) {
        unsigned reg=0x80000120u+16*polled[i];
        if ((REG(reg)&0x1c)==4) routes[used++]=reg;
    }
}
static void restore(void) {
    REG(LINE)=0;
    CLR(TIMER)=MODE;
    REG(COUNT)=0;
    dma_publish();
    CLR(TIMER)=DONE;
    if (!old_ic) CLR(IC)=FIQ;
    if (!old_cpu) CLR(CPU)=WAIT;
    dma_publish();
}
static int validate(void) {
    unsigned cpsr;
    __asm__ volatile ("mrs %0,cpsr" : "=r"(cpsr));
    if ((cpsr&0xc0)!=0xc0 || (REG(IC)&0xc0100000) || (REG(ROT)&0xc0000000) ||
        REG(LINE) || (REG(TIMER)&~DONE) || REG(COUNT) || (REG(RAW1)&IRQ50) ||
        (REG(CPU)&0x30000000)) return 2;
    old_ic=REG(IC)&FIQ;
    old_cpu=REG(CPU)&WAIT;
    CLR(TIMER)=DONE;
    REG(LINE)=0x14;
    SET(IC)=FIQ;
    REG(TIMER)=MODE;
    REG(COUNT)=8;
    unsigned result=3;
    for (int i=0;i<3;i++) {
        unsigned t=us();
        while (!(REG(RAW1)&IRQ50) && us()-t<700) {}
        unsigned delta=us()-t;
        if (delta<120 || delta>500 || !(REG(TIMER)&DONE)) goto out;
        CLR(TIMER)=DONE;
        dma_publish();
        if (REG(RAW1)&IRQ50) goto out;
    }
    if (REG(LINE)==0x14 && (REG(IC)&FIQ)) result=1;
out:
    restore();
    if (result==1) discover();
    return result;
}
void eco_rest(void) {
    if (state>1 || !power_charging()) return;
    if (!state) { state=validate(); return; }
    if ((REG(TIMER)&~DONE) || REG(LINE) || REG(COUNT)) {state=2;return;}
    CLR(TIMER)=DONE;
    REG(LINE)=0x14;
    SET(IC)=FIQ;
    REG(TIMER)=MODE;
    REG(COUNT)=8;
    SET(CPU)=WAIT;
    dma_publish();
    if ((REG(TIMER)&~DONE)!=MODE || !(REG(IC)&FIQ) || REG(LINE)!=0x14 ||
        !(REG(CPU)&WAIT) || REG(COUNT)!=8) {restore();state=4;return;}
    for (unsigned i=0;i<used;i++) CLR(routes[i])=4;
    unsigned irq=REG(IC)&(1u<<16);
    CLR(IC)=irq;
    dma_publish();
    unsigned t=us();
    __asm__ volatile ("mcr p15,0,%0,c7,c0,4\n\tnop" :: "r"(0) : "memory");
    unsigned dt=us()-t;
    SET(IC)=irq;
    for (unsigned i=0;i<used;i++) SET(routes[i])=4;
    restore();
    ++rests;
    elapsed+=dt;
    if (dt>longest) longest=dt;
    shorts=dt<40?shorts+1:0;
    if (dt>650 || shorts>=8) state=5;
}
void eco_stats(uint32_t *v) {
    v[0]=0x314f4345; v[1]=state; v[2]=rests; v[3]=elapsed; v[4]=longest;
    v[5]=REG(CPU); v[6]=REG(IC); v[7]=REG(ROT); v[8]=REG(TIMER);
    v[9]=REG(COUNT); v[10]=REG(LINE); v[11]=REG(RAW1); v[12]=us();
    v[13]=REG(0x800000a0u); v[14]=REG(0x800000c0u); v[15]=REG(0x800000d0u);
}
