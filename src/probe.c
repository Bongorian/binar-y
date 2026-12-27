// i.MX28 RM rev 2, 31.2.6.6 and 31.3. Control-only, full-speed, USB0
// peripheral. Only RAM_TRIAL accepts a bounded firmware payload.
// 1209:0002 is a shared pid.codes test ID for private bench testing ONLY.
// It is not unique. Replace it before distributing or manufacturing devices.
#include "board.h"
#include "storage.h"

#define U(off) REG(0x80080000u+(off))
#define PTR(p) ((uint32_t)(uintptr_t)(p))
enum { CMD=0x140, STS=0x144, ADDR=0x154, LIST=0x158, MODE=0x1a8,
       SETUP=0x1ac, PRIME=0x1b0, FLUSH=0x1b4, STAT=0x1b8, COMPLETE=0x1bc,
       CTRL=0x1c0, EP0=0x10001, TRIP=1<<13, RESET=64 };

typedef struct { uint32_t next,token,page[5],reserved; } Dtd;
typedef struct {
    uint32_t caps,current;
    Dtd overlay;
    uint32_t setup[2],tail[4];
} Qh;
_Static_assert(sizeof(Qh)==64 && __builtin_offsetof(Qh,setup)==40,"USB dQH");
static volatile Qh qh[2] __attribute__((aligned(2048)));
static volatile Dtd td[2] __attribute__((aligned(32)));
static uint8_t reply[512] __attribute__((aligned(512)));
static Sector commit;
static uint32_t pending[2];
static int waiting;
#ifdef RAM_TRIAL
static unsigned receiving;
#endif
static uint32_t snapshot[104];
extern uint8_t matrix_samples[16];

void probe_commit(void) {
    if (report.state>=DONE) perf_header(&commit,&perf_payload,0,monitor.run_id);
}

int probe_open(void) {
    probe_commit();
    if (!usb_reset()) return 0;
    U(MODE)=2|8; // CM device, SLOM
    if ((U(MODE)&3)!=2) return 0;
    U(0x148)=0;
    U(0x184)=1u<<24; // PFSC
    U(ADDR)=0;
    for (int i=0;i<2;++i) {
        qh[i]=(Qh){.caps=(64u<<16)|(1u<<29)|(i?0:1u<<15)};
        qh[i].overlay.next=1;
    }
    dma_publish();
    U(LIST)=PTR(qh);
    U(STS)=U(STS);
    U(SETUP)=U(SETUP);
    U(COMPLETE)=U(COMPLETE);
    waiting=0;
    monitor.usb=1;
    U(CMD)=1;
    return 1;
}

void probe_close(void) {
    U(CMD)=0;
    monitor.usb=0;
}

static void prepare(unsigned dir,unsigned n) {
    td[dir]=(Dtd){.next=1,.token=(n<<16)|0x8080,.page={PTR(reply)}};
    qh[dir].overlay.next=PTR(&td[dir]);
    qh[dir].overlay.token=0;
}

static int respond(unsigned type,unsigned req,unsigned val,unsigned index,unsigned len) {
    static const uint8_t dev[]={18,1,0,2,0,0,0,64,9,18,2,0,0,13,0,1,0,1};
    // Allow the host to budget up to 500 mA for the entire device.
    // bMaxPower is in 2 mA units. No writes to charger or 4P2 controls.
    static const uint8_t cfg[]={9,2,18,0,1,1,0,192,250,9,4,0,0,0,255,0,0,0};
    static const uint8_t lang[]={4,3,9,4};
    static const uint8_t product[]={26,3,'b',0,'i',0,'n',0,'a',0,'r',0,'-',0,'y',0,' ',0,'P',0,'E',0,'R',0,'F',0};
    const void *src=0;
    unsigned n=0;
    uint8_t status[2]={0};
    uint32_t sample[16]={0};
#ifdef RAM_TRIAL
    if (type==64 && req==0x60 && monitor.usb==2 && !index && len==512 && trial_accept(val)) {
        receiving=val+1;
        prepare(0,512);
        dma_publish();
        U(PRIME)=1;
        return 1;
    }
    if (type==64 && req==0x61 && monitor.usb==2 && !len) {
        if (!trial_seal(val|(index<<16))) return 0;
    } else if (type==192 && req==0x62 && !index && !val && len==64 && trial_query(sample)) {
        src=sample; n=64;
    } else if (type==192 && req==0x63 && !index && len==512 && (src=trial_read(val))) {
        n=512;
    } else if (type==64 && req==0x64 && !index && !val && !len && trial_query(sample)) {
        trial_cancel();
    } else
#endif
    if (type==128 && req==6 && len) {
        if (val==256) { src=dev; n=sizeof dev; }
        else if (val==512) { src=cfg; n=sizeof cfg; }
        else if (val==768) { src=lang; n=sizeof lang; }
        else if (val==769) { src=product; n=sizeof product; }
        else return 0;
    } else if (index) return 0;
    else if (!type && req==5 && val<128 && !len) U(ADDR)=(val<<25)|(1u<<24);
    else if (!type && req==9 && val<=1 && !len) monitor.usb=1+val;
    else if (type==128 && req==8 && len==1) {
        status[0]=monitor.usb==2; src=status; n=1;
    } else if (type>=128 && type<=130 && !req && len==2) {
        status[0]=type==128; src=status; n=2;
    } else if (type==129 && req==10 && len==1) { src=status; n=1; }
    else if (type==1 && req==11 && !val && !len) { /* sole alternate */ }
    else if (type==192 && monitor.usb==2 && req==0x50 && len==64 && !val) {
        const Metrics *s=&report.all;
        uint32_t live[]={0x31505942,monitor.run_id,report.model,report.mode,report.state,
            report.stage,s->count,s->peak,s->gap,report.fault,report.overflow,
            monitor.fps,s->voices,monitor.last,us(),report.segments};
        __builtin_memcpy(sample,live,sizeof sample);
        src=sample; n=64;
    } else if (type==192 && monitor.usb==2 && req==0x57 && !val && len==64) {
        extern int diagnostic_keys(uint32_t *);
        if (!diagnostic_keys(sample)) return 0;
        src=sample; n=64;
#ifdef RAM_TRIAL
    } else if (type==192 && monitor.usb==2 && req==0x5a && len==64 && (val==0 || val==0x7800)) {
        extern int diagnostic_ntc(uint32_t *,unsigned);
        if (!diagnostic_ntc(sample,val)) return 0;
        src=sample; n=64;
#endif
    } else if (type==192 && monitor.usb==2 && req==0x5b && len==64 && !val) {
        eco_stats(sample);
        src=sample; n=64;
    } else if (type==192 && monitor.usb==2 && req==0x59 && len==64 && !val) {
        power_candidates(sample);
        src=sample; n=64;
    } else if (type==192 && monitor.usb==2 && req==0x58 && len==64 && !val) {
        sample[0]=0x31504d41;
        sample[1]=REG(0x80064000u);
        sample[2]=REG(0x80064010u);
        sample[3]=REG(0x80064020u);
        sample[4]=REG(0x80050140u);
        sample[5]=REG(0x80050150u);
        sample[6]=REG(0x80050160u);
        sample[7]=REG(0x800500d0u);
        sample[8]=REG(0x800500e0u);
        sample[9]=REG(0x800500f0u);
        sample[10]=REG(0x80050100u);
        sample[11]=codec_status; sample[12]=speaker_status;
        src=sample; n=64;
    } else if (type==192 && monitor.usb==2 && req==0x56 && len==64 && !val) {
        // Read-only PMU telemetry. This does not initiate a conversion or
        // program charging. BATTMONITOR can contain a stale software value.
        sample[0]=0x31575042; sample[1]=us();
        sample[2]=REG(0x800440c0u); sample[3]=REG(0x800440e0u);
        sample[4]=REG(0x80044030u); sample[5]=REG(0x80044010u);
        sample[6]=REG(0x80044080u); sample[7]=REG(0x80050130u);
        power_snapshot(sample);
        src=sample; n=64;
    } else if (type==192 && monitor.usb==2 && req==0x55 && len==416 && !val) {
        // One control transfer, one transport position, no inter-page polling.
        for (unsigned i=0;i<6;i++) if (!diag_status(snapshot+i*16,i)) return 0;
        snapshot[96]=diag_session;
        snapshot[97]=monitor.run_id;
        snapshot[98]=0;
#ifdef RAM_TRIAL
        snapshot[98]=1;
#endif
        snapshot[99]=0x31325942;
        if (snapshot[34]==12 && snapshot[1]==4) __builtin_memcpy(snapshot+100,matrix_samples,16);
        else if (snapshot[34]==13) diag_status(snapshot+100,6);
        else __builtin_memset(snapshot+100,0,16);
        src=snapshot; n=416;
    } else if (type==192 && monitor.usb==2 && req==0x52 && len==64 &&
               diag_status(sample,val)) {
        src=sample; n=64;
    } else if (type==192 && monitor.usb==2 && req==0x53 && len==512 &&
               diag_status(sample,0) && (src=trace_sector(val))) {
        n=512;
    } else if (type==64 && monitor.usb==2 && req==0x54 && !len && diag_command(val)) {
        // Status-only acknowledgment. No host-provided buffer.
    } else if (type==192 && monitor.usb==2 && req==0x51 && len==512 &&
               val<PERF_SIDE && report.state>=DONE && !diag_status(sample,0)) {
        src=val?perf_payload.bytes+(val-1)*512:commit.data;
        n=512;
    } else return 0;
    if (n>len) n=len;
    if (n) {
        __builtin_memcpy(reply,src,n);
        prepare(0,0); // OUT status
    }
    prepare(1,n); // IN data or zero-byte status
    dma_publish();
    U(PRIME)=n?EP0:1u<<16;
    return 1;
}

// Never wait on USB inside an audio refill. A busy endpoint is retired over
// successive foreground polls. A fresh SETUP supersedes an abandoned transfer.
void probe_poll(void) {
    if (U(STS)&RESET) {
#ifdef RAM_TRIAL
        receiving=0;
        trial_cancel();
#endif
        U(STS)=RESET;
        U(ADDR)=0;
        U(SETUP)=U(SETUP);
        U(COMPLETE)=U(COMPLETE);
        U(FLUSH)=EP0;
        monitor.usb=1;
        waiting=0;
        return;
    }
#ifdef RAM_TRIAL
    if (U(SETUP)&1) receiving=0;
    if (receiving && (U(COMPLETE)&1)) {
        U(COMPLETE)=1;
        unsigned block=receiving-1;
        receiving=0;
        if ((td[0].token&0x7fff00ffu) || !trial_block(block,reply)) {
            U(CTRL)|=EP0;
            return;
        }
        prepare(1,0);
        dma_publish();
        U(PRIME)=1u<<16;
        return;
    }
#endif
    if (U(SETUP)&1) {
        U(SETUP)=1;
        U(CMD)|=TRIP;
        pending[0]=qh[0].setup[0];
        pending[1]=qh[0].setup[1];
        if (!(U(CMD)&TRIP)) { waiting=0; return; }
        U(CMD)&=~TRIP;
        waiting=1;
    }
    if (!waiting || (U(PRIME)&EP0) || (U(FLUSH)&EP0)) return;
    if (U(STAT)&EP0) { U(FLUSH)=EP0; return; }
    waiting=0;
    U(COMPLETE)=EP0;
    U(CTRL)&=~EP0;
    uint32_t a=pending[0],b=pending[1];
    if (!respond(a&255,(a>>8)&255,a>>16,b&65535,b>>16)) U(CTRL)|=EP0;
}
