// Development build only. Sequential receive into a reserved SDRAM window.
// No host-selected address, no flash/SD writes, no USB execution command.
enum { TRIAL_MAX=512*1024, TRIAL_TAG=0x31525942 };
static uint32_t *const staged=(uint32_t *)0x42400000;
static unsigned received, expected, checksum_trial, ready_trial, shown_trial;
static uintptr_t trial_dt;

static int trial_idle(void) {
    return automatic==AUTO_DONE && !queued_test && sound==OFF && !m.playing &&
        !m.midi && !monitor.active && monitor.usb==2 && !m.home;
}
void trial_cancel(void) {
    received=expected=checksum_trial=ready_trial=shown_trial=0;
    dirty=1;
}
int trial_accept(unsigned block) {
    return trial_idle() && !ready_trial && block<TRIAL_MAX/512 &&
           (!block || (block*512==received && received<expected));
}
int trial_block(unsigned block,const uint8_t *data) {
    if (!trial_accept(block)) return 0;
    if (!block) {
        trial_cancel();
        uint32_t h[12];
        __builtin_memcpy(h,data,sizeof h);
        if (((m.changed || mic_slots) && h[2]!=HANDOFF_TAG) || h[0]!=0xea00000a || h[1]!=TRIAL_TAG || h[9]!=0x016f2818 ||
            h[10]!=0x42000000 || h[11]<=h[10]+512 || h[11]-h[10]>TRIAL_MAX ||
            (h[11]&3)) return 0;
        expected=h[11]-h[10];
    }
    __builtin_memcpy(staged+block*128,data,512);
    received+=512;
    return 1;
}
int trial_query(uint32_t *v) {
    if (!trial_idle()) return 0;
    v[0]=TRIAL_TAG; v[1]=expected; v[2]=received; v[3]=ready_trial; v[4]=checksum_trial;
    return 1;
}
const void *trial_read(unsigned block) {
    if (!trial_idle() || block>=received/512) return 0;
    return staged+128*block;
}
int trial_seal(unsigned crc) {
    if (!trial_idle() || !expected || received<expected || ready_trial) return 0;
    if (trial_crc((const uint8_t *)staged,expected)!=crc) { trial_cancel(); return 0; }
    checksum_trial=crc;
    ready_trial=dirty=1;
    return 1;
}
extern void trial_jump(unsigned bytes,uintptr_t dt,unsigned carry) __attribute__((noreturn));
static void trial_confirm(void) {
    if (!trial_idle() || !ready_trial || !shown_trial || (REG(LCD)&1)) return;
    if (trial_crc((const uint8_t *)staged,expected)!=checksum_trial) { trial_cancel(); return; }
    unsigned carry=m.changed || mic_slots;
    if (carry && (staged[2]!=HANDOFF_TAG || !stage_work(&m,(WorkTransfer *)HANDOFF_ADDR))) {
        trial_cancel(); return;
    }
    idle_panel(us(),1);
    power_release();
    probe_close();
    delay(250000);
    trial_jump(expected,trial_dt,carry?HANDOFF_TAG:0);
}
