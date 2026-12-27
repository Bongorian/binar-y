#include "machine.h"
#include "board.h"
#include "dma.h"
#include "ui.h"
#include "storage.h"
#include "midi.h"
#define LCD 0x80030000u
#define UART 0x80074000u

static Machine m;
static int model, dirty;
static enum output sound;
static unsigned volume=HP_DEFAULT;
static int playback_fault;

// tools/trace.py reads these fields in order. Never touch the card while
// the audio engine owns a DMA buffer. Each record is verified on readback.
enum { TR_BOOT=2, TR_MUTE_START, TR_MUTE_END, TR_HP_INIT, TR_HP_READY,
       TR_PLAY_START, TR_PLAY_END, TR_DONE, TR_FAULT, TR_LCD, TR_ON, TR_OFF };
enum { AUTO_WAIT=1, AUTO_MUTE, AUTO_HP, AUTO_PLAY, AUTO_DONE, AUTO_FAIL, AUTO_IO };
static unsigned automatic, trace_enabled, pending_log, frame_peak;
static unsigned logo_us, ready_us, scans5, fault5;
static unsigned mode, paint_us, paint_count;
static unsigned scan_peak, frame_gap, slow_frames, previous_frame, previous_scan, scan_count;
#include "live_keys.h"
static PadScan pads_live,scene_scan;
static unsigned cut_held, live_only, live_keys, live_last, live_contacts;
static int live_test(void) { return automatic==AUTO_PLAY && mode==13; }
static unsigned painting, sampling, sampling_time;
static uint64_t sampled_keys, rejected;
static StageHold stage_hold;
static PaintKeys paint_keys;
static void poll_stage(void);
static uint32_t started, sd_initial[3];

static int checkpoint(unsigned event,unsigned result) {
    if (!trace_enabled || sound>OFF) return 0;
    const uint32_t data[]={
        39,model,us(),m.storage,m.bpm,m.song.length,m.song.pos+1,m.song.pass+1,
        m.step+1,m.playing,(unsigned)sound,volume,tx_stats.fault,tx_stats.periods,
        tx_stats.max_render_us,tx_stats.longest_gap_us,report.all.late,report.draws,
        frame_peak,tx_stats.peak_pcm,sd_initial[0],sd_initial[1],sd_initial[2],REG(LCD),result,
        mode,tx_stats.low_water,tx_stats.render_us,paint_us,paint_count,
        report.all.voices,report.all.count,(unsigned)report.all.total,codec_status,scan_peak,frame_gap,slow_frames,scan_count,tx_stats.retries,tx_stats.start_status,logo_us,ready_us,scans5,fault5,
        pads_live.total,pads_live.chords,pads_live.largest,pads_live.ambiguous,pads_live.max_us,
        pads_live.hits[0],pads_live.hits[1],pads_live.hits[2],pads_live.hits[3],
        pads_live.hits[4],pads_live.hits[5],pads_live.hits[6],pads_live.hits[7],
        pads_live.hits[8],pads_live.hits[9],pads_live.hits[10],pads_live.hits[11],
        pads_live.hits[12],pads_live.hits[13],pads_live.hits[14],pads_live.hits[15],
        live_log.hits[0],live_log.hits[1],live_log.hits[2],live_log.hits[3],
        live_log.hits[4],live_log.hits[5],live_log.hits[6],live_log.hits[7],
        live_log.applied,live_log.last,live_log.flips,live_log.flip_mask,
        live_log.touches,live_log.tap,live_log.bars,live_log.bad,scene_scan.max_us
    };
    trace_enabled=trace_write(event,data,sizeof data/sizeof *data);
    return trace_enabled;
}

static void log_uart(const char *s) {
    if (REG(0x80040080u)&(1u<<31)) return; // UART clock gated
    while (*s) {
        if (!idle(UART+0x18,32)) return;
        REG(UART)=*s++;
    }
}

static void log_uint(uint32_t v) {
    char digits[11];
    char *p=digits+10;
    *p=0;
    do { *--p='0'+v%10; v/=10; } while (v);
    log_uart(p);
}

// Only print statistics after stopping. UART waits must not delay a refill.
static void report_dma(void) {
    log_uart("periods=");
    log_uint(tx_stats.periods);
    log_uart(" max_gap_us=");
    log_uint(tx_stats.longest_gap_us);
    log_uart(" max_render_us=");
    log_uint(tx_stats.max_render_us);
    log_uart("\r\n");
}

static void report_fault(void) {
    static char msg[]="DMA D0\r\n";
    msg[5]='0'+(char)tx_stats.fault;
    log_uart(tx_stats.fault?msg:"CODEC error\r\n");
    report_dma();
}

static Machine *source(void) {
    return monitor.active && report.mode!=PERF_LIVE?&bench:&m;
}

static void finish(unsigned state) {
    if (sound==FAULT) {
        perf_fault(tx_stats.fault?tx_stats.fault:7);
        if (m.playing) playback_fault=1;
    }
    if (!automatic) pending_log=sound==FAULT?TR_FAULT:TR_OFF;
    perf_finish(state);
    if (monitor.usb && !automatic) probe_commit();
    dirty=1;
}

static void stop_output(unsigned state) {
    sound=audio_stop()?OFF:FAULT;
    finish(state);
}

void service(void) {
    if (painting && !sampling && us()-sampling_time>=3000) poll_stage();
    if ((m.ports & MIDI_TX) && (m.tx.count || m.tx.overflow) && usb_midi_send(&m)) dirty=1;
    if (sound>OFF && !dma_service(source())) {
        sound=FAULT;
        audio_stop();
        finish(FAILED);
        report_fault();
    }
}

// Command gate exists only during the explicitly armed USB bench session.
// The foreground owns transport changes, never an endpoint handler.
static unsigned queued_test, single_phase, restore_editor;
#ifdef COLUMN_BENCH
static int bench_cmd(unsigned);
static int bench_status(uint32_t *,unsigned);
#endif
uint32_t diag_session;
#ifdef RAM_TRIAL
static void idle_panel(unsigned now,int busy);
#include "trial.inc"
int diagnostic_ntc(uint32_t *v,unsigned trigger) {
    extern void power_ntc(uint32_t *,unsigned);
    if (model!=5 || automatic!=AUTO_DONE || queued_test || received || sound!=OFF || m.playing) return 0;
    power_ntc(v,trigger);
    return 1;
}
#endif
int diag_command(unsigned command) {
#ifdef RAM_TRIAL
    if (received) return 0;
#endif
#ifdef COLUMN_BENCH
    return bench_cmd(command);
#endif
    if (live_only && command!=5 && command!=13) return 0;
    if (!automatic || !command || command>21 || (command>=12 && (!m.column5 || model!=5)) || m.midi || monitor.usb!=2) return 0;
    if (command!=5 && (automatic<AUTO_DONE || !trace_enabled || queued_test)) return 0;
    queued_test=command;
    return 1;
}
int diag_status(uint32_t *v,unsigned page) {
#ifdef COLUMN_BENCH
    return bench_status(v,page);
#endif
    if (automatic && page==8 && mode==13) {
        v[0]=paint_keys.events; v[1]=paint_keys.drops;
        v[2]=paint_keys.length; v[3]=touch.bridged;
        return 1;
    }
    if (automatic && page==7 && mode==13) {
        uint32_t ui[16]={us(),m.fx_page,m.play.page,m.track+1,m.fx.enabled,
            m.fx.send[m.track],m.fx.steps,m.fx.feedback,m.fx.drive,m.fx.comp,
            m.fx.bypass,m.play.mode,m.play.active,live_keys,live_last,live_contacts};
        __builtin_memcpy(v,ui,sizeof ui);
        return 1;
    }
    if (!automatic || (page>5 && !(page==6 && mode==13))) return 0;
    if (page==5 && mode==13) {
        _Static_assert(sizeof live_log==64,"USB live counters");
        __builtin_memcpy(v,&live_log,64);
        return 1;
    }
    if (page==6 && mode==13) {
        v[0]=m.scenes.pending; v[1]=m.scenes.current;
        v[2]=scene_scan.max_us; v[3]=m.scenes.used|(touch.x<<8)|(touch.y<<16)|(touch.down<<24)|
            (!!touch.error<<25)|(m.song.mode<<26)|(m.device.calibrated<<27);
        return 1;
    }
    if (page>=3) {
        unsigned info[16]={0x31315942,pads_live.previous,pads_live.held,pads_live.total,
            pads_live.chords,pads_live.largest,pads_live.ambiguous,pads_live.max_us,
            pads_live.last_edge,pads_live.last_us,scans5,fault5,m.muted,scan_count,scan_peak,0};
        for (int i=0;i<8;i++) if (m.song.mode ? m.tracks[i].reverse_next : m.tracks[i].next!=m.tracks[i].slot) info[15]|=1u<<i;
        __builtin_memcpy(v,page==3?info:page==4?pads_live.hits:pads_live.sampled,64);
        return 1;
    }
    uint32_t live[]={0x31315942,automatic,us(),model,m.playing,m.song.pos+1,
        m.song.pass+1,m.step+1,sound,volume,tx_stats.periods,tx_stats.fault,
        tx_stats.max_render_us,tx_stats.longest_gap_us,frame_peak,tx_stats.peak_pcm};
    uint32_t detail[]={0x31315942,m.storage,m.bpm,m.song.length,m.muted,m.voices,
        report.all.count,report.all.late,report.draws,report.scan,report.key,
        sd_initial[0],sd_initial[1],sd_initial[2],REG(LCD),trace_enabled};
    uint32_t timing[16]={0x31315942,39,mode,DMA_DEPTH,tx_stats.low_water,
        tx_stats.render_us,paint_us,paint_count,report.all.voices,(unsigned)report.all.total,codec_status,scan_peak,frame_gap,slow_frames,scan_count,tx_stats.retries};
    __builtin_memcpy(v,page==2?timing:page?detail:live,64);
    return 1;
}

// Exercise the regular playback, drawing and DMA paths with the amp at
// digital mute. Only an explicitly armed file starts this once.
static void auto_step(void) {
    static const unsigned times[]={0,1000000,3000000,500000,5000000};
    if (queued_test) {
        unsigned cmd=queued_test;
        queued_test=0;
        if (cmd==5) {
            if (sound>OFF) stop_output(STOPPED);
            if (m.playing) edit(&m,1u<<V);
            if (restore_editor) {
                restore_editor=0;
                unsigned ok=m.column5;
                __builtin_memcpy(&m,&bench,sizeof m);
                m.column5=ok;
            }
            automatic=checkpoint(TR_OFF,5)?AUTO_DONE:AUTO_IO;
            dirty=1;
            return;
        }
        if (sound==FAULT && audio_stop()) {
            sound=OFF;
            dma_reset_stats();
        }
        automatic=AUTO_WAIT;
        mode=cmd;
        pads_live=scene_scan=(PadScan){0};
        live_log=(LiveLog){0};
        paint_keys=(PaintKeys){0}; touch.bridged=0;
        cut_held=live_keys=live_last=live_contacts=0;
        restore_editor=1;
        __builtin_memcpy(&bench,&m,sizeof m);
        // Rehearse the song even if the saved editor was GRID.
        if ((mode==8 || mode>=13) && m.song.length) {
            m.song.pos=m.song.pass=0;
            m.song.loop=1;
            if (!m.song.mode) edit(&m,1u<<SYMBOL);
        }
        single_phase=cmd>=6?AUTO_PLAY:cmd==1?0:cmd;
        started=us()-times[AUTO_WAIT];
    }
    if (!automatic || automatic>=AUTO_DONE) return;
    int failed=sound==FAULT;
    // 6 synth only, 7 normal display, 8 full song muted, 9..11 full song HP 08/12/16.
    unsigned duration=times[automatic];
    if (automatic==AUTO_PLAY && mode>=6) duration=(mode==14 || (mode>=16 && mode<=20))?20000000u:mode==12?170000000u:mode>=8?180000000u:12000000u;
    if (!failed && us()-started<duration) return;
    unsigned next=single_phase?(automatic==AUTO_WAIT?single_phase:AUTO_DONE):automatic+1;
    if (automatic==AUTO_MUTE || automatic==AUTO_PLAY) {
        if (!m.playing || (!m.step && !m.song.pass && !m.song.pos && !m.tick)) failed=1;
        if (automatic==AUTO_PLAY && (!report.all.count || !tx_stats.peak_pcm)) failed=1;
    }
    if (sound>OFF) stop_output(STOPPED);
    if (sound==FAULT) failed=1;
    if (failed) {
        checkpoint(TR_FAULT,automatic);
        next=AUTO_FAIL;
    } else if (automatic!=AUTO_WAIT) {
        checkpoint(automatic==AUTO_MUTE?TR_MUTE_END:automatic==AUTO_HP?TR_HP_READY:TR_PLAY_END,automatic);
    }
    if (m.playing) edit(&m,1u<<V);
    if (restore_editor && (next>=AUTO_DONE || !trace_enabled)) {
        restore_editor=0;
        unsigned ok=m.column5;
        __builtin_memcpy(&m,&bench,sizeof m);
        m.column5=ok;
    }
    playback_fault=0;
    if (!trace_enabled) next=AUTO_IO;
    else if (!failed) {
        unsigned event=next==AUTO_MUTE?TR_MUTE_START:next==AUTO_HP?TR_HP_INIT:
            next==AUTO_PLAY?TR_PLAY_START:TR_DONE;
        if (!checkpoint(event,0)) next=AUTO_IO;
    }
    if (next==AUTO_HP || next==AUTO_PLAY) {
        perf_begin(model,PERF_LIVE);
        volume=(mode==11 || mode==13)?16:mode==10?12:mode==9?HP_DEFAULT:0;
        enum output target=mode>=14?SPK:HP;
        if (target==SPK) volume=mode==21?16:mode>=19?mode-2:SPK_DEFAULT+2*(mode-14);
        sound=audio_level(target,volume)?target:FAULT;
        if (sound==FAULT) finish(FAILED);
    }
    if (next==AUTO_MUTE || (next==AUTO_PLAY && sound>OFF)) edit(&m,1u<<V);
    automatic=next;
    started=us();
    if (next<AUTO_DONE) {
        frame_peak=paint_us=paint_count=0;
        scan_peak=frame_gap=slow_frames=previous_frame=previous_scan=scan_count=0;
    }
    dirty=1;
}

// Manual routes have independent levels. Bench and USB tests never change them.
static enum output preferred=HP, paused;
static unsigned levels[]={0,SPK_DEFAULT,HP_DEFAULT};

static void output_key(unsigned key) {
    if (key==(1u<<P) || key==(1u<<N)) {
        m.audition_note=0;
        enum output target=key==(1u<<P)?HP:SPK;
        if (sound==target) {
            stop_output(STOPPED);
            if (sound==OFF) report_dma();
        } else if (!m.playing || (m.column5 && sound==OFF && !automatic && target==preferred)) {
            if (sound>OFF) {
                stop_output(STOPPED);
                if (sound==FAULT) { report_fault(); return; }
            }
            checkpoint(TR_ON,target);
            frame_peak=0;
            perf_begin(model,PERF_LIVE);
            volume=levels[target];
            sound=audio_level(target,volume)?target:FAULT;
            if (sound==target) preferred=target;
        }
    } else if (sound>OFF && (key==(1u<<Q) || key==(1u<<W))) {
        int next=(int)volume+(key==(1u<<Q)?-1:1);
        if (next<0 || next>(sound==SPK?SPK_MAX:HP_MAX)) return;
        if (sound==SPK?speaker_volume(next,&m):hp_volume(next,&m)) levels[sound]=volume=next;
        else sound=FAULT;
    }
    if (sound==FAULT) { finish(FAILED); report_fault(); }
}

static void select_output(enum output target) {
    if (target==sound) return;
    if (target==OFF) {
        if (sound<=OFF) return;
        target=sound;
    }
    output_key(1u<<(target==SPK?N:P));
}

// The SD controller and the codec cannot run concurrently. Only resume
// manually selected audio after the blocking operation is completely over.
static void pause_output(void) {
    if (sound>OFF && !m.playing && !automatic) {
        paused=sound;
        m.audition_note=0;
        stop_output(STOPPED);
        if (sound!=OFF) paused=OFF;
    }
}

// T (SH4) / U (SH5) is free in stopped and studio views. Live pads retain
// priority. Diagnostic controls are modal and never reach the song editor.
static __attribute__((noinline)) int perf_key(uint64_t down) {
    if (!monitor.page) {
        if (down!=1ull<<T_OR_U || (m.playing && (!m.studio || sound<=OFF)) || m.scene_pick ||
            m.tone_pick || m.route_page || m.motion_page) return 0;
        if (!m.playing && sound>OFF) stop_output(STOPPED);
        monitor.page=1;
        monitor.choice=PERF_BENCH;
        monitor.message=LOG_READY;
        return 1;
    }
    if (monitor.active) {
        if (down==1u<<V || down==1u<<BACK || down==1u<<SYMBOL) {
            if (report.mode==PERF_LIVE && down==1u<<BACK) monitor.page=0;
            else {
                if (m.playing) edit(&m,1u<<V);
                stop_output(STOPPED);
            }
        } else if (report.mode==PERF_CLOCK && (down==1u<<Q || down==1u<<W)) {
            int next=(int)volume+(down==1u<<Q?-1:1);
            if (next>=0 && next<=HP_DEFAULT) {
                if (hp_volume(next,&bench)) volume=next;
                else { sound=FAULT; finish(FAILED); }
            }
        }
        return 1;
    }
    monitor.message=LOG_READY;
    // Local opt-in to the bounded HP16 rehearsal. No RAM upload in normal builds.
    if (down==1u<<J && m.column5 && !monitor.usb && !m.midi && !m.playing &&
        sound==OFF && trace_enabled && !m.play.page) {
        if (!probe_open()) monitor.message=USB_FAILED;
        else { monitor.page=0; live_only=1; automatic=AUTO_DONE; }
        return 1;
    }
    if (down==1u<<D && !monitor.usb && !m.midi) {
        monitor.page=0;
        m.play.page=TEST_VIEW;
        return 1;
    }
    if (down==1u<<BACK || down==1ull<<T_OR_U) {
        if (monitor.usb) probe_close();
        monitor.page=0;
    } else if (down==1u<<LEFT || down==1u<<RIGHT)
        monitor.choice=1+(monitor.choice+(down==1u<<LEFT?1:0))%3;
    else if (down==1u<<ENTER && report.state>=DONE && sound<=OFF && !m.playing)
        monitor.message=LOG_BUSY;
    else if (down==1u<<V || down==1u<<X) {
        if (m.midi) monitor.message=MIDI_FIRST;
        else if (down==1u<<X) {
            if (monitor.usb) probe_close();
            else if (!probe_open()) monitor.message=USB_FAILED;
#ifdef RAM_TRIAL
            else if (!m.playing && sound==OFF) {
                monitor.page=0;
                automatic=AUTO_DONE;
            }
#endif
        } else {
            perf_begin(model,monitor.choice);
            volume=0;
            sound=audio_level(HP,0)?HP:FAULT;
            if (sound==FAULT) finish(FAILED);
        }
    }
    return 1;
}

// Keep the factory PWM period. Use a reduced duty cycle during playback
// and restore it immediately on input. Avoid accumulating dimming on a hot boot.
static unsigned panel_default,panel_period,panel_mode;
static void idle_panel(unsigned now,int busy) {
    const unsigned pwm=0x80064000u;
    static unsigned then;
    if (busy || !then) then=now;
    unsigned target=now-then<10000000?0:m.playing?1:now-then>=60000000?2:0;
    // Keep the display readable on USB, restore full width on input.
    if ((REG(0x800440c0u)&0x32)==0x22 && now-then>=15000000)
        target=m.playing?(now-then>=45000000?4:3):2;
    if (target==panel_mode) return;
    if ((REG(pwm)&0xc0000001u)!=1) return;
    unsigned a=REG(pwm+0x10),period=REG(pwm+0x20),w=a>>16;
    if ((period&0xf0000)!=0xb0000 || (a&65535) || !w || w>(period&65535)) return;
    if (!panel_default) {
        if (w<8) return;
        panel_default=w;
        panel_period=period;
    }
    if (period!=panel_period) return;
    w=panel_default;
    REG(pwm+0x10)=(target==4?w/3:target==3?w/2:target==2?w/4:target==1?w*2/3:w)<<16;
    REG(pwm+0x20)=period;
    panel_mode=target;
}

// Only dim an already running PWM0 with the Brain bootloader's polarity.
// i.MX28 RM 28.2: PERIOD commits both registers on the next cycle.
static void boot_signal(unsigned stage) {
    const unsigned pwm=0x80064000;
    if ((REG(pwm)&0xc0000001u)!=1) return;
    unsigned active=REG(pwm+0x10),period=REG(pwm+0x20);
    unsigned width=active>>16;
    if ((period&0xf0000)!=0xb0000 || (active&65535) ||
        width<8 || width>(period&65535)) return;
    // One short dip per milestone.
    if (stage!=1) delay(360000);
    REG(pwm+0x10)=(width/8)<<16;
    REG(pwm+0x20)=period;
    delay(220000);
    REG(pwm+0x10)=active;
    REG(pwm+0x20)=period;
}

// Failure counts are local to the number of completed milestones.
enum { BAD_MODEL=1 };
enum { RESET_HELD=1, LCD_CLOCK, GATE_HELD, RESET_NO_ACK, RUN_HELD, DMA_ACTIVE };
enum { CMD_TIMEOUT=4, CMD_BUS, FRAME_TIMEOUT, FRAME_BUS };

static void boot_error(unsigned stage,unsigned code) {
    // Only failures dim the panel. First group identifies the failed phase.
    for (unsigned i=0;i<stage;++i) boot_signal(i+1);
    for (unsigned group=0;group<3;++group) {
        delay(2000000);
        for (unsigned i=0;i<code;++i) boot_signal(i+1);
    }
}

static int lcd_enable(void) {
    CLR(LCD)=1u<<31;
    delay(2); // RM 39.5.10: allow at least 1 us after releasing SFTRST.
    if (!idle(LCD,1u<<31)) return RESET_HELD;
    CLR(LCD)=1u<<30;
    if (!idle(LCD,1u<<30)) return GATE_HELD;
    return 0;
}

static int lcd_reset(void) {
    // U-Boot mxsfb.c uses circular APBH PIO writes to reassert RUN.
    // Gate only channel 13, leaving the SSP channels untouched (RM 6.5.1).
    const unsigned apbh=0x80004000, channel=1u<<13;
    if (!(REG(apbh)&0xc0000000u)) {
        SET(apbh)=channel;
        if (!(REG(apbh)&channel)) return DMA_ACTIVE;
    }
    int error=lcd_enable();
    if (error) return error;
    // Do not depend on an inherited transfer completing. The LCDIF
    // generates CLKGATE itself on reset (RM 33.3, 39.5.10).
    SET(LCD)=1u<<31;
    uint32_t start=us();
    while (!(REG(LCD)&(1u<<30)))
        if (us()-start>100000) return RESET_NO_ACK;
    error=lcd_enable();
    if (error) return error;
    return idle(LCD,1) ? 0 : RUN_HELD;
}

static unsigned lcd_phase=3;
static int lcd_start(void) {
    // RM 33.3: CLK_DIS_LCDIF must be running before touching SFTRST.
    // Keep the U-Boot source and divider, un-gate only if necessary.
    const unsigned clk=0x80040120u;
    if (!idle(clk,1u<<29)) return LCD_CLOCK;
    unsigned value=REG(clk);
    if (value&(1u<<31)) {
        if (!(value&0x1fff)) return LCD_CLOCK;
        REG(clk)=value&~(1u<<31);
        if (!idle(clk,(1u<<31)|(1u<<29))) return LCD_CLOCK;
    }
    int error=lcd_reset();
    if (error) return error;
    lcd_phase=4;
    // MPU mode, no external VSYNC. LCDIF fetches both commands and frames.
    REG(LCD)=0;
    SET(LCD+0x10)=1u<<21; // FIFO_CLEAR
    CLR(LCD+0x10)=1u<<21;
    REG(LCD+0x10)=(3u<<16);
    REG(LCD+0x60)=0x01010101;
    // Reassert RGB565 and SH4/5 orientation before reopening the GRAM
    // window. Leave power, gamma and analog panel settings untouched.
    static const uint16_t cmd[]={0x3a,0x155,0x36,0x121,0x29,0x2a,256,256,259,0x156,0x2b,256,256,257,0x1e0,0x2c};
    static uint32_t word[16] __attribute__((aligned(64)));
    REG(LCD+0x30)=0x10001;
    for (unsigned i=0;i<sizeof cmd/sizeof *cmd;++i) {
        // Packing 3 selects the low halfword. Only change DATA_SELECT
        // while RUN is clear. Keep a full burst of readable RAM.
        word[0]=cmd[i]&255;
        REG(LCD)=32u|((cmd[i]&256u)<<8);
        REG(LCD+0x40)=REG(LCD+0x50)=(uintptr_t)word;
        dma_publish();
        SET(LCD)=1;
        if (!idle(LCD,1)) return CMD_TIMEOUT;
        if (REG(LCD+0x10)&(1u<<25)) return CMD_BUS;
        if (cmd[i]==0x29) delay(20000);
    }
    REG(LCD+0x10)=15u<<16;
    REG(LCD)=0x10020;
    REG(LCD+0x40)=REG(LCD+0x50)=(uintptr_t)pixels;
    REG(LCD+0x30)=(HEIGHT<<16)|WIDTH;
    return 0;
}

static void show_pixels(void) {
    dma_publish();
    SET(LCD)=1;
}

static void keyboard_start(void) {
    CLR(DOE(4))=255;
    // U-Boot enables pull-ups on ENET pads. Rows are active high.
    // Skip GPIO4_5 (keeper, not a row), RM 9.4.40.
    CLR(PIN+0x640)=0xdf;
    CLR(DOUT(2))=0x1f0000;
    CLR(DOUT(4))=256;
    SET(MUX(5))=0x3ff;
    SET(MUX(8))=0x3ffff;
    SET(DOE(2))=0x1f0000;
    SET(DOE(4))=256;
}

static uint8_t raw[7];
uint8_t matrix_samples[16];
static int on_stage(void);
static unsigned key_seq;
static uint64_t key_history[5];
int diagnostic_keys(uint32_t *v) {
    if (automatic!=AUTO_DONE || queued_test) return 0;
#ifdef RAM_TRIAL
    if (received) return 0;
#endif
    v[0]=0x31594b42; v[1]=us(); v[2]=key_seq;
    v[3]=m.column5|(model<<8);
    __builtin_memcpy(v+4,raw,7);
    __builtin_memcpy(v+6,key_history,40);
    return 1;
}
static uint64_t scan(void) {
    // Differential scan tolerates released rows floating high. A card that
    // failed the column-5 preflight stays on its six mandatory columns.
    if (model==5 && m.column5) {
        if (sd_matrix_scan(raw,matrix_samples)) {
            ++scans5;
            return keys(model,raw);
        }
        m.column5=0;
        fault5=dirty=1;
    }
    for (unsigned j=0;j<7;++j) {
        if (j==5) {
            raw[j]=0;
            if (m.column5) {
                int rows=sd_column_sample();
                if (rows<0) { m.column5=0; fault5=dirty=1; }
                else { raw[j]=rows; ++scans5; }
            }
            continue;
        }
        unsigned port=j==6?DOUT(4):DOUT(2);
        unsigned mask=j==6?256:1u<<(16+j);
        SET(port)=mask;
        unsigned t=us();
        while (us()-t<100) service();
        raw[j]=REG(DIN(4));
        CLR(port)=mask;
    }
    return keys(model,raw);
}

static int on_stage(void) {
    return m.column5 && m.playing && !m.flow.page && !monitor.page && !m.play.page &&
           !m.studio && !m.home && !m.route_page && !m.motion_page;
}
// During a paint only the live pads may change. Transport, I2C and SD stay
// in the main loop. scan() can service DMA, so prevent recursive scanning.
static void poll_stage(void) {
    sampling=1;
    unsigned t=us();
    sampling_time=t;
    if (automatic==AUTO_PLAY) {
        if (scan_count && t-previous_scan>scan_peak) scan_peak=t-previous_scan;
        ++scan_count;
        previous_scan=t;
    }
    sampled_keys=scan();
    if (on_stage()) {
        uint64_t bad=rectangles(raw);
        rejected=(rejected|bad)&sampled_keys;
        unsigned down=pad_sample(&pads_live,pad_mask(sampled_keys),pad_mask(bad),t);
        unsigned macro_pads=sampled_keys&(1ull<<SHIFT)?pad_mask((1ull<<G)|(1ull<<H)):0;
        if (macro_pads) down&=~macro_pads;
        if (down && (!automatic || (automatic==AUTO_PLAY && mode>=12))) {
            stage_input(&m,pad_bits(down));
            unsigned delay=us()-t;
            for (int i=0;i<16;i++) if (down&(1u<<i)) {
                unsigned elapsed=t-pads_live.first[i]+delay;
                if (elapsed>pads_live.max_us) pads_live.max_us=elapsed;
            }
            dirty=1;
        }
        // Scene keys are debounced independently of the two performance
        // rows. A held mute must never delay a scene until after a bar.
        unsigned sm=scene_mask(sampled_keys);
        unsigned sd=pad_sample(&scene_scan,sm,scene_mask(bad),t);
        if (sd && !(sd&(sd-1)) && !(sm&(sm-1)) &&
            (!automatic || (automatic==AUTO_PLAY && mode==13))) {
            unsigned i=0;
            while (!(sd&(1u<<i))) ++i;
            stage_input(&m,1ull<<scene_id[i]);
            unsigned latency=us()-scene_scan.first[i];
            if (latency>scene_scan.max_us) scene_scan.max_us=latency;
            dirty=1;
        }
        if (automatic==AUTO_PLAY && mode>=13) {
            cut_held=(sampled_keys&(1ull<<LISTEN))?cut_held+1:0;
            if (cut_held==3) queued_test=5;
        }
        uint64_t physical=sampled_keys;
        for (unsigned i=0;i<8;i++) sampled_keys&=~(1ull<<scene_id[i]);
        sampled_keys&=~(pad_bits(65535&~macro_pads)|rejected);
        stage_hold.mask=(physical&~sampled_keys)|(stage_hold.mask&stage_hold.previous);
        stage_hold.previous=physical;
    }
    if (painting && (!automatic || live_test())) {
        uint64_t k=sampled_keys;
        if (!on_stage()) {
            pads_live.previous=pads_live.held=pad_mask(k);
            scene_scan.previous=scene_scan.held=scene_mask(k);
            k=editor_keys(&stage_hold,k);
        }
        paint_sample(&paint_keys,k);
    }
    sampling=0;
}

static int boot_frame(void) {
    show_pixels();
    if (!idle(LCD,1)) return FRAME_TIMEOUT;
    return (REG(LCD+0x10)&(1u<<25)) ? FRAME_BUS : 0;
}

#ifdef COLUMN_BENCH
#include "column.inc"
#endif
void brain_main(unsigned zero, unsigned mach, uintptr_t dt, uint32_t entry) {
    (void)mach;
    diag_session=entry;
#ifdef RAM_TRIAL
    trial_dt=dt;
#endif
    perf_clock(us());
    if (!zero && dt>=0x40000000 && dt<0x48000000)
        model=model_from_fdt((const uint8_t *)dt,0x48000000-dt);
    if (!model) { boot_error(2,BAD_MODEL); return; }
    int error=lcd_start();
    if (error) { boot_error(lcd_phase,error); return; }
    machine_init(&m);
    m.model=model;
    ui_splash(model);
    error=boot_frame();
    if (error) { boot_error(8,error); return; }
    logo_us=us()-entry;
    sd_initial[0]=REG(0x80012000);
    sd_initial[1]=REG(0x80012080);
    sd_initial[2]=REG(0x80012100);
#ifdef COLUMN_BENCH
    if (model==5) bench_run();
    return;
#endif
    storage_load(&m);
#ifdef RAM_TRIAL
    if (mach==HANDOFF_TAG) resume_work(&m,(WorkTransfer *)HANDOFF_ADDR);
#endif
    if (model==5) m.column5=sd_column_init();
    int trace_mode=trace_open();
    trace_enabled=trace_mode!=0;
    int boot_logged=checkpoint(TR_BOOT,0);
#ifdef RAM_TRIAL
    if (trace_mode!=2) {
        automatic=AUTO_DONE;
        if (!probe_open()) automatic=0;
    }
#endif
    if (trace_mode==2) {
        automatic=boot_logged?AUTO_WAIT:AUTO_IO;
        probe_open();
        started=us();
    }
    // The logo stays visible during SD reads, with no fixed hold time.
    // Never block display or card initialization on an unused debug port.
    log_uart("binar-y\r\n");
    log_uart(model==4?"SH4\r\n":"SH5\r\n");
    log_uart("bank status=");
    log_uint(m.storage);
    log_uart("\r\n");
    keyboard_start();
    dirty=1;
    uint64_t prev=0,stable=(1u<<N)|(1u<<P)|(1u<<ENTER)|(1u<<UP)|(1u<<LISTEN)|(1ull<<SPACE5)|(1ull<<KEY_S);
    unsigned last_pixel=0;
    unsigned count=0, last_step=0, last_move=0, last_scan=us(), last_draw=us()-40000;
    uint32_t clock=us(), fraction=0, raw_since=0, last_repeat=0;
    int shift_pending=0;
    for (;;) {
        service();
        if (automatic && (automatic<AUTO_DONE || queued_test)) {
            unsigned prev_phase=automatic;
            auto_step();
            if (prev_phase!=automatic) { clock=us(); idle_panel(clock,1); }
        }
        if (m.sampler.open && (m.sampler.message==CUT_RECORD || m.sampler.message==CUT_SAVE || m.sampler.message==CUT_INDEX)) {
            SampleEditor *s=&m.sampler;
            int saving=s->message==CUT_SAVE;
            int indexing=s->message==CUT_INDEX;
            if (!m.playing && !automatic && !m.midi && !monitor.usb) pause_output();
            if (m.playing || automatic || m.midi || monitor.usb) s->message=CUT_MUTE;
            else if (sound!=OFF) s->message=saving || indexing?CUT_SD_ERROR:CUT_FAIL;
            else {
                if (idle(LCD,1)) {
                    ui_draw(&m,sound,volume,0);
                    show_pixels();
                    if (saving) {
                        int result=storage_save_take(s->archive,s->name,s->take?take_pcm:mic_pcm[s->slot]);
                        s->message=result>0?CUT_SAVED:result<0?CUT_SD_ERROR:CUT_SD_MISSING;
                    } else if (indexing) {
                        int result=storage_list_takes();
                        if (result==1) sample_name_ready(s);
                        else s->message=result<0?CUT_SD_ERROR:CUT_SD_MISSING;
                    } else s->message=mic_capture();
                } else s->message=saving || indexing?CUT_SD_ERROR:CUT_FAIL;
                if (s->message==CUT_TAKEN) {
                    s->take++;
                    s->draft=(SampleCut){0};
                    s->field=CUT_START;
                }
                clock=us(); fraction=0;
            }
            dirty=1;
        }
        if (pending_log && sound<=OFF) {
            checkpoint(pending_log,0);
            pending_log=0;
            clock=us();
        }
        // A refill can fail inside a paint. Stop the transport here,
        // outside the UI snapshot, before advancing the silent clock.
        if (playback_fault) {
            playback_fault=0;
            if (m.playing) edit(&m,1u<<V);
            dirty=1;
        }
        if (monitor.active && monitor.next) stop_output(monitor.next);
        if (monitor.usb) {
            unsigned old=monitor.usb;
            probe_poll();
            if (monitor.usb!=old) dirty=1;
        }
        // Do not dispatch MIDI recursively from a DMA refill or UI snapshot.
        if (m.midi && usb_midi_poll(&m)) dirty=1;
        uint32_t now=us();
        power_poll(now);
        m.diag_exit=automatic>=AUTO_DONE && !queued_test;
#ifdef RAM_TRIAL
        if (received) m.diag_exit=0;
#endif
        if (m.diag_exit) {
            if (touch_poll(&m,now)==3) {
                if (monitor.usb) probe_close();
                automatic=m.diag_exit=live_only=0;
                dirty=1;
            }
        } else if ((!automatic && !monitor.page) || (automatic==AUTO_PLAY && mode==13)) {
            unsigned was_down=touch.down;
            int action=touch_poll(&m,now);
            if (live_test() && !was_down && touch.down) ++live_contacts;
            if (action) dirty=1;
            if (action==TAP_OUT && !automatic) {
                enum output target=m.playing?(sound>OFF?OFF:preferred):sound==HP?SPK:sound==SPK?OFF:HP;
                select_output(target);
                clock=now=us();
            }
            if (action==2 && m.tone_pick && !m.playing &&
                stage_input(&m,1ull<<SYMBOL)==1u<<LISTEN) {
                if (sound>OFF) edit(&m,1u<<LISTEN);
                else m.notice=NEED_HP;
            }
        }
        if (!m.playing && m.play.page && (m.play.page<=ALTER_VIEW || (m.play.page==BIT_VIEW && m.song.ended))) {
            instrument_reset(&m);
            dirty=1;
        }
        if (sound<=OFF) {
            fraction+=(now-clock)*441u;
            if (fraction>=10000) {
                render(&m,0,fraction/10000);
                fraction%=10000;
            }
        }
        clock=now;
        // Exercise the same keyboard matrix under load without dispatching
        // user actions into a benchmark. Measure gaps, not estimated key presses.
        if (automatic==AUTO_PLAY && !live_test() && now-sampling_time>=3000) {
            poll_stage();
            now=us();
        }
        int buffered=paint_keys.length && m.playing && (!automatic || live_test());
        if (!m.playing) paint_keys.length=0;
        if ((!automatic || automatic>=AUTO_DONE || live_test()) && (buffered || now-last_scan>=3000)) {
            perf_clock(now);
            unsigned interval=now-last_scan;
            last_scan=now;
            uint64_t k;
            if (buffered) {
                k=paint_pop(&paint_keys);
                prev=k; count=2; raw_since=now;
            } else if (on_stage()) {
                if (now-sampling_time>=3000) poll_stage();
                k=sampled_keys;
            } else {
                if (live_test()) { poll_stage(); k=sampled_keys; }
                else k=scan();
                pads_live.held=pads_live.previous=pad_mask(k);
                scene_scan.held=scene_scan.previous=scene_mask(k);
                rejected&=k;
                if (m.column5) k=editor_keys(&stage_hold,k);
            }
            idle_panel(now,k || m.audition_note || touch.down ||
                monitor.active || m.sampler.message==CUT_RECORD || m.sampler.message==CUT_SAVE ||
                m.sampler.message==CUT_INDEX);
            if (k!=prev) raw_since=now;
            count=k==prev?count+1:1;
            prev=k;
            perf_scan(interval,count==3 && (k & ~stable)?now-raw_since:0);
            // Hold-to-repeat for value and cursor keys only. A held key is
            // re-dispatched as a fresh edge after a 300 ms delay, then every
            // 75 ms. Toggles, transport and destructive keys never repeat.
            // Modal editors where a repeated key would toggle or type text
            // (SAMPLE, HOME, the file library) and the stage volume keys
            // reached via LEFT/RIGHT during playback are excluded. On the
            // PERF page, the tone picker and the route page, LEFT/RIGHT
            // cycle a selection or a channel, so they do not repeat either:
            // a held key must not spin a setting past its target.
            int repeated=0;
            if (count>3 && k && !(k&(k-1)) && now-raw_since>=300000 &&
                now-last_repeat>=75000 && !m.sampler.open && !m.home &&
                !library.page &&
                (!m.playing || (k!=1u<<LEFT && k!=1u<<RIGHT)) &&
                ((k!=1u<<LEFT && k!=1u<<RIGHT) ||
                 (!monitor.page && !m.tone_pick && !m.route_page)) &&
                (k==1u<<E || k==1u<<R || k==1u<<G || k==1u<<H ||
                 k==1u<<Z || k==1u<<X || k==1u<<LEFT || k==1u<<RIGHT)) {
                stable=0;
                count=3;
                last_repeat=now;
                repeated=1;
            }
            if (count==3) {
                uint64_t down=k & ~stable;
                int shift_tap=0;
                if (m.column5 && !monitor.page && !automatic && m.play.page!=TEST_VIEW) {
                    const uint64_t shift=1ull<<SHIFT;
                    if (k==shift && down==shift) { shift_pending=1; down=0; }
                    else if (k&~shift) shift_pending=0;
                    else if (!k && shift_pending) { down=shift; shift_pending=0; shift_tap=1; }
                } else shift_pending=0;
                if (m.play.page==TEST_VIEW && k!=stable) { touch.keys=k; dirty=1; }
                if (m.play.pad) { instrument_release(&m,k); dirty=1; }
                // A repeat is not a new key press: keep it out of the
                // diagnostic key history.
                if (automatic==AUTO_DONE && down && !repeated)
                    key_history[key_seq++%5]=down;
                stable=k;
                if (shift_tap) k=down;
                if (down && m.storage!=SD_BUSY && monitor.message!=LOG_BUSY) {
                    // Ignore ambiguous matrix chords of three or more keys.
                    uint64_t rest=k & (k-1);
                    if (!(rest & (rest-1))) {
                        if (live_test()) {
                            // Only admit performance pages. Keep I/O, song edits,
                            // capture and all volume changes out of this rehearsal.
                            if (down==1ull<<LISTEN || down==1ull<<SPACE5) { queued_test=5; continue; }
                            if (down!=k || !m.playing) continue;
                            if (down!=1ull<<BACK && down!=1ull<<MUTE_TRACK &&
                                !(down==1ull<<TOOLS_KEY && !m.play.page) &&
                                !(m.play.page && !(down&(down-1)) && pad_mask(down)) &&
                                !(!m.play.page && (down==1ull<<P || down==1ull<<S_OR_O))) continue;
                            ++live_keys;
                            live_last=__builtin_ctzll(down);
                        } else if (automatic) {
#ifdef RAM_TRIAL
                            if (ready_trial && k==down && down==1u<<ENTER) { trial_confirm(); continue; }
                            if (received && k==down && down==1u<<BACK) { trial_cancel(); continue; }
                            if (received) continue;
#endif
                            if (k!=down || (down!=(1u<<BACK) && down!=(1u<<ENTER))) continue;
                            if (monitor.usb) probe_close();
                            automatic=queued_test=live_only=0;
                            dirty=1;
                            continue;
                        }
                        if (!monitor.page && m.column5 && macro_chord(k)) {
                            panel_key(&m,k,sound<=OFF);
                            dirty=1;
                            continue;
                        }
                        if (!monitor.page && model==5 && down==k &&
                            (k==1ull<<MINUS5 || k==1ull<<TEMPO_INC) && m.play.page!=TEST_VIEW) {
                            output_key(1u<<(k==1ull<<MINUS5?Q:W));
                            clock=us();
                            dirty=1;
                            continue;
                        }
                        // Check the physical key before panel_key can open a menu.
                        if (!monitor.page && m.column5 && m.song.ended && sound>OFF && !m.flow.page &&
                            !panel_origin(&m,down) && down!=1ull<<SPACE5 && down!=1ull<<LISTEN &&
                            down!=1ull<<MINUS5 && down!=1ull<<TEMPO_INC) continue;
                        int output_menu=m.home && down==1ull<<ENTER;
                        if (!monitor.page && m.home && m.column5 && !panel_origin(&m,down) && (library.page ||
                            down==1ull<<LEFT || down==1ull<<RIGHT || down==1ull<<X ||
                            down==1ull<<D || down==1ull<<LISTEN)) {
                            if (down!=k || (k&(k-1))) continue;
                            if (library.page) library_key(&m,down);
                            else if (down==1ull<<LISTEN) {
                                m.home=0;
                                select_output(sound>OFF?OFF:preferred);
                                clock=us();
                            } else {
                                unsigned page=down==1ull<<D?DEMO_VIEW:down==1ull<<RIGHT?PATCH_VIEW:FILES_VIEW;
                                if (!m.midi && !monitor.usb) pause_output();
                                if (sound==OFF && !m.playing && !m.midi && !monitor.usb)
                                    library=(Library){.page=page,.action=LIB_SCAN,.quick=down==1ull<<X};
                                else library=(Library){.page=page,.message=LIB_LOCKED};
                                clock=us();
                            }
                            dirty=1;
                            continue;
                        }
                        if (monitor.page && m.column5) {
                            if (down==1u<<V || down==1u<<Q || down==1u<<W) continue;
                            if (down==1ull<<SPACE5) down=k=1u<<V;
                            if (down==1ull<<MINUS5) down=k=1u<<Q;
                            if (down==1ull<<TEMPO_INC) down=k=1u<<W;
                        }
                        if (m.flow.beat && m.playing && (down==(1ull<<SPACE5) || down==(1ull<<LISTEN))) k=down;
                        if ((m.sampler.open || m.flow.page) && (down!=k || (down&(down-1)))) continue;
                        if (!monitor.page && (model==5 || m.sampler.open)) {
                            if (m.column5 && down==1u<<LISTEN && !m.home && m.play.page!=TEST_VIEW &&
                                ((!m.play.page && !m.scene_pick && !m.motion_page && !m.route_page) ||
                                 (m.playing && !m.play.audition && sound>OFF))) {
                                if (m.sampler.open && m.sampler.message!=CUT_NAME && m.sampler.message!=CUT_CONFIRM)
                                    m.sampler.message=0;
                                select_output(sound>OFF?OFF:preferred);
                                clock=us();
                                dirty=1;
                                continue;
                            }
                            if (down!=1u<<V && down!=1u<<SYMBOL && down!=1ull<<SPACE5 && (k!=down || (down&(down-1)))) {
                                // Allow a held pad with STOP or output cut, even on TOUCH.
                                if (!m.playing || m.home || m.play.page || m.studio ||
                                    ((k & ~((1ull<<KEY_T)|(1ull<<KEY_S)|(1ull<<KEY_F)))>>HOME_KEY) || (k&(1ull<<TEMPO_INC))) continue;
                            } else {
                                if (panel_origin(&m,down)==1 && !m.midi && !monitor.usb)
                                    pause_output();
                                down=k=panel_key(&m,down,sound<=OFF && !monitor.usb);
                                dirty=1;
                                if (!down) continue;
                                if (down==1ull<<VOL_DOWN || down==1ull<<VOL_UP) {
                                    output_key(1u<<(down==1ull<<VOL_DOWN?Q:W));
                                    clock=us();
                                    continue;
                                }
                            }
                        }
                        if (!monitor.page && (m.play.page || down==(1ull<<MUTE_TRACK))) {
                            if ((down!=k && down!=1u<<V && down!=1u<<SYMBOL) ||
                                instrument_key(&m,down,sound<=OFF)) {
                                dirty=1;
                                continue;
                            }
                        }
                        if (monitor.page || (down==k && down==1ull<<T_OR_U)) {
                            if (down!=k || perf_key(down)) {
                                dirty=1;
                                clock=us();
                                last_scan=clock;
                                continue;
                            }
                        }
                        // An ONCE ending can coincide with a pad hit. Do not
                        // reinterpret that hit as a song edit or codec command.
                        int ended=m.song.ended && sound>OFF && !m.flow.page;
                        if (ended && down!=1u<<V && down!=1u<<SYMBOL) continue;
                        if (!m.playing && !m.scene_pick && !m.tone_pick &&
                            k==down && down==(1ull<<TEMPO_INC)) {
                            pause_output();
                            if (sound==OFF) usb_midi_toggle(&m);
                            dirty=1;
                            clock=us();
                            continue;
                        }
                        unsigned action=stage_input(&m,down);
                        dirty=1;
                        if (k==down && (ended || (m.playing && !m.studio)) && action==1u<<SYMBOL) {
                            if (sound>OFF) output_key(1u<<(sound==HP?P:N));
                            clock=us();
                            continue;
                        }
                        if (action==1u<<LISTEN && sound<=OFF && !m.playing && !m.song.mode) {
                            if (m.tone_pick || m.routing.route[m.track]==LOCAL) m.notice=NEED_HP;
                            else if (!(m.ports&MIDI_TX)) m.notice=NEED_MIDI;
                            else { edit(&m,action); m.audition_note=0; }
                        } else if (action) edit(&m,action);
                        if (action==1u<<ENTER && m.tx.preview) midi_stop(&m);
                        if (k==down && action==1u<<ENTER) {
                            pause_output();
                            request_save(&m,sound==OFF);
                            clock=us();
                        }
                        if (m.column5 && (action==1u<<Q || action==1u<<W ||
                            (!output_menu && (action==1u<<P || action==1u<<N)))) continue;
                        if (k==down && (action&((1u<<N)|(1u<<P)|(1u<<Q)|(1u<<W)))) {
                            if (m.column5 && output_menu && action==1u<<P)
                                select_output(sound==HP?SPK:HP);
                            else output_key(action);
                            clock=us();
                            continue;
                        }
                    }
                }
            }
        }
        int refresh=last_step!=m.step || (!m.play.page && last_move!=m.movement);
        if (m.home && now-last_draw>=2000000) refresh=1;
        if (monitor.page) refresh=monitor.active &&
            (report.stage==STRESS || now-last_draw>=250000);
        if (automatic>=AUTO_DONE) idle_panel(now,prev || touch.down);
        if (automatic==AUTO_PLAY && m.playing) idle_panel(now,0);
        if (automatic==AUTO_PLAY && mode==6) continue;
        int smooth=m.playing && m.song.mode && !m.studio && !m.fx_page &&
            !m.play.page && !monitor.page;
        unsigned progress=song_pixel(m.tick);
        if (smooth && progress!=last_pixel) refresh=1;
        if (!paint_keys.length && (dirty || refresh) && now-last_draw>=(smooth?15000u:40000u)) {
            if (REG(LCD)&1) {
                if (now-last_draw>200000) {
                    if (sound>OFF) stop_output(FAILED);
                    checkpoint(TR_LCD,automatic);
                    if (m.midi==MIDI_LINK) {
                        midi_stop(&m);
                        m.playing=0;
                        usb_midi_toggle(&m);
                    }
                    log_uart("LCD busy\r\n");
                    return;
                }
                continue;
            }
            dirty=0;
            last_pixel=progress;
            last_step=m.step;
            last_move=m.movement;
            unsigned before=tx_stats.render_us, paint=us();
            painting=m.column5 && m.playing && !monitor.page && (!automatic || automatic==AUTO_PLAY);
            if (!paint_keys.length) paint_keys.accepted=paint_keys.sample=stable;
            ui_budget=smooth?6:0;
            ui_draw(&m,sound,volume,tx_stats.fault);
            if (ui_pending) dirty=1;
            if (sound==FAULT && tx_stats.fault && !monitor.page)
                ui_audio_fault(tx_stats.fault,tx_stats.max_render_us,tx_stats.longest_gap_us);
            if (automatic) ui_trace(automatic);
#ifdef RAM_TRIAL
            if (ready_trial) { ui_trial(checksum_trial); shown_trial=1; }
#endif
            painting=0;
            unsigned elapsed=us()-paint;
            if (elapsed>frame_peak) frame_peak=elapsed;
            if (automatic && automatic<AUTO_DONE) {
                // Rendering runs synchronously inside service() during a paint.
                paint_us+=elapsed-(tx_stats.render_us-before);
                ++paint_count;
            }
            show_pixels();
            // Full-screen paint may take >200 ms with I-cache off. Only
            // charge the LCDIF watchdog for time since RUN was asserted.
            last_draw=us();
            if (!ready_us) ready_us=last_draw-entry;
            if (automatic==AUTO_PLAY) {
                unsigned gap=last_draw-previous_frame;
                if (paint_count>1 && gap>frame_gap) frame_gap=gap;
                if (paint_count>1 && gap>50000) ++slow_frames;
                previous_frame=last_draw;
            }
            perf_draw();
            if (monitor.page && monitor.message==LOG_BUSY && !monitor.active && sound<=OFF && !m.playing) {
                monitor.message=storage_perf(&perf_payload)?LOG_OK:LOG_ERROR;
                clock=us();
                dirty=1;
            }
            if (library.action) {
                if (library.action==LIB_CLEAR && !monitor.usb && !m.midi) pause_output();
                library_io(&m,sound==OFF && !monitor.usb);
                clock=us();
                dirty=1;
            }
            if (m.storage==SD_BUSY) {
                storage_save(&m);
                log_uart(m.storage==SD_SAVED?"bank saved\r\n":"bank error\r\n");
                clock=us();
                dirty=1;
            }
        }
        if (paused && !library.page && m.storage!=SD_BUSY &&
            m.sampler.message!=CUT_RECORD && m.sampler.message!=CUT_SAVE && m.sampler.message!=CUT_INDEX) {
            enum output target=paused;
            paused=OFF;
            if (!automatic && !monitor.page && !m.playing && sound==OFF) {
                select_output(target);
                clock=us();
                dirty=1;
            }
        }
        if (model==5 && !dirty && !m.midi && !touch.down && !prev &&
            !queued_test && (sound==OFF || dma_full()) &&
            (!automatic || automatic==AUTO_PLAY || automatic==AUTO_DONE)) {
#ifdef RAM_TRIAL
            if (!received)
#endif
                eco_rest();
        }
    }
}
