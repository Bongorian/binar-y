// i.MX28 RM rev.2 11.6, 11.12, 38.2.2. This supervisor can only STOP
// an inherited charge cycle. Never re-enable it, alter the 4P2 rail,
// change charge limits or use raw external ADC codes as temperatures.
#include "board.h"

#define ADC 0x80050000u
#define CHARGE 0x80044030u
#define STS 0x800440c0u
#define OFF_BIT (1u<<16)
#define PAIR 0x30u
enum { IDLE, WATCH, EXTERNAL_STOP, CHARGE_END, LOST_5V, HOT, BAD_SENSOR,
       TIMEOUT, HIGH_VOLTAGE, BAD_CONFIG, WRITE_FAILED };
static struct {
    unsigned state, start, prev, elapsed, age, last_status, low, active;
    unsigned count, errors, raw8, raw9, saved_map, saved_ctrl, samples;
    int temp, peak;
} p;

// Development probe. Raw codes only. No pin bias, no temperature inference.
static struct {
    unsigned pending, last, seq, raw, failed, ctrl, at, since;
} ext;
void power_candidates(uint32_t *v) {
    v[0]=0x31434441;
    v[1]=ext.seq;
    v[2]=ext.raw;
    v[3]=ext.failed;
    v[4]=REG(ADC+0x20);
    v[5]=REG(ADC+0x40);
    v[6]=ext.ctrl;
    v[7]=ext.at;
    v[8]=p.prev;
    ext.pending=1;
}
#ifdef RAM_TRIAL
// H7800: CE REG00.BIN shows CTRL2[9:0]=0x107 for ~10ms on
// GetSystemPowerStatusEx2. Sensor excitation only, no battery control.
static struct {unsigned pending, last, seq, raw, failed, at, pulse;} ntc;
void power_ntc(uint32_t *v,unsigned trigger) {
    v[0]=0x3143544e; v[1]=ntc.seq; v[2]=ntc.raw; v[3]=ntc.failed;
    v[4]=p.prev-ntc.at; v[5]=ntc.pulse; v[6]=REG(ADC+0x20);
    if (trigger && !ntc.pending && p.prev-ntc.last>=1000000) ntc.pending=1;
}
#endif
static void stop_charge(unsigned why) {
    // Atomic SET alias, never read-modify-write PMU.
    if (!(REG(CHARGE)&OFF_BIT)) SET(CHARGE)=OFF_BIT;
    p.state=(REG(CHARGE)&OFF_BIT)?why:WRITE_FAILED;
}
static void release_adc(void) {
#ifdef RAM_TRIAL
    if (p.active>=5) CLR(ADC+0x20)=0x107;
#endif
    CLR(ADC+0x10)=PAIR;
    CLR(ADC+0x140)=0xff0000;
    SET(ADC+0x140)=p.saved_map;
    if (p.active>=3) CLR(ADC+0x20)=0x30000000;
    SET(ADC+0x20)=p.saved_ctrl;
    p.active=0;
}
void power_release(void) {
    if (p.active) {
        CLR(ADC)=PAIR;
        release_adc();
    }
}
static int reserve_adc(unsigned external) {
    // Virtual channels 6 and 7 belong to touch and battery. Leave any
    // existing sequencer, comparator, accumulated sample and IRQ alone.
    if (REG(ADC)&(0xc0000000|PAIR) || REG(ADC+0x10)&(PAIR<<16)) return 0;
    for (unsigned i=0xd0;i<=0x100;i+=16)
        if (REG(ADC+i)&(PAIR<<24)) return 0;
    for (unsigned i=0x150;i<=0x160;i+=16) {
        unsigned r=REG(ADC+i);
        if ((r&1u<<24) && (PAIR&(1u<<((r>>20)&7)))) return 0;
    }
    if ((REG(ADC+0x90)|REG(ADC+0xa0))&0x3f000000u) return 0;
    p.saved_map=REG(ADC+0x140)&0xff0000;
    p.saved_ctrl=REG(ADC+0x20)&0x30008000;
    if (external==1) SET(ADC+0x20)=0x30000000;
    else CLR(ADC+0x20)=0x30008000;
    CLR(ADC+0x140)=0xff0000;
    SET(ADC+0x140)=external==2?0:external?0x600000:0x980000;
    CLR(ADC+0x10)=PAIR;
    p.active=external==2?5:external?3:1;
    return 1;
}
void power_poll(unsigned now) {
    if (!p.prev && !p.samples) ext.ctrl=REG(ADC+0x20);
    unsigned dt=now-p.prev;
    if (dt<500) return;
    p.prev=now;
    if (p.state==WATCH) {
        p.age+=dt;
        if (p.age>=1000000) {
            p.elapsed+=p.age/1000000;
            p.age%=1000000;
        }
    }
    unsigned supply=REG(STS), charge=REG(CHARGE);
    if (p.state==IDLE && !(charge&OFF_BIT) && (charge&63) && (supply&2))
        p.state=WATCH;
    if (p.state==WATCH) {
        if (charge&OFF_BIT) p.state=EXTERNAL_STOP;
        else if ((supply&0x32)!=0x22) stop_charge(LOST_5V);
        else if ((charge&(1u<<19)) || !(charge&0xf00) || !(charge&63)) stop_charge(BAD_CONFIG);
        else if (p.elapsed>=5*3600) stop_charge(TIMEOUT);
        else if ((REG(ADC+0x130)&(1u<<20)) && ((REG(0x800440e0u)>>16)&1023)>=525)
            stop_charge(HIGH_VOLTAGE);
        else if (now-p.last_status>=1000000) {
            p.last_status=now;
            p.low=(supply&(1u<<11))?0:p.low+1;
            if (p.low>=3) stop_charge(CHARGE_END);
        }
    }
    if (p.state>=EXTERNAL_STOP && !(REG(CHARGE)&OFF_BIT)) stop_charge(p.state);
#ifdef RAM_TRIAL
    if (p.active>=5) {
        unsigned width=now-ntc.last;
        if (width>=15000 || (REG(ADC+0x20)&0x3ff)!=0x107) {
            power_release();
            ++ntc.failed;
        } else if (p.active==5) {
            if (width>=9500) { SET(ADC)=0x10; p.active=6; }
        } else if (REG(ADC+0x10)&0x10) {
            ntc.raw=REG(ADC+0x90)&4095;
            release_adc();
            ntc.pulse=width;
            ntc.at=now;
            ++ntc.seq;
        }
        return;
    }
#endif
    if (p.active>=3) {
        if (now-ext.since>=20000) {
            ++ext.failed;
            power_release();
        } else if (p.active==3) {
            SET(ADC)=PAIR;
            p.active=4;
        } else if ((REG(ADC+0x10)&PAIR)==PAIR) {
            ext.raw=(REG(ADC+0x90)&4095)|((REG(ADC+0xa0)&4095)<<16);
            ext.at=now;
            ++ext.seq;
            release_adc();
        }
        return;
    }
    if (!p.active) {
        if (now-p.start<50000) return;
        p.start=now;
        if (reserve_adc(0)) return;
    } else if (p.active==1) {
        SET(ADC)=PAIR;
        p.active=2;
        return;
    } else if ((REG(ADC+0x10)&PAIR)==PAIR) {
        p.raw8=REG(ADC+0x90)&0xfff;
        p.raw9=REG(ADC+0xa0)&0xfff;
        release_adc();
        // (CH9 - CH8) * 1.012 / 4 in kelvin. Telemetry in millidegrees C.
        int t=((int)p.raw9-(int)p.raw8)*253-273150;
        if (p.raw8 && p.raw9<4095 && t>=-40000 && t<=125000) {
            if (!p.samples || t>p.peak) p.peak=t;
            p.temp=t;
            ++p.samples;
            p.errors=0;
            if (p.state==WATCH && t>=70000) stop_charge(HOT);
            // Only in the gap after a valid die conversion. Physical input
            // 6 via virtual 5 leaves touch (virtual 6) and battery (7) alone.
#ifdef RAM_TRIAL
            if (ntc.pending) {
                ntc.pending=0;
                ntc.last=now;
                // No button mode, source, scheduled conversion or IRQ on ADC0.
                if ((REG(ADC+0x20)&0x3ff) || (REG(ADC)&0x01000001) ||
                    (REG(ADC+0x10)&0x10000) || !reserve_adc(2)) ++ntc.failed;
                else SET(ADC+0x20)=0x107;
                return;
            }
#endif
            if (ext.pending && now-ext.last>=500000) {
                ext.pending=0;
                ext.since=ext.last=now;
                if ((REG(ADC+0x20)&0x300) || !reserve_adc(1)) ++ext.failed;
            }
            return;
        }
    } else {
        if (now-p.start<20000) return;
        CLR(ADC)=PAIR;
        release_adc();
    }
    ++p.count;
    if (++p.errors>=3 && p.state==WATCH) stop_charge(BAD_SENSOR);
}
int charge_flow(void) {
    return p.state==WATCH && !p.low && (REG(STS)&0x832)==0x822 && !(REG(CHARGE)&OFF_BIT);
}
int power_charging(void) {
    return p.state==WATCH && p.samples && !p.active && !p.errors && !p.low;
}
void power_snapshot(uint32_t *v) {
    v[8]=0x32575042;
    v[9]=p.state;
    v[10]=p.temp;
    v[11]=p.peak;
    v[12]=p.samples;
    v[13]=p.count;
    v[14]=p.elapsed;
    v[15]=p.raw8|(p.raw9<<16);
}
