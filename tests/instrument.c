#include "board.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t regs[128];
#undef REG
#define REG(a) regs[((a)-0x80050000u)/4]
#include "../src/touch.c"
static Machine m;
static unsigned now;
static uint32_t pcm[128];
static void key(unsigned k) { assert(instrument_key(&m,1ull<<k,0)); }
static void tap_xy(unsigned x,unsigned y) {
    REG(ADC+0x40)=1;
    touch_poll(&m,now+=1000);
    assert(state==2);
    touch_poll(&m,now+=1100);
    assert(SET(ADC+0x140)==3u<<24);
    REG(ADC+0x10)=64;
    REG(ADC+0xb0)=x;
    touch_poll(&m,now+=10);
    touch_poll(&m,now+=1100);
    assert(SET(ADC+0x140)==4u<<24);
    REG(ADC+0xb0)=y;
    touch_poll(&m,now+=10);
    touch_poll(&m,now+=1000);
    assert(touch.down);
    REG(ADC+0x40)=0;
    touch_poll(&m,now+=1000);
    assert(!touch.down);
}

static void audio(unsigned blocks) {
    while (blocks--) {
        render(&m,pcm,128);
        unsigned step=m.step,tick=m.tick;
        instrument_audio(&m,pcm,128);
        assert(m.tick==tick && m.step==step && m.voices<=8);
        for (unsigned i=0;i<128;++i) {
            int v=(int16_t)pcm[i];
            assert(v>=-1024 && v<=1024 && (pcm[i]>>16)==(uint16_t)v);
        }
    }
}

#define K(id) (1ull<<(id))
static void front_panel(void) {
    m=(Machine){.model=5}; machine_init(&m);
    uint8_t raw[7]={64};
    assert(keys(5,raw)==K(HOME_KEY));
    raw[0]=1;
    assert(keys(5,raw)==K(PREV_TRACK));
    raw[0]=0;raw[6]=1;
    assert(keys(5,raw)==K(NEXT_TRACK));
    assert(panel_key(&m,K(HOME_KEY),1)==0 && m.home==1);
    assert(panel_key(&m,K(ENTER),1)==K(ENTER) && !m.home);
    panel_key(&m,K(HOME_KEY),1);
    panel_key(&m,K(UP),1);
    assert(m.home==10 && panel_key(&m,K(ENTER),1)==K(T_OR_U));
    assert(panel_key(&m,K(LISTEN),1)==K(P));
    assert(panel_key(&m,K(LISTEN),0)==K(LISTEN));
    assert(panel_key(&m,K(TEMPO_INC),0)==K(VOL_UP));
    panel_key(&m,K(SPACE_OR_DOWN),0);
    assert(m.cursor==4);
    edit(&m,panel_key(&m,K(RIGHT),0)); assert(m.cursor==5);
    edit(&m,panel_key(&m,K(ENTER),0)); assert(current(&m)->note[5]);
    edit(&m,panel_key(&m,K(ERASE),0)); assert(!current(&m)->note[5]);
    assert(!panel_key(&m,K(BACK),0));
    edit(&m,panel_key(&m,K(TEMPO_DEC),0)); assert(current(&m)->note[5]);
    m.song.mode=1;
    assert(panel_key(&m,K(ENTER),0)==K(UP));
    assert(panel_key(&m,K(SPACE_OR_DOWN),0)==K(RIGHT));
    assert(panel_key(&m,K(LEFT),0)==K(E));
    m.play.page=TEST_VIEW;
    key(BACK);
    assert(panel_key(&m,K(MINUS5),0)==K(VOL_DOWN));
    assert(panel_key(&m,K(SPACE5),0)==K(V));
    assert(panel_key(&m,K(EIWA),0)==K(SYMBOL));
    assert(panel_key(&m,K(LIST_KEY),0)==K(ERASE));
    assert(!panel_key(&m,K(TOOLS_KEY),0) && m.home==1);
    panel_key(&m,K(BACK),0);
    for (unsigned i=0;i<7;i++) {
        uint8_t column[7]={0};
        column[5]=1u<<(i+(i>=5));
        assert(keys(5,column)==K(EIWA+i) && !keys(4,column));
    }
    m.playing=1;
    for (unsigned i=0;i<KEY_COUNT;i++)
        if (i!=UP && i!=TEMPO_INC && i<HOME_KEY)
            assert(panel_key(&m,K(i),0)==K(i));
    m.model=4;
    for (unsigned i=0;i<HOME_KEY;i++) assert(panel_key(&m,K(i),0)==K(i));
}

int main(void) {
    Machine spk={.model=5,.column5=1};
    ry=239*16; touch.down=0;
    // The header output cluster is one tap target on every screen.
    for (int i=0;i<2;i++) {
        rx=(213+25*i)*16;
        assert(sample(&spk,1)==TAP_OUT);
        sample(&spk,0);
    }
    rx=188*16; assert(sample(&spk,1)!=TAP_OUT); sample(&spk,0);
    rx=142*16; assert(sample(&spk,1)!=TAP_OUT); sample(&spk,0);
    rx=238*16; spk.playing=1;assert(sample(&spk,1)==TAP_OUT);sample(&spk,0);
    memset(&touch,0,sizeof touch);
    Machine home={.model=5,.column5=1,.home=1};
    rx=140*16; ry=128*16;
    assert(sample(&home,1) && library.mode==LIB_NEW && !library.action);
    sample(&home,0);
    library_key(&home,K(BACK));
    assert(home.home && !library.page);
    front_panel();
    // A brief open circuit during an XY gesture must not start a second drag.
    m=(Machine){.model=5,.column5=1,.playing=1};
    m.play.page=TOUCH_VIEW;
    state=1; then=0; touch.down=1;
    REG(ADC+0x40)=0;
    touch_poll(&m,1000);
    assert(touch.down);
    REG(ADC+0x40)=1;
    touch_poll(&m,3000);
    assert(touch.down && touch.bridged==1);
    state=1; REG(ADC+0x40)=0;
    touch_poll(&m,5000);
    touch_poll(&m,22000);
    assert(!touch.down);
    close_touch(); touch=(Touch){0};
    m=(Machine){.model=5,.column5=1};
    machine_init(&m);
    for (unsigned page=TOUCH_VIEW;page<=BIT_VIEW;page++) {
        edit(&m,1u<<V);
        m.play.page=page;
        assert(m.playing && instrument_key(&m,panel_key(&m,1ull<<SPACE5,0),0));
        assert(!m.playing && !m.play.page && !m.scenes.pending);
    }
    key(MUTE_TRACK);
    key(Q);
    Pattern draft=m.play.draft;
    key(V);
    assert(m.play.audition && m.playing);
    key(V);
    assert(!m.playing && !m.play.audition && m.play.page==BIT_VIEW);
    assert(!memcmp(&draft,&m.play.draft,sizeof draft));
    key(BACK);
    m.song.mode=1;
    key(MUTE_TRACK);
    assert(!m.muted && !m.play.page);
    m.song.mode=0;
    edit(&m,1u<<V);
    m.fx_page=1;
    key(MUTE_TRACK);
    assert(!m.muted && !m.play.page);
    m.fx_page=0;
    m.studio=m.tone_pick=1;
    unsigned stop=stage_input(&m,panel_key(&m,1ull<<SPACE5,0));
    assert(!m.tone_pick && stop==1u<<V);
    edit(&m,stop);
    assert(!m.playing);
    instrument_reset(&m);
    for (unsigned model=4;model<=5;++model) {
        m=(Machine){.model=model};
        machine_init(&m);
        m.play.page=TEST_VIEW;
        touch_poll(&m,now);
        tap_xy(640,3520);
        assert(touch.x==40 && touch.y==(model==5?220:35));
        if (model==5) {
            m.play.page=TOUCH_VIEW;
            tap_xy(3440,256);
            assert(m.play.mode==6 && !m.play.active);
            tap_xy(3440,2880);
            assert(m.play.x>200 && m.play.y>200);
            m.play.page=ALTER_VIEW;
            rx=640; ry=3200; sample(&m,1); assert(m.play.pad==1); sample(&m,0);
            ry=640; sample(&m,1); assert(m.play.pad==9); sample(&m,0);
            m.play.page=DUAL_VIEW;
            tap_xy(640,2400); assert(m.play.draft.motion.dual[m.play.op]>=14);
            tap_xy(640,1360); assert(!m.play.draft.motion.dual[m.play.op]);
            m.play.page=BIT_VIEW;
            tap_xy(640,2400); assert(m.play.mask);
            tap_xy(640,1360); assert(!m.play.mask);
            m.play.page=TEST_VIEW;
        }
        key(ENTER);
        tap_xy(3800,3500); tap_xy(3800,350); tap_xy(300,3500);
        assert(m.device.calibrated && !touch.phase);
        tap_xy(2050,1925);
        assert(touch.x>=126 && touch.x<=129 && touch.y>=126 && touch.y<=129);
        tap_xy(3800,3500); assert(touch.x==20 && touch.y==223);
        tap_xy(300,3500); assert(touch.x==20 && touch.y==32);
        key(ERASE); assert(!m.device.calibrated);
        key(ENTER);
        tap_xy(300,3800); tap_xy(3800,3800); tap_xy(300,300);
        assert(m.device.calibrated && touch.y==32);
        key(X); assert(m.device.unit);
        key(BACK); touch_poll(&m,now); assert(!state);
        Pattern *a=current(&m);
        a->note[0]=3; a->locks=1;
        a->stored[0]=a->live;
        m.bank[0][1].note[1]=4;
        Pattern before=*a;
        key(MUTE_TRACK); assert(m.play.page==BIT_VIEW);
        key(RIGHT); key(C); assert(m.play.mask==3);
        for (int i=0;i<25;++i) { key(RIGHT); key(C); }
        key(ERASE); key(Q); assert(!m.play.mask);
        key(ENTER); assert(!a->note[0] && !a->locks);
        edit(&m,1u<<BACK); assert(!memcmp(a,&before,sizeof before));
        key(MUTE_TRACK); key(MUTE_TRACK);
        assert(m.play.page==GHOST_VIEW);
        Pattern other=m.bank[0][1];
        for (unsigned i=0;i<6;++i) {
            key(C); key(LISTEN); audio(200); key(LISTEN); key(RIGHT);
            assert(!memcmp(a,&before,sizeof before) && !memcmp(&m.bank[0][1],&other,sizeof other));
        }
        key(ENTER); assert(m.tracks[0].slot==1);
        edit(&m,1u<<BACK);
        assert(!m.tracks[0].slot && !memcmp(&m.bank[0][1],&other,sizeof other));
        key(MUTE_TRACK); key(MUTE_TRACK); key(MUTE_TRACK);
        instrument_touch(&m,0,255,1); key(C); key(ENTER);
        assert(a->motion.dual[15]==15);
        for (unsigned t=0;t<8;++t)
            for (unsigned i=0;i<16;++i) {
                m.bank[t][0].note[i]=1;
                m.bank[t][1].note[i]=6;
            }
        edit(&m,1u<<V);
        key(MUTE_TRACK); key(C);
        instrument_touch(&m,255,0,1);
        audio(1);
        for (unsigned t=0;t<8;++t) assert(sounding(&m,t)->note[0]==6);
        instrument_touch(&m,0,0,0);
        assert(!m.play.active);
        audio(50);
        assert(sounding(&m,0)->note[0]==1);
        key(ENTER); instrument_touch(&m,124,0,1); instrument_touch(&m,0,0,0);
        assert(m.play.active);
        for (unsigned i=0;i<MODES;++i) {
            m.play.mode=i;
            instrument_touch(&m,i*28,255,1); audio(100);
            instrument_touch(&m,0,0,1); audio(20);
        }
        key(MUTE_TRACK);
        assert(m.play.page==ALTER_VIEW);
        audio(260);
        for (unsigned i=0;i<12;++i) {
            instrument_touch(&m,32+64*(i%4),220-85*(i/4),1);
            assert(m.play.pad==i+1);
            audio(150);
            instrument_touch(&m,0,0,0);
            assert(!m.play.pad);
            audio(5);
        }
        key(Q); assert(m.play.pad==1);
        instrument_release(&m,0); assert(!m.play.pad);
        key(MUTE_TRACK); assert(m.play.page==BIT_VIEW);
        key(Q); audio(70);
        key(BACK); assert(m.playing && !m.play.page && a->note[0]==1);
    }
    puts("SH4/5: ADC, 3-point calibration, BIT, six GHOST previews, undo, DUAL, 9 XY modes, 12 momentary pads and transport OK");
}
