// SPDX-License-Identifier: GPL-2.0-only
// Adapted for binar-y's bare-metal I2C/SAIF path on 2026-12-27.
// BU26154 register sequencing: Ayachika Kitazaki, brainux-audio 46c53ffe9ba8
// (source/brain-bu26154.c and testing/common-test3/source/brain-bu26154.c).
// Original Linux driver: Mingyang Li, tslmy/buildbrain. See docs/references.md.
#include "board.h"
#include "dma.h"
#define SCL (1u<<24)
#define SDA (1u<<25)
#define CLK 0x80040100u

// Keep the ring supplied during the long codec power and gain transactions.
// audio_stop handles errors outside I2C, never recursively from a GPIO edge.
static Machine *live_source;
static int wait_silent(unsigned interval) {
    unsigned begin=us();
    do {
        if (!dma_service(0)) return 0;
    } while (us()-begin<interval);
    return 1;
}

static void line(unsigned pin, int release) {
    dma_service(live_source);
    if (release) CLR(DOE(3))=pin;
    else SET(DOE(3))=pin;
    delay(5);
}

static int high(void) {
    line(SCL,1);
    unsigned t=us();
    while (!(REG(DIN(3))&SCL)) if (us()-t>1000) return 0;
    delay(5);
    return 1;
}
static int start(void) {
    line(SDA,1);
    if (!high() || !(REG(DIN(3))&SDA)) return 0;
    line(SDA,0);
    line(SCL,0);
    return 1;
}
static int stop(void) {
    line(SCL,0);
    line(SDA,0);
    int ok=high();
    line(SDA,1);
    return ok && (REG(DIN(3))&SDA);
}

static int bit(int release) {
    line(SDA,release);
    if (!high()) return -1;
    int b=!!(REG(DIN(3))&SDA);
    line(SCL,0);
    return b;
}
static int send(unsigned value) {
    for (unsigned i=128;i;i>>=1)
        if (bit(value&i)!=!!(value&i)) return 0;
    return bit(1)==0;
}
static __attribute__((noinline)) int wr(unsigned r, unsigned v) {
    int ok=start() && send(0x34) && send(r|1) && send(v);
    return stop() && ok;
}
static __attribute__((noinline)) int rd(unsigned r) {
    int ok=start() && send(0x34) && send(r&~1u) && start() && send(0x35);
    int v=0;
    for (int i=0;ok && i<8;++i) {
        int b=bit(1);
        if (b<0) ok=0;
        else v=v*2+b;
    }
    ok=ok && bit(1)==1;
    return stop() && ok?v:-1;
}

uint32_t codec_status, speaker_status;
static int identified, restore_needed;
static enum output active;

// Banked settings inherited from CE. Both routes set MAP1 DAC selection,
// then restore them on shutdown before a new route can start.
static struct {
    uint8_t map, reg, mask, value, saved;
} hp_settings[]={
    {1,0x20,0xff,0,0},     // analog bypass off
    {1,0x82,0xff,0x11,0},  // left DAC to both headphone inputs
    {2,0x04,0x04,0x04,0},  // headphone level shifter
    {2,0x20,0xff,0x04,0}   // charge pump
};
#define HP_COUNT (sizeof hp_settings/sizeof hp_settings[0])

static int apply_route(void) {
    for (unsigned i=0;i<HP_COUNT;++i) {
        if (!wr(0x1c,hp_settings[i].map)) return 0;
        int v=rd(hp_settings[i].reg);
        if (v<0) return 0;
        hp_settings[i].saved=v;
    }
    restore_needed=1;
    for (unsigned i=0;i<HP_COUNT;++i) {
        // Use a known DAC supply and digital path for both outputs.
        // The headphone amplifiers remain off for speaker playback.
        unsigned v=(hp_settings[i].saved & ~hp_settings[i].mask) | hp_settings[i].value;
        if (!wr(0x1c,hp_settings[i].map) || !wr(hp_settings[i].reg,v)) return 0;
    }
    return wr(0x1c,0);
}

static int restore_hp(void) {
    if (!restore_needed) return 1;
    int ok=1;
    for (unsigned i=0;i<HP_COUNT;++i) {
        if (!wr(0x1c,hp_settings[i].map) ||
            !wr(hp_settings[i].reg,hp_settings[i].saved)) ok=0;
    }
    if (!wr(0x1c,0)) ok=0;
    if (ok) restore_needed=0;
    return ok;
}

static int shutdown_codec(void) {
    // Never use MAP0 indexes on an unknown bank after a bus fault.
    if (!wr(0x1c,0)) return 0;
    int ok=wr(0x68,0x10);
    int old=rd(0x26);
    ok &= wr(0x26,old<0?0x04:(old&~2));
    // Remove HP amp power first, retaining HPVDD until both amps are off.
    if (!wr(0x20,0x0a)) return 0;
    ok &= wr(0x12,0);
    ok &= wr(0x22,0);
    ok &= wr(0x24,0);
    ok &= wr(0x20,0);
    ok &= restore_hp();
    return ok;
}

int audio_stop(void) {
    active=OFF;
    live_source=0;
    int ok=!identified || shutdown_codec() || shutdown_codec();
    if (ok) identified=0;
    ok &= dma_stop();
    CLR(DOE(3))=SCL|SDA;
    return ok;
}

static int gain_code(unsigned level) {
    // Keep 0xff unused. The last step is 2.5 dB, ending at -0.5 dB.
    return level==24?0xfe:(int)(0x6f+6*level);
}

// BU26154 p.72: speaker amp SPVOL=1 (+6 dB) set only with SPEN off.
// p.51: AVOL 7/8/9 = -6/-4/-2 dB. Up to SPK16 this cancels the
// extra amp gain. SPK17/18 change ONLY the analog volume.
// Keep the previous digital curve through SPK16. Compensate the
// 4 dB increase from AVOL 08 with eight half-dB steps through SPK14.
// Only SPK15/16 consume the remaining gain. Never write reserved PDATT.
static int analog_code(unsigned level) { return level<=16?7:7+(level-16); }
static int speaker_code(unsigned level) {
    if (level>=16) return 0xfe;
    if (!level) return 0x6f;
    if (level>=14) return 0xf6+4*(level-14);
    return gain_code(level+10)-8;
}
static int set_gain(int value) {
    if (value<0x6f || value>0xfe) return 0;
    return wr(0x3e,value) && rd(0x3e)==value;
}

static int adjust_gain(int code, Machine *source) {
    live_source=source;
    int ok=set_gain(code) && dma_service(source);
    live_source=0;
    if (!ok) audio_stop();
    return ok;
}

int hp_volume(unsigned level, Machine *source) {
    return active==HP && level<=HP_MAX && adjust_gain(gain_code(level),source);
}
int speaker_volume(unsigned level, Machine *source) {
    if (active!=SPK || level>SPK_MAX) return 0;
    int av=analog_code(level), pd=speaker_code(level);
    live_source=source;
    int ok=1;
    // Match readback, and avoid touching PDATT crossing levels 16-18.
    if ((int)(speaker_status&255)!=av) ok=wr(0x3a,av) && rd(0x3a)==av;
    if (ok && (int)((codec_status>>8)&255)!=pd) ok=set_gain(pd);
    ok=ok && dma_service(source);
    live_source=0;
    if (!ok) audio_stop();
    else {
        speaker_status=0x500u|av;
        codec_status=(codec_status&~0xff00u)|((unsigned)pd<<8);
    }
    return ok;
}

static int start_codec(enum output route,unsigned level,int capture) {
    if ((route!=SPK && route!=HP) || level>(route==SPK?SPK_MAX:HP_MAX)) return 0;
    if (identified && !audio_stop()) return 0;
    codec_status=speaker_status=0;
    dma_reset_stats();
    // Keep pad voltages and pulls inherited from CE. Refuse a stuck bus.
    CLR(DOE(3))=SCL|SDA;
    CLR(DOUT(3))=SCL|SDA;
    SET(MUX(7))=0xf0000;
    delay(20);
    if ((REG(DIN(3))&(SCL|SDA))!=(SCL|SDA) || rd(0x1c)!=0) return 0;
    int pcm=rd(0x60);
    if (pcm!=0x80 && pcm!=0xc0) return 0;
    identified=1;
    // Clear SPEN before changing SPMDSEL. Keep the DAC muted during routing.
    int old=rd(0x26);
    if (old<0 || !wr(0x68,0x10) || !wr(0x26,old&~2u)) goto fail;
    int power=rd(0x20);
    if (power<0 || !wr(0x20,power&0x3f)) goto fail;
    static const uint8_t init[][2]={
        {0x12,0},{0x1c,1},{0x84,4},{0x1c,0},{0x60,0x80},{0x62,0x80},
        {0x3a,2}
    };
    for (unsigned i=0;i<sizeof init/2;++i)
        if (!wr(init[i][0],init[i][1])) goto fail;

    if (capture) {
        if (!wr(0x26,4) || !wr(0x5a,0xe0) || !set_gain(gain_code(0))) goto fail;
    } else if (route==HP) {
        if (!apply_route() || !wr(0x26,0x04) || !set_gain(gain_code(level))) goto fail;
    } else if (!apply_route() || !wr(0x26,0x15) || !set_gain(speaker_code(level))) goto fail;

    CLR(MUX(7))=0xff00; // SAIF0 pads 3.20-23
    CLR(0x800401d0u)=1;
    REG(CLK)=0x10000|3082;
    if (!idle(CLK,1u<<29)) { tx_stats.fault=DMA_SETUP; goto fail; }
    if (!dma_start()) goto fail;
    static const uint8_t play[][2]={
        {0x12,0},{0x0c,1},{0,7},{0x0e,6},{0x60,0x80},{0x62,0x80},
        {0x64,0},{0x66,1},{0x58,0x20},{0x0c,5},
        {0x12,0},{0x20,9},{0x22,0},{0x24,6},{0x14,0x20},{0x68,0x10}
    };
    if (capture) {
        // brain-bu26154.c:340-385. Keep SPEN and HP power off throughout.
        for (unsigned i=0;i<10;i++) if (!wr(play[i][0],play[i][1])) goto fail;
        if (!wr(0x12,0) || !wr(0x20,13) || !wr(0x22,10) || !wr(0x24,0) ||
            !wr(0x14,0x20) || !wr(0x68,0) || !wait_silent(100000) ||
            !wr(0x20,14) || !wr(0x12,1) || !wait_silent(100000) ||
            rd(0x20)!=14 || rd(0x12)!=1 || rd(0x26)!=4) goto fail;
        return 1;
    }
    for (unsigned i=0;i<sizeof play/2;++i)
        if (!wr(play[i][0],play[i][1])) goto fail;
    if (!wait_silent(100000) || !wr(0x20,10) || !wr(0x12,2)) goto fail;
    // At nominal rate at least 68 periods elapse during the two waits.
    // Require continuous progress before enabling either amplifier.
    if (!wait_silent(100000)) goto fail;
    if (tx_stats.periods<60) { tx_stats.fault=DMA_STALL; goto fail; }
    if (route==HP) {
        // HPVDD has been high for >200 ms (datasheet Fig. 35 requires >=1 ms).
        int path=rd(0x26);
        if (path<0 || (path&0x0a) || !wr(0x20,0xca) || rd(0x20)!=0xca) goto fail;
    } else {
        // Reassert route after DSP init, with both HP amps off and DAC muted.
        if (!wr(0x1c,1) || !wr(0x82,0x11) || !wr(0x84,5) ||
            rd(0x82)!=0x11 || rd(0x84)!=5 || !wr(0x1c,0) ||
            !wr(0x26,0x15) || !wr(0x3a,analog_code(level)) || !set_gain(speaker_code(level)) ||
            !wr(0x20,10) || !wr(0x26,0x17) || !dma_service(0)) goto fail;
    }
    if (!dma_service(0) || !wr(0x68,0) || !dma_service(0)) goto fail;
    if (route==HP) {
        // Read back the final state, after the power-up sequence.
        int power=rd(0x20), path=rd(0x26), gain=rd(0x3e), mute=rd(0x68);
        codec_status=((unsigned)power<<24)|((unsigned)path<<16)|((unsigned)gain<<8)|(unsigned)mute;
        if (power!=0xca || path!=4 || gain!=gain_code(level) ||
            mute<0 || (mute&0x10) || !dma_service(0)) goto fail;
    } else {
        int power=rd(0x20), path=rd(0x26), gain=rd(0x3e), mute=rd(0x68);
        codec_status=((unsigned)power<<24)|((unsigned)path<<16)|((unsigned)gain<<8)|(unsigned)mute;
        if (power!=10 || path!=0x17 || gain!=speaker_code(level) || mute<0 || (mute&16) ||
            rd(0x3a)!=analog_code(level) || rd(0x12)!=2 || !dma_service(0)) goto fail;
        speaker_status=0x500u|analog_code(level);
    }
    dma_pcm_gain();
    active=route;
    return 1;
fail:
    audio_stop();
    return 0;
}

int audio_start(enum output route) { return audio_level(route,route==SPK?SPK_DEFAULT:HP_DEFAULT); }


int audio_level(enum output route,unsigned level) {
    return start_codec(route,level,0);
}

// A locally armed, fixed duration take. No USB start or input monitoring.
// SAIF0 supplies clocks and sends zeroes. SAIF1 is the I2S slave input.
// Keep the previous take intact if the stream stalls or has no AC signal.
static int16_t capture_scratch[2][PCM_POINTS] __attribute__((section(".samples")));
int mic_capture(void) {
    enum { RX=0x80046000u, SRC=0x80040110u, DIG=0x8001c000u };
    if (active!=OFF || !start_codec(HP,0,1)) return CUT_FAIL;
    unsigned mux=REG(MUX(7))&(3u<<20),clk=REG(SRC),share=REG(DIG)&(3u<<10);
    int result=CUT_FAIL;
    CLR(MUX(7))=3u<<20;
    CLR(DIG)=3u<<10; SET(DIG)=2u<<10;
    REG(SRC)=0x10000|3082;
    if (!idle(SRC,1u<<29)) goto done;
    SET(RX)=1u<<31; delay(5); CLR(RX)=1u<<31;
    if (!idle(RX,1u<<31)) goto done;
    CLR(RX)=1u<<30;
    if (!idle(RX,1u<<30)) goto done;
    REG(RX)=0x807;

    CLR(RX+0x10)=0x60;
    int lo[2]={32767,32767},hi[2]={-32768,-32768},sum[2]={0,0};
    unsigned start=us(),last=start;
    for (unsigned j=0;j<PCM_POINTS;j++) {
        uint32_t pair[2];
        for (unsigned k=0;k<2;k++) {
            while (!(REG(RX+0x10)&(1u<<4))) if (us()-last>5000) goto done;
            pair[k]=REG(RX+0x20);
            last=us();
        }
        if ((REG(RX+0x10)&0x60) || last-start>1600000) goto done;
        for (unsigned c=0;c<2;c++) {
            int a=(int16_t)(pair[0]>>(16*c)),b=(int16_t)(pair[1]>>(16*c));
            int x=(a+b)>>1;
            if (x<lo[c]) lo[c]=x;
            if (x>hi[c]) hi[c]=x;
            sum[c]+=x;
            capture_scratch[c][j]=x;
        }
        if (!(j&15) && !dma_service(0)) goto done;
    }
    if (last-start<1400000) goto done;
    unsigned c=hi[1]-lo[1]>hi[0]-lo[0];
    if (hi[c]-lo[c]<32) { result=CUT_SILENT; goto done; }
    result=CUT_TAKEN;
done:
    CLR(RX)=1;
    SET(RX)=1u<<30;
    CLR(DIG)=3u<<10; SET(DIG)=share;
    CLR(MUX(7))=3u<<20; SET(MUX(7))=mux;
    REG(SRC)=clk&~(1u<<29);
    if (!audio_stop()) return CUT_FAIL;
    if (result==CUT_TAKEN) {
        int dc=sum[c]/PCM_POINTS;
        for (unsigned j=0;j<PCM_POINTS;j++) {
            int x=capture_scratch[c][j]-dc;
            take_pcm[j]=x>32767?32767:x< -32768?-32768:x;
        }
    }
    return result;
}
