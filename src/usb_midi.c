// i.MX28 RM rev 2 ch.31: polled EHCI, one directly attached FS/HS device.
// Enumeration is synchronous and permitted only with playback and DMA off.
// Live traffic uses permanent async queue heads. No allocator, IRQ or hub.
#include "board.h"
#include "midi.h"
#include "perf.h"

#define USB 0x80080000u
#define PHY 0x8007c000u
#define U(off) REG(USB+(off))
#define PTR(p) ((uint32_t)(uintptr_t)(p))
enum {
    CMD=0x140, STS=0x144, INTR=0x148, LIST=0x158, TT=0x15c,
    PORT=0x184, MODE=0x1a8, RUN=1, ASE=32, ASS=1<<15,
    POWER=1<<12, RESET=1<<8, ACTIVE=128, ERRORS=0x7c, END=1,
    OUT=0, IN=1, SETUP=2, DATA1=1u<<31, MAX_CONFIG=1024
};

typedef struct { uint32_t next,alt,token,page[5]; } Transfer;
typedef struct {
    uint32_t link,endpoint,caps,current;
    Transfer overlay;
    uint32_t pad[4];
} Head;
_Static_assert(sizeof(Head)==64 && sizeof(Transfer)==32,"EHCI DMA layout");
typedef struct { unsigned number, size; } Pipe;
static volatile Head heads[2] __attribute__((aligned(64)));
static volatile Transfer td[3] __attribute__((aligned(32)));
static uint8_t setup[8] __attribute__((aligned(32)));
static uint8_t config[MAX_CONFIG] __attribute__((aligned(MAX_CONFIG)));
static uint32_t output[16] __attribute__((aligned(64)));
static uint8_t input[512] __attribute__((aligned(512)));
static Pipe pipe[2];
static unsigned speed,addr,packet,busy;
static uint32_t sent;

static int connected(void) {
    unsigned p=U(PORT);
    return (p&0x15)==5 && !(U(STS)&(1u<<4));
}

static void endpoint(unsigned i,unsigned number,unsigned size,unsigned ctl,unsigned next) {
    volatile Head *h=&heads[i];
    *h=(Head){0};
    h->link=PTR(&heads[next])|2;
    h->endpoint=addr|(number<<8)|(speed<<12)|(ctl<<14)|((!i)<<15)|
        (size<<16)|((ctl && !speed)<<27)|(4u<<28);
    // Root port uses embedded TT at hub address 0, RM 31.2.6.4.1.4.
    h->caps=(1u<<30)|(!speed?1u<<23:0);
    h->overlay.next=h->overlay.alt=END;
}

static void transfer(unsigned i,unsigned pid,void *p,unsigned bytes,unsigned dt,unsigned next) {
    // All DMA buffers fit within individual 4 KiB pages.
    td[i]=(Transfer){next,END,(bytes<<16)|dt|(3<<10)|(pid<<8)|ACTIVE,{PTR(p)}};
}

static int schedule(void) {
    U(LIST)=PTR(heads);
    dma_publish();
    U(CMD)=RUN|ASE;
    unsigned start=us();
    while (!(U(STS)&ASS)) if (us()-start>=50000) return 0;
    return 1;
}

// Standard requests only. IN data may end with a short packet, hence the
// alternate link to DATA1 status. Quiesce the list before rewriting EP0.
static int control(unsigned type,unsigned req,unsigned value,unsigned bytes) {
    setup[0]=type; setup[1]=req; setup[2]=value; setup[3]=value>>8;
    setup[4]=setup[5]=0; setup[6]=bytes; setup[7]=bytes>>8;
    endpoint(0,0,packet,1,0);
    transfer(0,SETUP,setup,8,0,PTR(&td[bytes?1:2]));
    if (bytes) {
        transfer(1,IN,config,bytes,DATA1,PTR(&td[2]));
        td[1].alt=PTR(&td[2]);
    }
    transfer(2,bytes?OUT:IN,0,0,DATA1,END);
    heads[0].overlay.next=PTR(td);
    if (!schedule()) return 0;
    unsigned start=us();
    while (td[2].token&ACTIVE) {
        if (!connected() || (heads[0].overlay.token&ERRORS) ||
            us()-start>=400000) return 0;
    }
    U(CMD)=RUN;
    if (!idle(USB+STS,ASS) || !connected()) return 0;
    for (unsigned i=0;i<3;++i) {
        if (i==1 && !bytes) continue;
        if (td[i].token&(ACTIVE|ERRORS|0x7fff0000)) return 0;
    }
    return 1;
}

static unsigned le16(const uint8_t *p) { return p[0]|(p[1]<<8); }
static int valid_size(unsigned size) {
    return size==8 || size==16 || size==32 || size==64;
}

// Choose the first alternate-zero MIDIStreaming interface with a bulk OUT,
// falling back to an input-only controller. Never combine separate interfaces.
static int parse(unsigned total) {
    if (total<9 || config[0]!=9 || config[1]!=2 || !config[5] || le16(config+2)!=total) return 0;
    Pipe found[2]={{0}};
    pipe[0]=pipe[1]=(Pipe){0};
    int stream=0;
    for (unsigned i=9;;) {
        uint8_t *d=config+i;
        if (i!=total && (total-i<2 || d[0]<2 || d[0]>total-i)) return 0;
        if (i==total || d[1]==4) {
            if (stream && !pipe[OUT].size && (found[OUT].size || !pipe[IN].size)) {
                pipe[OUT]=found[OUT]; pipe[IN]=found[IN];
            }
            if (i==total) break;
            if (d[0]<9) return 0;
            found[0]=found[1]=(Pipe){0};
            stream=!d[3] && d[5]==1 && d[6]==3 && !d[7];
        } else if (stream && d[1]==5) {
            if (d[0]<7) return 0;
            if ((d[3]&3)==2) {
                unsigned dir=d[2]>>7,size=le16(d+4);
                if ((d[2]&112) || !(d[2]&15) || (speed?size!=512:!valid_size(size))) return 0;
                if (!found[dir].size) found[dir]=(Pipe){d[2]&15,size};
            }
        }
        i+=d[0];
    }
    return pipe[OUT].size || pipe[IN].size;
}

static int enumerate(void) {
    speed=(U(PORT)>>26)&3;
    if (speed!=0 && speed!=2) return 0;
    if (speed) SET(PHY+0x30)=2;
    addr=0;
    packet=speed?64:8;
    if (!control(128,6,256,8) || config[0]!=18 || config[1]!=1 ||
        !valid_size(config[7]) || (speed && config[7]!=64)) return 0;
    packet=config[7];
    if (!control(0,5,1,0)) return 0;
    delay(3000);
    addr=1;
    if (!control(128,6,256,18) || config[0]!=18 || config[1]!=1 ||
        config[4]==9 || !config[17] || config[7]!=packet) return 0;
    if (!control(128,6,512,9)) return 0;
    unsigned n=le16(config+2);
    if (n<9 || n>MAX_CONFIG || !control(128,6,512,n) || !parse(n)) return 0;
    return control(0,9,config[5],0);
}

// The idle QH has a terminated next pointer. Publish only that pointer,
// leaving endpoint toggle state under EHCI ownership across transactions.
static void submit(unsigned dir,unsigned bytes) {
    unsigned h=dir && pipe[OUT].size;
    transfer(dir,dir,dir?(void *)input:(void *)output,bytes,0,END);
    dma_publish();
    heads[h].overlay.next=PTR(&td[dir]);
    dma_publish();
}

static void stop(Machine *m,unsigned state) {
    U(CMD)=0;
    CLR(PHY+0x30)=2;
    m->midi=state;
    m->learn=0;
    if (m->monitor_key) m->monitor_key=m->audition_note=0;
    m->ports=busy=0;
    m->tx=(MidiOut){0};
}

// Also called between drawing spans. OUT never waits for an ACK. A stuck
// endpoint cannot hold up an audio refill or replay old notes on reconnect.
int usb_midi_send(Machine *m) {
    if (!(m->ports&MIDI_TX)) return 0;
    MidiOut *q=&m->tx;
    if (q->overflow) {
        if (monitor.active) {
            ++report.overflow;
            monitor.warning=3;
        }
        goto fault;
    }
    if (busy) {
        unsigned token=td[OUT].token;
        if (token&ACTIVE) {
            if (us()-sent>100000) goto fault;
            return 0;
        }
        if (token&(ERRORS|0x7fff0000)) goto fault;
        busy=0;
    }
    if (q->count) {
        unsigned n=0;
        while (q->count && n<16 && 4*n<pipe[OUT].size) {
            output[n++]=q->packet[q->rd];
            q->rd=(q->rd+1)&(EVENTS-1);
            --q->count;
        }
        submit(OUT,n*4);
        sent=us();
        busy=1;
    }
    return 0;
fault:
    stop(m,MIDI_ERROR);
    return 1;
}

int usb_reset(void) {
    if (!(REG(0x80040010u)&(1u<<31))) return 0;
    SET(0x80040000u)=1u<<18;
    CLR(0x8001c000u)=4;
    SET(PHY+0x30)=1u<<31;
    delay(10);
    CLR(PHY+0x30)=3u<<30;
    if (!idle(PHY+0x30,3u<<30)) return 0;
    REG(PHY)=0;
    SET(PHY+0x30)=3u<<14;
    delay(10);
    U(CMD)=0;
    U(CMD)=2;
    if (!idle(USB+CMD,2)) return 0;
    return 1;
}

void usb_midi_toggle(Machine *m) {
    if (m->playing) return;
    if (m->midi==MIDI_ERROR) { m->midi=MIDI_OFF; return; }
    if (m->midi) {
        if (m->tx.preview) midi_stop(m);
        unsigned start=us();
        while (busy || m->tx.count) {
            if (us()-start>150000) { stop(m,MIDI_ERROR); return; }
            if (usb_midi_send(m)) return;
        }
        stop(m,MIDI_OFF);
        return;
    }
    m->notice=NORMAL;
    m->midi=MIDI_ERROR;
    if (!usb_reset()) return;
    U(MODE)=3;
    if ((U(MODE)&3)!=3) goto fail;
    U(INTR)=0;
    U(TT)=0;
    U(STS)=U(STS);
    U(CMD)=RUN;
    // Controller port enable only. Brain needs an externally powered OTG
    // adapter. Do not switch a board GPIO or change charger settings.
    U(PORT)=POWER;
    m->midi=MIDI_WAIT;
    unsigned start=us();
    while (!(U(PORT)&1)) if (us()-start>=500000) goto fail;
    delay(100000);
    U(PORT)=POWER|RESET;
    // Unlike generic EHCI, PR self-clears on this controller (RM 31.3).
    if (!idle(USB+PORT,RESET)) goto fail;
    delay(15000);
    if (!connected() || !enumerate()) goto fail;
    if (pipe[OUT].size) endpoint(0,pipe[OUT].number,pipe[OUT].size,0,!!pipe[IN].size);
    if (pipe[IN].size) endpoint(!!pipe[OUT].size,pipe[IN].number,pipe[IN].size,0,0);
    if (!schedule()) goto fail;
    if (pipe[IN].size) submit(IN,pipe[IN].size);
    m->ports=(pipe[OUT].size?MIDI_TX:0)|(pipe[IN].size?MIDI_RX:0);
    m->midi=MIDI_LINK;
    return;
fail:
    stop(m,MIDI_ERROR);
}

int usb_midi_poll(Machine *m) {
    if (m->midi!=MIDI_LINK) return 0;
    if (!connected()) { stop(m,MIDI_ERROR); return 1; }
    if (usb_midi_send(m)) return 1;
    if (!(m->ports&MIDI_RX)) return 0;
    unsigned token=td[IN].token;
    if (token&ACTIVE) return 0;
    unsigned left=(token>>16)&32767;
    if ((token&ERRORS) || left>pipe[IN].size) { stop(m,MIDI_ERROR); return 1; }
    int changed=midi_receive(m,input,pipe[IN].size-left);
    submit(IN,pipe[IN].size);
    return changed;
}
