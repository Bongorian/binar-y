#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "machine.h"
static Machine m;
static void press(unsigned k) {
    uint64_t d=panel_key(&m,1ull<<k,1);
    if (!d) return;
    if ((m.play.page || d==(1ull<<MUTE_TRACK)) && instrument_key(&m,d,1)) return;
    unsigned a=stage_input(&m,d);
    if (a) edit(&m,a);
}
static void undo(void) {
    uint64_t d=panel_key(&m,(1ull<<SHIFT)|(1ull<<BACK),1);
    unsigned a=stage_input(&m,d);
    if (a) edit(&m,a);
}
static void init(void) {
    memset(&m,0,sizeof m); machine_init(&m);
    m.model=5; m.column5=1; m.song.mode=1;
    m.scenes.used=3;
    m.song.length=2;
    m.song.row[0]=m.song.row[1]=(Entry){.scene=1,.bars=4};
    current(&m)->note[0]=3;
}
int main(void) {
    init();m.song.mode=0;
    assert(stage_touch(&m,480,150,1) && m.tracks[0].slot==1 && current(&m)->note[0]);
    assert(!stage_touch(&m,480,150,0));
    assert(stage_touch(&m,48,100,1) && m.tracks[0].slot==0 && current(&m)->note[0]==3);
    assert(stage_touch(&m,24+GRID_TONE_X+10,100,1) && m.tone_target==TONE_MAIN && m.tone_pick);
    press(RIGHT);press(ENTER);
    assert(current(&m)->live.tone==KICK && !current(&m)->locks && current(&m)->note[0]==3);
    assert(stage_touch(&m,24+GRID_LOCK_X+4,133+GRID_LOCK_Y+4,1) && m.tone_target==TONE_STEP);
    press(UP);press(ENTER);
    assert(current(&m)->locks==1 && current(&m)->note[0]==3 &&
           current(&m)->stored[0].tone!=KICK && current(&m)->live.tone==KICK);
    undo();assert(!current(&m)->locks && current(&m)->note[0]==3);
    press(KEY_T);assert(m.tone_pick && m.tone_target==TONE_STEP);
    press(BACK);assert(!m.tone_pick && !current(&m)->locks);
    press(RIGHT);press(KEY_T);assert(m.tone_pick && m.tone_target==TONE_MAIN && !current(&m)->note[1]);
    init(); m.song.mode=0;
    press(SPACE5);press(NEXT_TRACK);
    assert(m.playing && m.studio==1 && grid_touchable(&m));
    m.tracks[0].next=1;
    assert(stage_touch(&m,147,155,1) && m.cursor==1 && current(&m)->note[1]==1);
    assert(m.playing && m.tracks[0].next==1 && !stage_touch(&m,480,155,1));
    assert(!m.bank[0][1].note[0] && m.tracks[0].slot==0);
    assert(stage_touch(&m,24+96+GRID_LOCK_X+4,133+GRID_LOCK_Y+4,1) && m.tone_pick);
    m.tracks[0].slot=1; // An arrangement or a queued side switch reached its boundary.
    press(RIGHT);press(ENTER);
    assert(!m.tone_pick && m.notice==WAIT_BAR && m.bank[0][1].live.tone==RASP);
    press(BACK);assert(m.playing && !m.studio);
    init();m.song.mode=0;current(&m)->motion.rhythm.length=5;
    press(N);press(KEY_B);
    assert(!m.bank[0][1].note[0] && m.bank[0][1].note[4]==3 && !m.bank[0][1].note[5]);
    press(KEY_B);assert(m.flow.error==1);
    undo();assert(!m.bank[0][1].note[4]);press(BACK);
    init();m.song.mode=0;
    press(N);assert(m.flow.page==BEAT_VIEW);
    press(SPACE5);assert(m.playing);
    press(Q);assert(m.muted==1);press(Q);press(KEY_S);assert(m.track==1);
    assert(stage_touch(&m,250,150,1));
    assert(stage_touch(&m,400,400,0));
    for(int j=0;j<5;j++) assert(current(&m)->note[j]==1);
    assert(!m.bank[7][0].note[0]);
    undo();assert(!current(&m)->note[2]);
    undo();assert(current(&m)->note[2]);
    press(S_OR_O); assert(m.bank[1][1].note[4]);
    press(FLIP);assert(m.tracks[1].next==1 && m.tracks[1].slot==0);
    press(LIST_KEY);assert(m.flow.error==4);
    assert(stage_touch(&m,440,150,1));
    render(&m,0,88200);
    assert(m.tracks[1].slot==1 && m.flow.old==16);
    assert(!stage_touch(&m,540,150,0));
    assert(!current(&m)->note[8]);
    press(P);assert(m.flow.page==DRAW_VIEW && m.playing);
    press(Q);assert(stage_touch(&m,431,200,1));
    assert(current(&m)->note[8] && !m.bank[1][0].note[8]);
    press(BACK);assert(m.flow.page==BEAT_VIEW && m.playing);
    press(LIST_KEY);press(LEFT);press(ENTER);
    assert(m.song.length==3 && m.song.row[2].bars==3 && m.song.row[2].scene==3);
    assert(m.scenes.bank[2].slot[1]==1 && m.playing);
    m.scenes.used=255;press(LIST_KEY);press(ENTER);assert(m.flow.error==2 && m.song.length==3);
    press(EIWA);assert(m.song.mode && m.song.pos==2 && !m.playing && !m.flow.page);
    init();m.song.row[0].shift[1]=3; m.scenes.bank[0].muted=4;
    press(TOOLS_KEY);press(RIGHT);press(Q);press(N);
    assert(song_shift(&m)==3 && m.muted==4);
    press(SPACE5);press(FLIP);render(&m,0,88200);
    press(BACK);assert(!m.muted && !m.playing && m.tracks[0].slot==0);
    press(BACK);assert(m.flow.page==PARTS_VIEW && m.flow.bar==1);
    init();assert(stage_touch(&m,565,260,1));
    assert(m.flow.linked && m.track==1 && !m.song.mode);
    press(N);press(SPACE5);press(P);press(E);
    press(SHIFT); assert(m.flow.fine && m.playing);
    current(&m)->motion.mod[CUTOFF][3]=76;
    assert(stage_touch(&m,190,200,1));
    assert(m.cursor==3 && pen_read(&m,3)==76);
    assert(stage_touch(&m,600,194,0));
    assert(m.cursor==3 && pen_read(&m,3)==77 && !pen_read(&m,11));
    press(H);assert(pen_read(&m,3)==85);
    press(B_OR_M);assert(m.motion_page && m.flow.detail && m.motion_tab==MOTION_MOD && m.lane==CUTOFF);
    press(R);assert(pen_read(&m,3)==86);
    undo();assert(pen_read(&m,3)==85);
    press(BACK);assert(m.flow.page==DRAW_VIEW && m.cursor==3 && m.playing && m.flow.fine);
    press(BACK);press(BACK);press(BACK);
    assert(m.flow.page==PARTS_VIEW && m.track==1 && !m.playing);
    puts("SONG tile -> BEAT -> DRAW -> FINE -> MOTION -> undo and return OK");
    puts("BEAT: row latch, undo, side boundaries, DRAW, commit, scene full, linked return OK");

    init();
    press(TOOLS_KEY); assert(m.flow.page==PARTS_VIEW);
    press(RIGHT); press(X);
    assert(m.song.row[0].shift[1]==1 && !m.song.row[1].shift[1]);
    press(Q);
    assert(m.flow.linked && !m.song.mode && flow_refs(&m,0,0)==2);
    press(BACK); assert(m.flow.page==PARTS_VIEW && m.flow.bar==1);
    press(S_OR_O);
    assert(m.song.row[0].scene==3 && m.scenes.used==7 && m.tracks[0].slot==1);
    assert(m.song.row[1].scene==1 && m.scenes.bank[0].slot[0]==0);
    assert(current(&m)->note[0]==3 && flow_refs(&m,0,1)==1);
    press(ENTER);assert(!current(&m)->note[0] && m.bank[0][0].note[0]==3);
    press(P);assert(m.flow.page==DRAW_VIEW);
    const unsigned keys[]={Q,W,E,R,KEY_T,Y,T_OR_U};
    const unsigned top[]={12,8,128,128,100,8,9};
    for (unsigned j=0;j<PEN_COUNT;j++) {
        press(keys[j]); assert(m.flow.lane==j);
        Pattern org=*current(&m);
        assert(flow_touch(&m,28,382,1) && flow_touch(&m,810,142,0));
        assert(pen_read(&m,15)==top[j]);
        for (unsigned k=2;k<16;k++) assert(pen_read(&m,k)>=pen_read(&m,k-1));
        undo();assert(!memcmp(&org,current(&m),sizeof org));
        undo();assert(pen_read(&m,15)==top[j]);
    }
    assert(current(&m)->motion.filter==1);
    press(BACK);press(BACK);press(BACK);
    assert(m.song.mode && !m.flow.page && !m.song.pos);
    m.scenes.used=255;press(TOOLS_KEY);
    Song before=m.song;
    press(S_OR_O);
    assert(m.flow.error==2 && !memcmp(&before,&m.song,sizeof before));
    init();
    m.song.row[0]=(Entry){.bars=4,.part={{0,10}}};
    m.bank[0][1].note[2]=9;
    assert(flow_touch(&m,238,134,1));
    press(S_OR_O);
    assert(m.song.row[0].part[0].pair==1 && m.bank[0][3].note[2]==9);
    init();
    press(SPACE5); press(TEMPO_DEC); assert(m.flow.armed);
    render(&m,0,88200*3);
    assert(m.flow.count==1 && m.flow.run[0].bars==2);
    press(X);render(&m,0,88200*2);
    press(SPACE5);
    assert(!m.playing && m.flow.page==TAKE_VIEW && m.flow.count==2);
    assert(m.flow.run[0].bars==3 && m.flow.run[1].scene==2);
    press(A);
    assert(m.song.length==4 && m.song.pos==2 && m.song.row[3].scene==2);
    undo();assert(m.song.length==2);
    init();
    press(SPACE5);press(TEMPO_DEC);render(&m,0,88200*2);press(SPACE5);press(BACK);
    assert(!m.flow.page && m.song.length==2);
    m.song.loop=1;press(SPACE5);press(TEMPO_DEC);render(&m,0,88200*19);press(SPACE5);
    unsigned before_bars=m.song.row[0].bars;
    // Replace is two-step: the first ENTER only arms it, the song is
    // untouched; BACK disarms without discarding the take.
    press(ENTER);
    assert(m.flow.page==TAKE_VIEW && m.flow.confirm && m.song.length==2 && m.song.row[0].bars==before_bars);
    press(BACK);
    assert(m.flow.page==TAKE_VIEW && !m.flow.confirm && m.flow.count);
    press(ENTER);press(ENTER);
    assert(m.song.length==2 && m.song.row[0].bars==16 && m.song.row[1].bars==2);
    puts("PARTS / clone isolation / seven pen lanes / gesture undo / TAKE append, cancel and replace OK");
}
