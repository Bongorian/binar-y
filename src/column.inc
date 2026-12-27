// PW-SH5-only, read-only lab image. Commands run between USB polls.
// Nothing from this loop can enter the sequencer or enable SD writes.
#define COL5 (1u<<21)
static unsigned job,step5,fail5,pulses,reads5,high5,low5,rows5,seen5,other5,tries5,last5;
static Sector ref5;
static unsigned pin5(void) {
    return ((REG(MUX(5))>>10)&3) | ((REG(DOE(2))&COL5)?4:0) |
        ((REG(DOUT(2))&COL5)?8:0) | ((REG(DIN(2))&COL5)?16:0);
}
static int bench_status(uint32_t *v,unsigned page) {
    if (page!=5) return 0;
    unsigned r[16]={0x354c4f43,model,step5,job,fail5,pin5(),high5,low5,
        REG(0x80012100),reads5,pulses,rows5,seen5,other5,us(),last5};
    __builtin_memcpy(v,r,64);
    return 1;
}
static int bench_cmd(unsigned cmd) {
    if (model!=5 || monitor.usb!=2 || fail5 || job) return 0;
    if (cmd<21 || cmd>25 || cmd!=21+step5) return 0;
    job=cmd;
    return 1;
}
static int verify5(void) {
    Sector tmp;
    if ((pin5()&15)!=7 || !sd_ready()) return 1;
    if (!sd_read(0,&tmp)) return 2;
    if (tmp.data[510]!=85 || tmp.data[511]!=170) return 3;
    if (!reads5) ref5=tmp;
    for (unsigned i=0;i<128;i++) if (tmp.words[i]!=ref5.words[i]) return 4;
    ++reads5;
    return 0;
}
static int pulse5(unsigned width) {
    if ((pin5()&15)!=7 || !sd_ready()) return 5;
    SET(DOUT(2))=COL5;
    delay(width);
    high5=pin5();
    rows5=REG(DIN(4))&0xdf;
    CLR(DOUT(2))=COL5;
    low5=pin5();
    ++pulses;
    if ((high5&15)!=15 || (low5&15)!=7) return 6;
    return 0;
}
static __attribute__((noinline)) void bench_run(void) {
    keyboard_start();
    ui_draw(&m,OFF,0,0);
    ui_trace(AUTO_MUTE);
    boot_frame();
    if (!probe_open()) return;
    unsigned at=us();
    for (;;) {
        probe_poll();
        if (!job) continue;
        if (job>=24 && tries5 && us()-at<3000) continue;
        at=us();
        if (!tries5) {
            fail5=verify5();
            seen5=other5=0;
        }
        if (!fail5 && job>=22) {
            if (job==25) scan();
            fail5=pulse5(job==23?100000:100);
            if (job==25 && !fail5) {
                unsigned all=raw[0]&raw[1]&raw[2]&raw[3]&raw[4]&raw[6];
                unsigned mask=rows5&~all;
                if (mask && mask==last5) seen5|=mask;
                last5=mask;
                if (raw[6]&~all&64) other5|=64;
            }
        }
        ++tries5;
        unsigned end=job==25?20000:job==24?1000:1;
        if (!fail5 && tries5==end) {
            if (job==23) delay(200000);
            fail5=verify5();
        }
        if (fail5 || tries5==end) {
            if (!fail5) ++step5;
            tries5=job=0;
        }
    }
}
