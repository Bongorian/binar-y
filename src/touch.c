// i.MX28 RM 38.5. Four-wire plates and channel selection follow
// linux-brain drivers/input/touchscreen/mxs-lradc-ts.c lines 85-88,300-340.
// Only claim virtual channel 6 while one of the touch surfaces is visible.
#include "board.h"
#define ADC 0x80050000u
#define PLATES (0xbf0000u)
#define DETECT (1u<<23)
static unsigned gap_start,missing;
static unsigned state,then,rx,ry,oldmap,olddiv;
static void plate(unsigned value) {
    CLR(ADC)=PLATES;
    SET(ADC)=value;
}
static void close_touch(void) {
    plate(0);
    CLR(ADC+0x140)=15u<<24;
    SET(ADC+0x140)=oldmap;
    SET(ADC+0x20)=olddiv;
    CLR(ADC+0x10)=64;
    missing=state=0;
}

static int scale(int value,int a,int b,int margin) {
    if (b==a) return 128;
    int r=margin+(value-a)*(255-margin*2)/(b-a);
    return r<0?0:r>255?255:r;
}
static int dist(int a,int b) { return a>b?a-b:b-a; }

static int sample(Machine *m,int down) {
    int edge=(unsigned)down!=touch.down;
    touch.down=down;
    if (!down) {
        if (edge && touch.phase && !(touch.phase&1)) ++touch.phase;
        return edge && m->play.page?instrument_touch(m,0,0,0):0;
    }
    // One contact belongs to one surface, even when a key opens another.
    static unsigned origin;
    unsigned surface=m->play.page | (m->fx_page<<4) | (m->studio<<5) |
        (m->tone_pick<<8) | (m->scene_pick<<10) | (m->sampler.open<<12) |
        (library.page<<13) | (m->wave_page<<17) | (m->sound_page<<18) |
        (m->motion_page<<19) | (m->playing<<20) | (m->diag_exit<<21) | (m->flow.page<<22);
    if (edge) origin=surface;
    else if (origin!=surface) { origin=~0u; return 0; }
    touch.rawx=rx; touch.rawy=ry;
    if (!m->diag_exit && touch.phase && (touch.phase&1) && edge) {
        unsigned i=touch.phase-1;
        touch.xy[i]=rx; touch.xy[i+1]=ry;
        if (++touch.phase==6) {
            uint16_t *c=touch.xy;
            int swap=dist(c[0],c[2])<dist(c[1],c[3]);
            if (dist(c[swap],c[2+swap])>512 && dist(c[1-swap],c[5-swap])>512 &&
                dist(c[swap],c[4+swap])*3<dist(c[swap],c[2+swap]) &&
                dist(c[1-swap],c[3-swap])*3<dist(c[1-swap],c[5-swap])) {
                __builtin_memcpy(m->device.xy,c,sizeof touch.xy);
                m->device.calibrated=m->changed=1;
                touch.error=0;
            } else touch.error=2;
            touch.phase=0;
        }
    }
    // Musical Y increases upwards. SH5 raw Y already increases upwards.
    // A calibrated panel derives direction from its own three targets.
    unsigned x=rx>>4,y=m->model==5?(ry>>4):255-(ry>>4);
    if (m->device.calibrated) {
        uint16_t *c=m->device.xy;
        int swap=dist(c[0],c[2])<dist(c[1],c[3]);
        x=scale(swap?ry:rx,c[swap],c[2+swap],20);
        y=255-scale(swap?rx:ry,c[1-swap],c[5-swap],32);
    }
    if (!edge && dist(x,touch.x)<2 && dist(y,touch.y)<2) return 0;
    touch.x=x; touch.y=y;
    if (m->diag_exit) return edge && y>=210?3:0;
    if (m->home) {
        unsigned px=(x*854)>>8,py=((255-y)*480)>>8;
        if (library.page) return library_touch(m,px,py,edge);
        if (edge && m->column5 && px>=HOME_NEW_X && px<HOME_NEW_X+NEW_SONG_W &&
            py>=HOME_NEW_Y-21 && py<HOME_NEW_Y+7) {
            library_new_from_home();
            return 1;
        }
        return 0;
    }
    if (edge && m->play.page!=TEST_VIEW && !library.page) {
        int hit=header_out_hit((x*854)>>8,((255-y)*480)>>8);
        if (hit) { origin=~0u; return hit; }
    }
    if (m->sampler.open) return sample_touch(m,(x*854)>>8,((255-y)*480)>>8,edge);
    if (!m->play.page) return stage_touch(m,(x*854)>>8,((255-y)*480)>>8,edge);
    // Convert panel units to the painted controls. Touch-down on a mode
    // label selects it without applying the bottom-right corner of the pad.
    Surface *s=&m->play;
    if (s->page==TOUCH_VIEW) {
        if (edge) s->finger=y<48?2:1;
        if (s->finger==2) {
            if (edge) {
                s->mode=scale(x,7,249,0)>>5;
                s->hold=s->active=0;
            }
            return edge;
        }
        x=scale(x,9,238,0); y=scale(y,60,195,0);
    } else if (s->page==ALTER_VIEW) {
        x=scale(x,7,249,0); y=scale(y,26,212,0);
    } else if (s->page==BIT_VIEW || s->page==GHOST_VIEW || s->page==DUAL_VIEW) {
        x=scale(x,7,249,0); y=scale(y,84,154,0);
    }
    return instrument_touch(m,x,y,1);
}

// Foreground state machine. Never spin waiting for ADC completion.
int touch_poll(Machine *m,unsigned now) {
    unsigned page=m->play.page;
    int editor=m->wave_page || m->sound_page || m->motion_page || m->fx_page;
    int surface=!page && !m->route_page &&
        (m->home?(m->column5 || library.page):editor || grid_touchable(m) ||
         (m->playing && (m->studio!=1 || m->tone_pick)) || (!m->playing &&
         (m->tone_pick || library.page || m->scene_pick || m->sampler.open ||
          (m->column5 && (m->flow.page || (m->song.mode && m->song.length && !m->bits))))));
    if (!m->diag_exit && !surface && page!=TEST_VIEW && page!=ALTER_VIEW && page!=TOUCH_VIEW && page!=BIT_VIEW && page!=GHOST_VIEW && page!=DUAL_VIEW) {
        if (state) close_touch();
        touch.down=0;
        return 0;
    }
    if (!state) {
        if (REG(ADC)&0x40) { touch.error=1; return 0; }
        CLR(ADC)=0xc0400000u;
        if (touch.error==1) touch.error=0;
        oldmap=REG(ADC+0x140)&(15u<<24);
        olddiv=REG(ADC+0x20)&(1u<<30);
        CLR(ADC+0x20)=1u<<30;
        plate(DETECT);
        state=1; then=now;
        return 1;
    }
    unsigned age=now-then;
    if (state==1 || state==6) {
        if (age<800) return 0;
        int down=REG(ADC+0x40)&1;
        // A resistive contact can briefly open during a glide. Require a
        // sustained release only on performance surfaces, never calibration.
        if ((m->playing || grid_touchable(m) || m->flow.beat || m->wave_page || m->sound_page ||
             m->sampler.open || m->flow.page==DRAW_VIEW) && touch.down && !down && page!=TEST_VIEW) {
            if (!missing) { gap_start=now; missing=1; }
            if (now-gap_start<16000) { state=1; then=now; return 0; }
        }
        if (missing && down && touch.down) ++touch.bridged;
        missing=0;
        if (!down || state==6) {
            state=1; then=now;
            return sample(m,down);
        }
        plate(0x050000);
        state=2; then=now;
    } else if (state==2 || state==4) {
        if (age<1000) return 0;
        CLR(ADC+0x140)=15u<<24;
        SET(ADC+0x140)=(state==2?3u:4u)<<24;
        REG(ADC+0xb0)=0;
        CLR(ADC+0x10)=64;
        SET(ADC)=64;
        ++state; then=now;
    } else {
        if (!(REG(ADC+0x10)&64)) {
            if (age<50000) return 0;
            touch.error=1;
            close_touch();
            return sample(m,0);
        }
        unsigned value=REG(ADC+0xb0)&4095;
        CLR(ADC+0x10)=64;
        if (state==3) { rx=value; plate(0x280000); }
        else { ry=value; plate(DETECT); }
        ++state; then=now;
    }
    return 0;
}
