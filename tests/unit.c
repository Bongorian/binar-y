#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "machine.h"
#include "live_keys.h"

static void live_test(void) {
    uint64_t chord=(1ull<<C)|(1ull<<D)|(1ull<<KEY_S);
    PaintKeys q={0};
    for (int n=0;n<3;n++) {
        paint_sample(&q,chord); paint_sample(&q,chord); paint_sample(&q,chord);
        paint_sample(&q,0); paint_sample(&q,0);
    }
    assert(q.length==6 && !q.drops);
    while (q.length) { assert(paint_pop(&q)==chord); assert(!paint_pop(&q)); }
    StageHold h={chord,chord};
    assert(editor_keys(&h,chord|(1ull<<SPACE5))==1ull<<SPACE5);
    assert(!editor_keys(&h,0) && !editor_keys(&h,chord));
    assert(!editor_keys(&h,0) && !editor_keys(&h,0));
    assert(editor_keys(&h,chord)==chord);
    PadScan ps={0};
    for (unsigned i=0;i<65536;i++) assert(pad_mask(pad_bits(i))==i);
    assert(!pad_sample(&ps,1,0,0xfffffff0u));
    assert(pad_sample(&ps,3,0,2984)==1);
    assert(pad_sample(&ps,7,0,5984)==2);
    assert(pad_sample(&ps,7,0,8984)==4);
    assert(!pad_sample(&ps,0,0,11984));
    assert(!pad_sample(&ps,7,0,14984));
    assert(ps.total==3 && ps.largest==3 && ps.max_us==3000);
    uint8_t matrix[7]={0,64,66,66,0,0,0};
    unsigned ghost=pad_mask(rectangles(matrix));
    assert(ghost==6+64+128);
    ps=(PadScan){0};
    assert(!pad_sample(&ps,ghost|1,ghost,1));
    assert(pad_sample(&ps,ghost|1,ghost,3001)==1);
    assert(!pad_sample(&ps,5,0,6001));
    assert(!pad_sample(&ps,5,0,9001));
    assert(!pad_sample(&ps,0,0,12001));
    assert(!pad_sample(&ps,0,0,15001));
    assert(!pad_sample(&ps,0x305,0,18001));
    unsigned mask=pad_sample(&ps,0x305,0,21001);
    assert(mask==0x305 && ps.largest==4);
    Machine m={.model=5,.column5=1};
    machine_init(&m);
    m.motion_page=1;
    assert(!stage_input(&m,panel_key(&m,1ull<<N,1)));
    assert(!stage_input(&m,panel_key(&m,1ull<<P,1)));
    m.motion_page=0;
    assert(!panel_key(&m,1ull<<V,1));
    assert(panel_key(&m,1ull<<SPACE5,1)==1ull<<V);
    edit(&m,1u<<V);
    assert(!stage_input(&m,pad_bits(mask)));
    assert(m.muted==5 && m.tracks[0].next && m.tracks[1].next);
    assert(panel_key(&m,1ull<<RIGHT,0)==1ull<<RIGHT);
    const char *legends="ZXCVBNM-";
    for (unsigned i=0;i<8;i++) {
        assert(scene_label(&m,i)[0]==legends[i]);
        uint64_t k=1ull<<scene_id[i];
        assert(scene_mask(k)==1u<<i && !pad_mask(k));
        assert(!stage_input(&m,1ull<<ENTER));
        assert(!stage_input(&m,panel_key(&m,k,1)) && m.scenes.stored==i+1);
        assert(!stage_input(&m,k) && m.scenes.pending==i+1 && m.playing);
    }
    assert(!stage_input(&m,1ull<<P) && !m.scenes.pending);
    stage_input(&m,1ull<<P);
    for (int i=0;i<8;i++) assert(m.tracks[i].next==1);
    stage_input(&m,1ull<<S_OR_O);
    for (int i=0;i<8;i++) assert(m.tracks[i].next==0);
    stage_input(&m,1ull<<FLIP);
    assert(m.scenes.pending==8);
    assert(stage_input(&m,panel_key(&m,1ull<<SPACE5,1))==1u<<V);
    assert(!stage_input(&m,panel_key(&m,1ull<<LIST_KEY,1)) && m.fx_page);
    assert(!stage_input(&m,1ull<<P) && m.fx.send[0]==5);
    assert(!stage_input(&m,1ull<<S_OR_O) && m.fx.send[0]==4);
    assert(stage_touch(&m,139,127,1) && m.fx.enabled==1);
    assert(!stage_input(&m,panel_key(&m,1ull<<SHIFT,1)) && m.fx.enabled==1);
    assert(!stage_input(&m,panel_key(&m,1ull<<L,1)) && !m.fx.enabled);
    assert(stage_touch(&m,139,127,1) && m.fx.enabled==1);
    assert(stage_touch(&m,180,127,1) && m.fx.send[0]==1);
    assert(stage_touch(&m,360,388,0) && m.fx.send[0]==8 && m.fx.send[7]==4);
    assert(stage_touch(&m,448,140,1) && m.fx.steps==1);
    assert(stage_touch(&m,730,199,0) && m.fx.steps==4 && m.fx.feedback==4);
    assert(stage_touch(&m,811,200,1) && m.fx.feedback==5);
    assert(!stage_touch(&m,811,200,0) && m.fx.feedback==5);
    assert(stage_touch(&m,739,288,1) && m.fx.drive==8);
    assert(stage_touch(&m,590,364,1) && m.fx.comp==4);
    assert(stage_touch(&m,511,452,1) && m.fx.bypass);
    assert(stage_touch(&m,HEADER_FX_X+12,HEADER_FX_Y+5,1) && !m.fx_page);
    assert(!stage_touch(&m,600,445,0) && m.scenes.pending==8);
    edit(&m,1u<<V);
    edit(&m,1u<<SYMBOL);
    for (unsigned i=0;i<8;i++) {
        stage_input(&m,1ull<<ERASE);
        assert(m.scene_pick);
        assert(!stage_input(&m,panel_key(&m,1ull<<scene_id[i],1)));
        assert(!m.scene_pick && m.song.row[m.song.pos].scene==i+1);
    }
    stage_input(&m,1ull<<ERASE);
    assert(m.scene_pick && !stage_touch(&m,542,136,1));
    assert(stage_touch(&m,802,340,1) && !m.scene_pick && m.song.row[m.song.pos].scene==8);
    stage_input(&m,1ull<<ERASE);
    stage_input(&m,1ull<<SHIFT);
    unsigned n=m.song.length;
    for (unsigned j=0;j<3;j++) {
        assert(m.scene_pick==2);
        stage_input(&m,1ull<<scene_id[j]);
        assert(m.song.length==n+1+j && m.song.row[m.song.pos].scene==j+1);
    }
    stage_input(&m,1ull<<ENTER);
    assert(!m.scene_pick);
    edit(&m,1u<<V);
    stage_input(&m,1ull<<P);
    for (int t=0;t<8;t++) assert(song_next(&m,t)&1);
    stage_input(&m,1ull<<S_OR_O);
    for (int t=0;t<8;t++) assert(!(song_next(&m,t)&1));
    puts("SH5 pad debounce, overlapping edges, ghost rectangle, simultaneous mute and A/B OK");
}
#include "midi.h"

static Entry entry(unsigned slot,unsigned bars) {
    Entry e={.bars=bars};
    e.part[0]=part_for(slot);
    return e;
}


static void test_patches(void) {
    Machine m={0};
    machine_init(&m);
    assert(!current(&m)->locks && current(&m)->live.tone==RASP && current(&m)->live.drive==6 && current(&m)->live.crush==2);
    edit(&m,1<<Y);
    assert(!current(&m)->locks);
    edit(&m,1<<C);
    edit(&m,1<<Y);
    edit(&m,1<<A);
    edit(&m,1<<I);
    assert(current(&m)->locks==1 && patch_at(current(&m),0)->tone==BEND && patch_at(current(&m),0)->octave==1);
    assert(current(&m)->live.tone==RASP && !current(&m)->live.octave);
    edit(&m,1<<SHIFT);
    for (m.field=DRIVE;m.field<=CRUSH;++m.field)
        for (int i=0;i<20;++i) edit(&m,1<<R);
    assert(current(&m)->stored[0].drive==15 && current(&m)->stored[0].crush==15);
    for (m.field=DRIVE;m.field<=CRUSH;++m.field)
        for (int i=0;i<20;++i) edit(&m,1<<E);
    m.field=MODEL;
    edit(&m,1<<SHIFT);
    assert(!current(&m)->stored[0].drive && !current(&m)->stored[0].crush);
    edit(&m,1<<X);
    edit(&m,1<<A);
    edit(&m,1<<A);
    assert(current(&m)->live.tone==FOLD && current(&m)->live.drive==6);
    edit(&m,1<<V);
    Voice ref;
    voice_reset(&ref);
    int previous=0;
    for (int i=0;i<5000;i+=2) {
        int raw=synth(&ref,&current(&m)->stored[0],1,i*120);
        int expected=raw<0?-((-raw+2)/4):(raw+2)/4;
        assert((int16_t)frame(&m)==(previous+expected)>>1);
        assert((int16_t)frame(&m)==expected);
        previous=expected;
    }
    assert((int16_t)frame(&m)==previous>>1);
    for (int i=5001;i<5513;++i) assert(!frame(&m));
    assert(!frame(&m) && m.step==1);
    edit(&m,1<<Z);
    edit(&m,1<<Y);
    assert(!current(&m)->locks && patch_at(current(&m),0)==&current(&m)->live);
    edit(&m,1<<Y);
    edit(&m,1<<D);
    assert(!current(&m)->locks && !current(&m)->note[0]);
    edit(&m,1<<C);
    edit(&m,1<<Y);
    for (int i=0;i<12;++i) edit(&m,1<<C);
    assert(!current(&m)->locks && !current(&m)->note[0]);
    puts("Snapshot, isolated editing, locked rendering, release and erase OK");
}

static void test_synth(void) {
    int peaks[MODELS]={0};
    unsigned cases=0;
    // One probe tone per case. Include extreme signal paths and all note indices.
    for (int tone=0;tone<MODELS;++tone) if (!is_pcm(tone))
    for (int octave=0;octave<3;++octave)
    for (int drive=0;drive<16;++drive)
    for (int crush=0;crush<=(int)max_crush(tone);++crush)
    for (int note=1;note<=12;++note) {
        Patch p={tone,octave,drive,crush,0,0,0,0};
        int lo=0,hi=0;
        Voice v;
        voice_reset(&v);
        for (unsigned t=0;t<600000;t+=400) {
            int s=synth(&v,&p,note,t);
            assert(s>=-1024 && s<=1024);
            if (!t) assert(!s);
            if (s>hi) hi=s;
            if (s<lo) lo=s;
        }
        assert(hi>40 && lo< -40);
        int peak=hi> -lo?hi:-lo;
        if (peak>peaks[tone]) peaks[tone]=peak;
        ++cases;
    }
    printf("%u synth cases, peaks",cases);
    for (int i=0;i<MODELS;++i) if (!is_pcm(i)) printf(" %d",peaks[i]);
    puts(" OK");
}

// Characterization net for panel_key (M4): the SH5 remap layer is a long
// stateful chain; these pin its current behaviour branch by branch so a
// future table-driven rewrite has something to be proven against.
static void test_motion_tabs(void) {
    Machine m={0}; machine_init(&m);
    m.model=5; m.column5=1;
    stage_input(&m,1ull<<SPACE_OR_DOWN);
    assert(m.motion_page && m.motion_tab==MOTION_MIDI);
    stage_input(&m,1ull<<A); assert(m.motion_tab==MOTION_MOD);
    stage_input(&m,1ull<<A); assert(m.motion_tab==MOTION_GROOVE);
    stage_input(&m,1ull<<A); assert(m.motion_tab==MOTION_TRIG);
    stage_input(&m,1ull<<A); assert(m.motion_tab==MOTION_MIDI);
    stage_input(&m,1ull<<ERASE); assert(m.motion_tab==MOTION_TRIG);
    stage_input(&m,1ull<<ERASE); assert(m.motion_tab==MOTION_GROOVE);
    stage_input(&m,1ull<<A); assert(m.motion_tab==MOTION_TRIG);
    puts("MOTION: A / ERASE walk all tabs forward and reverse OK");
}

static void test_panel_key(void) {
    // machine_init sets only selected fields; the panel layer reads the
    // whole state, so start from a zeroed machine like the firmware does.
    Machine m={0}; machine_init(&m);
    // SH4 (model != 5) is the identity map.
    m.model=4;
    assert(panel_key(&m,1ull<<E,0)==1ull<<E);
    assert(panel_key(&m,1ull<<TEMPO_INC,0)==1ull<<TEMPO_INC);
    m.model=5; m.column5=1;
    // Fixed remaps.
    assert(panel_key(&m,1ull<<TEMPO_INC,0)==1ull<<VOL_UP);
    assert(panel_key(&m,1ull<<MINUS5,0)==1ull<<VOL_DOWN);
    assert(!panel_key(&m,1ull<<UNUSED56,0));
    // Column5 live (playing, no studio): L/R pass through as themselves
    // (stage_input turns them into pad-row keys); TEMPO_DEC is the SONG
    // origin and is consumed.
    m.playing=1;
    assert(panel_key(&m,1ull<<LEFT,0)==1ull<<LEFT);
    assert(panel_key(&m,1ull<<RIGHT,0)==1ull<<RIGHT);
    assert(!panel_key(&m,1ull<<TEMPO_DEC,0));
    // EIWA is the VOICE origin: while playing it opens the studio VOICE.
    assert(!panel_key(&m,1ull<<EIWA,0) && m.sound_page && m.studio);
    m.playing=0;
    m.sound_page=0; m.studio=0;
    // EIWA stopped opens VOICE; SYMBOL stopped is LISTEN (ROW MUTE).
    assert(!panel_key(&m,1ull<<EIWA,0) && m.sound_page);
    m.sound_page=0;
    assert(panel_key(&m,1ull<<SYMBOL,0)==1ull<<LISTEN);
    // P / N have no column5 panel meaning.
    assert(!panel_key(&m,1ull<<P,0));
    assert(!panel_key(&m,1ull<<N,0));
    // PREP: SPACE5 plays, ENTER writes C on a rest and D on a note,
    // ERASE deletes, L/R step the cursor keys, FLIP leaves PREP.
    m.studio=PREP;
    assert(panel_key(&m,1ull<<SPACE5,0)==1ull<<V);
    assert(panel_key(&m,1ull<<ENTER,0)==1ull<<C);
    // PREP edits the opposite slot: its note decides C versus D.
    m.bank[m.track][m.tracks[m.track].slot^1].note[m.cursor]=5;
    assert(panel_key(&m,1ull<<ENTER,0)==1ull<<D);
    assert(panel_key(&m,1ull<<ERASE,0)==1ull<<D);
    assert(panel_key(&m,1ull<<LEFT,0)==1ull<<Z);
    assert(panel_key(&m,1ull<<RIGHT,0)==1ull<<X);
    assert(!panel_key(&m,1ull<<FLIP,0) && !m.studio);
    // HOME fixed menu (M9): rows keep their destination; the other mode's
    // rows are inert. Navigation wraps over 10 items.
    m.home=1; assert(!panel_key(&m,1ull<<UP,0) && m.home==10);
    assert(panel_key(&m,1ull<<ENTER,0)==1ull<<T_OR_U && !m.home);
    m.home=2; assert(panel_key(&m,1ull<<ENTER,0)==1ull<<ERASE);       // TONES, grid
    m.home=3; assert(!panel_key(&m,1ull<<ENTER,0));                    // SCENES inert in grid
    m.home=6; assert(panel_key(&m,1ull<<ENTER,0)==1ull<<SPACE_OR_DOWN); // MOTION, grid
    m.home=7; assert(!panel_key(&m,1ull<<ENTER,0));                    // ROW MUTE inert in grid
    m.song.mode=1;
    m.home=2; assert(!panel_key(&m,1ull<<ENTER,0));                    // TONES inert in song
    m.home=3; assert(panel_key(&m,1ull<<ENTER,0)==1ull<<ERASE);       // SCENES, song
    m.home=7; assert(panel_key(&m,1ull<<ENTER,0)==1ull<<LISTEN);      // ROW MUTE, song
    m.song.mode=0;
    puts("PANEL: SH4 identity, fixed remaps, live tempo keys, PREP keys OK");
}

static void test_decay_color(void) {
    // DECAY 15 must gut the tail of the gate while DECAY 0 sustains it;
    // the attack (first samples) stays comparable.
    for (int pass=0;pass<2;++pass) {
        Voice v; voice_reset(&v);
        Patch p={RASP,1,6,0,0,pass?15:0,0,0};
        long head=0,tail=0;
        for (unsigned tick=0;tick<600000;tick+=240) {
            int s=synth(&v,&p,5,tick);
            if (tick<60000) head+=s<0?-s:s;
            if (tick>=540000) tail+=s<0?-s:s;
        }
        if (!pass) assert(tail>head/4);
        else assert(tail<head/16);
    }
    // COLOR reaches the ACID filter: same patch, different colour,
    // audibly different render.
    long a=0,b=0;
    for (int pass=0;pass<2;++pass) {
        Voice v; voice_reset(&v);
        Patch p={ACID,1,8,0,0,0,pass?15:0,0};
        long sum=0;
        for (unsigned tick=0;tick<120000;tick+=240) {
            int s=synth(&v,&p,5,tick);
            sum+=s<0?-(long)s*s:s*s;
        }
        if (!pass) a=sum; else b=sum;
    }
    assert(a && b && (a>b?a-b:b-a)*4>(a>b?a:b));
    puts("DECAY gate-relative fall and COLOR voicing OK");
}

static void test_sub_depth(void) {
    // Project onto a square at C1 (32.7 Hz), two octaves below the
    // written C3. Discard the first cycle to avoid measuring the attack.
    int64_t band[2]={0};
    for (unsigned depth=0;depth<2;++depth) {
        Voice v;
        voice_reset(&v);
        Patch p={.tone=SUB,.octave=1,.drive=12,.color=depth?15:0};
        uint32_t phase=0;
        for (unsigned i=0;i<3372;++i) {
            phase+=25480119u>>2;
            int s=synth(&v,&p,1,i*120);
            assert(s>=-1024 && s<=1024);
            if (i>=675) band[depth]+=phase>>31?-s:s;
        }
        if (band[depth]<0) band[depth]=-band[depth];
    }
    assert(band[1]>180000 && band[1]>5*band[0]);
    puts("SUB: depth adds the two-octave fundamental within the voice limit OK");
}

static void test_wave_model(void) {
    Machine m={0};
    machine_init(&m);
    // The factory bank is present and the sine peaks at full scale.
    assert(m.waves[0][8]==127 && m.waves[0][24]==-127);
    // A square table renders a square: both polarities appear with
    // comparable energy over a few cycles (attack ramp excluded).
    Voice v; voice_reset(&v);
    Patch p={WTAB,2,0,0,0,0,2,0}; // color 2 = square wave
    v.wave=m.waves[p.color];
    long pos=0,neg=0;
    for (unsigned tick=0;tick<300000;tick+=240) {
        int s=synth(&v,&p,9,tick);
        if (tick<20000) continue;
        if (s>0) pos+=s; else neg-=s;
    }
    assert(pos>100000 && neg>100000 && pos<neg*3 && neg<pos*3);
    // A silent table renders silence (drive 0, no saturation lift).
    static const int8_t zero[WAVE_POINTS]={0};
    voice_reset(&v); v.wave=zero;
    Patch q={WTAB,1,0,0,0,0,0,0};
    long sum=0;
    for (unsigned tick=0;tick<60000;tick+=240) sum+=synth(&v,&q,5,tick);
    assert(sum==0);
    m.wave_page=1;
    m.wave_no=2;
    memset(m.waves[2],0,sizeof m.waves[2]);
    stage_input(&m,1ull<<SYMBOL);
    uint32_t audio[128];
    render(&m,audio,sizeof audio/sizeof *audio);
    for (unsigned i=0;i<sizeof audio/sizeof *audio;++i) assert(!audio[i]);
    m.wave_no=0;
    stage_input(&m,1ull<<SYMBOL);
    render(&m,audio,sizeof audio/sizeof *audio);
    unsigned nonzero=0;
    for (unsigned i=0;i<sizeof audio/sizeof *audio;++i) nonzero|=audio[i];
    assert(nonzero);
    puts("WAVE: factory bank, table playback, audition and silent table OK");
}

static void test_drive(void) {
    // DRIVE reaches every synthesized model through the shared saturation
    // stage: renders at drive 0 and drive 15 must differ somewhere, for
    // every non-PCM model. (Per-model DRIVE terms were tried and reverted:
    // the stored values in factory content were voiced against the shared
    // stage alone, so a second DRIVE role re-voices shipped content.)
    for (int tone=0;tone<MODELS;++tone) if (!is_pcm(tone)) {
        int differ=0;
        Voice v; voice_reset(&v);
        Voice w; voice_reset(&w);
        Patch p={tone,1,0,0,0,0,0,0},q={tone,1,15,0,0,0,0,0};
        for (unsigned t=0;t<600000 && !differ;t+=300)
            differ=synth(&v,&p,5,t)!=synth(&w,&q,5,t);
        assert(differ);
    }
    puts("DRIVE reaches every model via the shared saturation stage OK");
}

static void test_patterns(void) {
    Machine m={0};
    machine_init(&m);
    edit(&m,1<<LEFT);
    assert(m.tracks[0].slot==7 && m.tracks[0].next==7 && !m.changed);
    edit(&m,1<<RIGHT);
    edit(&m,1<<C);
    edit(&m,1<<Y);
    edit(&m,1<<A);
    edit(&m,1<<UP);
    assert(m.tracks[0].slot==1 && m.notice==COPY_OK && !memcmp(&m.bank[0][0],&m.bank[0][1],sizeof(Pattern)));
    edit(&m,1<<D);
    assert(m.bank[0][0].note[0]==1 && !m.bank[0][1].note[0]);
    edit(&m,1<<A);
    edit(&m,1<<LEFT);
    edit(&m,1<<UP);
    assert(m.tracks[0].slot==2); // Even a custom patch with no notes is occupied.
    for (int i=3;i<SLOTS;++i) edit(&m,1<<UP);
    edit(&m,1<<UP);
    assert(m.notice==COPY_FULL && m.tracks[0].slot==7);
    edit(&m,1<<V);
    edit(&m,1<<RIGHT);
    edit(&m,1<<RIGHT);
    assert(m.tracks[0].slot==7 && m.tracks[0].next==1);
    edit(&m,1<<UP);
    assert(m.notice==STOP_FIRST && m.tracks[0].next==1);
    edit(&m,1<<V);
    assert(m.tracks[0].slot==7 && m.tracks[0].next==7 && !m.playing);
    for (unsigned bpm=50;bpm<=200;bpm+=5) {
        Machine t={.playing=1,.bpm=bpm};
        for (unsigned bar=1;bar<=4;++bar) {
            unsigned old=t.tracks[0].slot;
            edit(&t,1<<RIGHT);
            edit(&t,1<<LEFT);
            assert(t.tracks[0].next==old);
            edit(&t,1<<LEFT);
            edit(&t,1<<X);
            unsigned count=0, initial=t.tick;
            do {
                assert(t.tracks[0].slot==old && t.cursor==1);
                frame(&t);
                ++count;
            } while (count*bpm+initial<661500*16);
            assert(t.step==0 && t.tracks[0].slot==(old+7)%8 && t.cursor==0 && t.tracks[0].next==t.tracks[0].slot);
            assert(t.tick==count*bpm+initial-661500*16);
        }
    }
    puts("8-slot copy, queue replace/cancel/stop and 124 exact bar boundaries OK");
}

#define press(key) edit(&m,1u<<(key))
static void test_song(void) {
    Machine m={0};
    machine_init(&m);
    Song *s=&m.song;
    press(SYMBOL);
    press(V);
    assert(s->mode && !m.playing && m.notice==SONG_EMPTY);
    press(C);
    press(R);
    press(C);
    press(FLIP);
    press(E);
    assert(s->length==2 && s->pos==1 && s->row[0].bars==2 && s->row[1].bars==1);
    press(J);
    assert(s->pos==0 && !side_at(&s->row[1],0,0) && m.tracks[0].slot==1);
    press(L);
    press(LEFT);
    press(C);
    press(Z);
    assert(s->length==3 && side_at(&s->row[1],0,0)==6 && side_at(&s->row[2],0,0)==1);
    press(D);
    assert(s->pos==1 && s->length==2 && m.tracks[0].slot==1);
    press(SYMBOL);
    press(LEFT);
    press(C);
    press(UP);
    // Slot 1 is a deliberate silent song reference. Copy must skip it.
    assert(m.tracks[0].slot==2);
    press(SYMBOL);
    assert(m.tracks[0].slot==1);
    press(UP);
    assert(m.playing && s->pos==1);
    press(LEFT);
    press(C);
    press(D);
    press(SYMBOL);
    assert(s->length==2 && s->pos==1 && s->mode && m.notice==STOP_FIRST);
    press(V);
    assert(!m.playing && s->pos==1);
    press(V);
    assert(m.playing && s->pos==0 && !m.tracks[0].slot && !s->pass);
    m.bpm=145;
    press(A);
    // Run two laps, disarm loop during lap two. No rounding drift.
    const unsigned units=16*661500;
    unsigned elapsed=0;
    for (unsigned bar=0;bar<6;++bar) {
        if (bar==4) press(A);
        unsigned due=((bar+1)*units+m.bpm-1)/m.bpm;
        while (elapsed<due) {
            assert(m.playing && s->pos==(bar%3==2) && m.tracks[0].slot==s->pos);
            assert(s->pass==(bar%3==1));
            frame(&m);
            ++elapsed;
        }
        if (bar<5) assert(!m.step && m.tick==elapsed*m.bpm-(bar+1)*units);
    }
    assert(!m.playing && s->ended && !m.tick && !frame(&m));
    press(V);
    assert(m.playing && !s->ended && !s->pos && !s->pass);
    press(V);
    for (int i=0;i<70;++i) press(C);
    assert(s->length==SONG_ROWS && s->pos==62 && m.notice==SONG_FULL);
    press(RIGHT);
    assert(s->pos==63 && m.tracks[0].slot==1);
    press(Y);
    assert(s->pos==55);
    press(I);
    press(I);
    assert(s->pos==63 && m.tracks[0].slot==1);
    for (int i=0;i<22;++i) press(R);
    assert(s->row[63].bars==MAX_BARS);
    for (int i=0;i<22;++i) press(E);
    assert(s->row[63].bars==1);
    for (int i=0;i<64;++i) press(D);
    assert(!s->length && !s->pos && !m.playing);
    // Longest order, exercise every boundary including 8-page transitions.
    for (int i=0;i<64;++i) s->row[i]=entry(i%8,MAX_BARS);
    s->length=64;
    press(V);
    for (int i=0;i<1024;++i) {
        assert(m.playing && s->pos==i/16 && s->pass==i%16 && m.tracks[0].slot==(i/16)%8);
        m.step=15;
        m.tick=661500-m.bpm;
        frame(&m);
    }
    assert(!m.playing && s->ended);
    puts("Song insert, swap, delete, silent cue, start, two laps, stop and 1024 boundaries OK");
}

static void step_bar(Machine *m) {
    m->step=15;
    m->tick=661500-m->bpm;
    frame(m);
    assert(!m->step && !m->tick);
}

static uint32_t pop(Machine *m) {
    MidiOut *q=&m->tx;
    assert(q->count && !q->overflow);
    uint32_t v=q->packet[q->rd];
    q->rd=(q->rd+1)%EVENTS;
    --q->count;
    return v;
}

static void test_motion(void) {
    for (int model=4;model<=5;++model) {
        Machine m={.model=model,.ports=MIDI_RX|MIDI_TX};
        machine_init(&m);
        Pattern *p=current(&m);
        Motion *v=&p->motion;
        uint8_t raw[7]={0};
        raw[2]=model==4?64:16;
        assert(keys(model,raw)==1ull<<SPACE_OR_DOWN);
        stage_input(&m,keys(model,raw));
        assert(m.motion_page && !occupied(p));
        // A controller can audition the voice but never writes notes, even
        // with velocity, aftertouch, duplicate keys or keys outside the range.
        const uint8_t on[]={9,0x95,48,87},off[]={8,0x85,48,63};
        const uint8_t more[]={9,0x95,72,64,9,0x95,12,64,9,0x90,48,0,11,0xb0,22,127};
        assert(!midi_receive(&m,on,4) && m.monitor_key==48 && m.audition_note==1);
        midi_receive(&m,more,sizeof more);
        assert(m.monitor_key==48 && m.audition.octave==1 && !m.fx.drive);
        unsigned audible=0;
        for (unsigned j=0;j<128;++j) audible|=frame(&m);
        assert(audible);
        midi_receive(&m,off,4);
        assert(!m.audition_note && !frame(&m) && !m.changed && !m.tx.count && !occupied(p));
        stage_input(&m,1u<<C);
        stage_input(&m,1u<<Z);
        stage_input(&m,1u<<H);
        stage_input(&m,1u<<UP);
        assert(occupied(p) && v->lane[0][0]==96 && v->lane[0][15]==8 && v->lane[0][7]==55);
        stage_input(&m,1u<<ENTER);
        assert(!v->lane[0][7] && m.notice==UNDONE);
        stage_input(&m,1u<<ENTER);
        assert(v->lane[0][7]==55 && m.notice==REDONE);
        stage_input(&m,1u<<X);
        stage_input(&m,1u<<SHIFT);
        stage_input(&m,1u<<I);
        const uint8_t cc[]={11,0xb2,119,12,11,0xb2,80,127};
        assert(m.learn==1 && midi_receive(&m,cc,sizeof cc));
        assert(v->cc[0]==120 && !m.learn && !v->lane[1][0] && !m.muted);
        stage_input(&m,1u<<R);
        assert(v->lane[1][0]==1); // MIDI value zero
        stage_input(&m,1u<<SHIFT);
        stage_input(&m,1u<<C);
        assert(v->lane[2][0]==65 && v->cc[1]==72);
        stage_input(&m,1u<<UP);
        assert(m.notice==NEED_ENDS);
        stage_input(&m,1u<<I);
        stage_input(&m,1u<<BACK);
        assert(!m.learn && m.motion_page);
        for (int i=0;i<3;++i) stage_input(&m,1u<<RIGHT);
        for (int i=0;i<17;++i) stage_input(&m,1u<<H);
        assert(v->program==128);
        stage_input(&m,1u<<RIGHT);
        for (int i=0;i<4;++i) stage_input(&m,1u<<G);
        assert(v->transpose==-24);
        stage_input(&m,1u<<BACK);
        edit(&m,1u<<C);
        edit(&m,1u<<J); edit(&m,1u<<X); edit(&m,1u<<L);
        assert(v->lane[0][1]==96 && v->lane[1][1]==1 && v->lane[2][1]==65);
        edit(&m,1u<<D); // CC automation across a rest
        edit(&m,1u<<UP);
        assert(!memcmp(v,&current(&m)->motion,sizeof *v));
        m.routing.route[0]=LAYER;
        edit(&m,1u<<V);
        assert(m.gain[0]==48);
        frame(&m);
        assert(pop(&m)==0x007fc00cu && pop(&m)==0x0077b00bu);
        assert(pop(&m)==0x4047b00bu && pop(&m)==0x600c9009u && !m.tx.count);
        render(&m,0,5513);
        assert(pop(&m)==0x000c8008u && pop(&m)==0x0077b00bu);
        assert(pop(&m)==0x4047b00bu && !m.tx.count);
        edit(&m,1u<<V);
        edit(&m,1u<<LISTEN);
        assert(pop(&m)==0x007fc00cu && pop(&m)==0x0077b00bu);
        assert(pop(&m)==0x4047b00bu && pop(&m)==0x600c9009u);
    }
    Machine m={.ports=MIDI_TX};
    machine_init(&m);
    m.routing.clock=1;
    for (unsigned i=0;i<TRACKS;++i) {
        Pattern *p=&m.bank[i][0];
        m.routing.route[i]=EXTERNAL;
        p->note[0]=1;
        p->motion=(Motion){.program=128,.cc={1,120},.transpose=24};
        p->motion.lane[1][0]=128;
        p->motion.lane[2][0]=1;
    }
    edit(&m,1u<<V);
    frame(&m);
    assert(m.tx.count==34 && pop(&m)==0xfa0f && pop(&m)==0xf80f);
    for (int j=0;j<32;++j) assert((pop(&m)&15)==(j<8?12:j<24?11:9));
    edit(&m,1u<<V);
    assert(m.tx.count==9 && !m.tx.overflow);
    puts("MOTION: two layouts, non-writing audition, CC learn, ramps, undo, copy, velocity, PC/CC order, 8-track burst OK");
}

static void test_program_cues(void) {
    Machine m={.ports=MIDI_TX};
    machine_init(&m);
    // Two tracks with independent patches on one destination. The first
    // active track wins. A repeated scene must not restart a patch.
    for (unsigned t=0;t<2;++t) {
        m.routing.route[t]=EXTERNAL;
        m.routing.channel[t]=15;
        m.bank[t][0].motion.program=1+t;
    }
    m.song=(Song){.mode=1,.loop=1,.length=2,
        .row={{.bars=2,.scene=1},{.bars=1,.scene=2}}};
    m.scenes.used=3;
    m.scenes.bank[1].muted=1;
    edit(&m,1u<<V);
    render(&m,0,176400);
    assert(pop(&m)==0xcf0c && !m.tx.count);
    render(&m,0,88200);
    assert(pop(&m)==0x01cf0c && !m.tx.count);
    frame(&m);
    assert(pop(&m)==0xcf0c && !m.tx.count);
    edit(&m,1u<<V);
    assert(!m.tx.count);
    puts("MOTION: same-channel program priority, repeated scene, mute and loop recall OK");
}

static void test_midi_out(void) {
    for (unsigned model=4;model<=5;++model) {
        Machine m={.model=model,.ports=MIDI_TX};
        machine_init(&m);
        stage_input(&m,1ull<<TEMPO_DEC);
        assert(m.route_page);
        stage_input(&m,1ull<<W);
        assert(m.track==1);
        stage_input(&m,1ull<<A);
        stage_input(&m,1ull<<LEFT);
        assert(m.track==0 && m.routing.route[0]==EXTERNAL && m.routing.channel[0]==15);
        stage_input(&m,1ull<<ENTER);
        assert(!m.route_page && m.changed);
        Pattern *p=current(&m);
        p->note[0]=12;
        p->locks=1;
        p->stored[0]=(Patch){RASP,2,0,0,1,0,0,0};
        m.tracks[0].level=9;
        edit(&m,1u<<LISTEN);
        assert(!m.playing && !m.audition_note && pop(&m)==0x60479f09u);
        render(&m,0,625);
        assert(!m.tx.preview && pop(&m)==0x00478f08u && !m.tx.count);
        edit(&m,1u<<LISTEN);
        stage_input(&m,1ull<<TEMPO_DEC);
        assert(pop(&m)==0x60479f09u && pop(&m)==0x00478f08u && !m.tx.count);
        stage_input(&m,1ull<<BACK);
        edit(&m,1u<<V);
        uint32_t pcm[624];
        render(&m,pcm,624);
        for (unsigned j=0;j<624;++j) assert(!pcm[j]);
        assert(pop(&m)==0x48479f09u && !m.tx.count);
        assert(!frame(&m) && pop(&m)==0x00478f08u);
        edit(&m,1u<<V);
        assert(!m.tx.count);
        stage_input(&m,1ull<<TEMPO_DEC);
        stage_input(&m,1ull<<A);
        stage_input(&m,1ull<<BACK);
        assert(m.routing.route[0]==LAYER);
        edit(&m,1u<<V);
        render(&m,pcm,128);
        assert(pcm[50] && pop(&m)==0x48479f09u);
        stage_input(&m,1ull<<Q);
        render(&m,0,1);
        assert(pop(&m)==0x00478f08u);
        stage_input(&m,1ull<<Q);
        render(&m,0,1);
        assert(!m.tx.count);
        edit(&m,1u<<V);
        edit(&m,1u<<V);
        frame(&m);
        edit(&m,1u<<V);
        assert(pop(&m)==0x48479f09u && pop(&m)==0x00478f08u && !m.tx.count);
        // Two tracks sharing one key must not cut one another off.
        m.routing.route[1]=EXTERNAL;
        m.routing.channel[1]=15;
        m.bank[1][0]=*p;
        m.bank[1][0].stored[0].gate=0;
        edit(&m,1u<<V);
        render(&m,0,625);
        assert(pop(&m)==0x48479f09u && !m.tx.count);
        edit(&m,1u<<V);
        assert(pop(&m)==0x00478f08u && !m.tx.count);
        // Crossing directly from a silent row into a scene in one refill.
        m.song=(Song){.mode=1,.length=2,.row={{.bars=1,.silent=255},{.bars=1,.scene=1}}};
        m.scenes.used=1;
        m.scenes.bank[0].muted=1;
        edit(&m,1u<<V);
        render(&m,0,88200+37);
        assert(pop(&m)==0x7f479f09u && !m.tx.count);
        render(&m,0,88200);
        assert(!m.playing && pop(&m)==0x00478f08u && !m.tx.count);
        midi_panic(&m);
        assert(m.tx.count==33 && pop(&m)==0xfc0f);
    }
    for (unsigned bpm=50;bpm<=200;bpm+=5) {
        Machine m={.ports=MIDI_TX};
        machine_init(&m);
        m.routing.clock=1;
        m.bpm=bpm;
        m.song=(Song){.mode=1,.length=1,.row={{.bars=1}}};
        edit(&m,1u<<V);
        unsigned clocks=0,stop=0,start=0,frames=0;
        while (m.playing) {
            render(&m,0,128);
            frames+=128;
            while (m.tx.count) {
                uint32_t v=pop(&m);
                if (v==0xfa0f) { assert(!clocks); ++start; }
                else if (v==0xfc0f) { assert(clocks==96); ++stop; }
                else {
                    assert(v==0xf80f && start==1);
                    unsigned target=(clocks*110250+bpm-1)/bpm;
                    assert(frames-128<=target && frames>target);
                    ++clocks;
                }
            }
        }
        assert(start==1 && stop==1 && clocks==96);
    }
    puts("MIDI OUT: both layouts, INT/EXT/BOTH, gate, mute, unison, scene, stop, panic and all 31 clock rates OK");
}

static void test_midi_map(void) {
    Machine m={0};
    machine_init(&m);
    for (unsigned t=0;t<TRACKS;++t) {
        for (unsigned v=0;v<128;++v) {
            const uint8_t cmd[]={11,0xb0+t,91,v,11,0xb0+t,80,v,
                                 11,0xb0,20,v,11,0xb0,21,v,11,0xb0,22,v,
                                 11,0xb0,23,v,11,0xb0,24,v};
            Effects before=m.fx;
            unsigned mute=m.muted,bit=1u<<t;
            midi_receive(&m,cmd,sizeof cmd);
            assert(!midi_receive(&m,cmd,sizeof cmd));
            assert(m.fx.steps==1+v/32 && m.fx.feedback==v/16);
            assert(m.fx.drive==9*v/128 && m.fx.comp==m.fx.drive && m.fx.bypass==v/64);
            assert(m.fx.enabled==((before.enabled&~bit)|(v?bit:0)));
            assert(m.muted==((mute&~bit)|(v>=64?bit:0)));
            for (unsigned i=0;i<TRACKS;++i)
                assert(m.fx.send[i]==(i==t && v?(v+15)/16:before.send[i]));
        }
    }
    const uint8_t start[]={15,0xfa,0,0};
    m.scene_pick=1;
    assert(!midi_receive(&m,start,4) && !m.playing);
    m.scene_pick=0;
    m.tone_pick=1;
    assert(!midi_receive(&m,start,4) && !m.playing);
}

static void test_scene_fx(void) {
    Machine m={.model=5};
    machine_init(&m);
    Effects original=m.fx;
    Effects a={1,1,2,3,0,0x69,{1,2,3,4,5,6,7,8}};
    Effects b={4,7,8,7,1,0xc3,{8,7,6,5,4,3,2,1}};
    press(V);
    m.fx=a;
    stage_input(&m,1ull<<ENTER);
    m.fx=b; // Store is latched on Enter, not the slot key.
    stage_input(&m,1ull<<Z);
    assert(!memcmp(&m.scenes.bank[0].fx,&a,sizeof a));
    stage_input(&m,1ull<<ENTER);
    stage_input(&m,1ull<<X);
    assert(!memcmp(&m.scenes.bank[1].fx,&b,sizeof b));
    stage_input(&m,1ull<<Z);
    assert(!memcmp(&m.fx,&b,sizeof b));
    step_bar(&m);
    assert(!memcmp(&m.fx,&a,sizeof a));
    press(V);
    assert(!memcmp(&m.fx,&a,sizeof a));
    m.fx=original;
    m.song=(Song){.mode=1,.length=3,.row={{.bars=4,.scene=1},{.bars=1},{.bars=1,.scene=2}}};
    const uint8_t start[]={15,0xfa,0,0},stop[]={15,0xfc,0,0};
    assert(midi_receive(&m,start,4) && m.playing && !memcmp(&m.fx,&a,sizeof a));
    assert(!midi_receive(&m,start,4));
    const uint8_t controls[]={11,0xb0,20,127,11,0xb0,21,0,11,0xb0,22,127,
                              11,0xb0,23,127,11,0xb0,24,64,11,0xb7,91,32,11,0xb1,80,64};
    assert(midi_receive(&m,controls,sizeof controls));
    assert(m.fx.steps==4 && !m.fx.feedback && m.fx.drive==8 && m.fx.comp==8 && m.fx.bypass);
    assert(m.fx.send[7]==2 && m.fx.enabled==0xe9 && m.muted==2);
    const uint8_t off[]={11,0xb7,91,0};
    assert(midi_receive(&m,off,4) && m.fx.send[7]==2 && m.fx.enabled==0x69);
    Effects adjusted=m.fx;
    step_bar(&m);
    assert(!memcmp(&m.fx,&adjusted,sizeof a) && !memcmp(&m.scenes.bank[0].fx,&a,sizeof a));
    const uint8_t launch[]={12,0xc0,1,0};
    stage_input(&m,1ull<<ENTER);
    assert(!midi_receive(&m,launch,4) && m.scenes.armed);
    stage_input(&m,1ull<<ENTER);
    assert(midi_receive(&m,launch,4) && midi_receive(&m,launch,4));
    assert(m.scenes.pending==2 && !memcmp(&m.fx,&adjusted,sizeof a));
    step_bar(&m);
    assert(m.scenes.manual && !memcmp(&m.fx,&b,sizeof b));
    step_bar(&m);
    assert(!m.scenes.manual && !memcmp(&m.fx,&a,sizeof a));
    step_bar(&m);
    assert(!memcmp(&m.fx,&original,sizeof original));
    step_bar(&m);
    assert(!memcmp(&m.fx,&b,sizeof b));
    assert(!midi_receive(&m,launch,4));
    step_bar(&m);
    assert(!m.playing && !memcmp(&m.fx,&original,sizeof original));
    assert(midi_receive(&m,start,4) && midi_receive(&m,stop,4));
    assert(!m.playing && !memcmp(&m.fx,&original,sizeof original));
    const uint8_t ignored[]={27,0xb0,22,127,11,0xb8,91,127,11,0xb0,22,128,
                             11,0xb1,23,127,15,0xf8,0,0,12,0xc0,3,0};
    assert(!midi_receive(&m,ignored,sizeof ignored) && !midi_receive(&m,controls,7));
    m.storage=SD_BUSY;
    assert(!midi_receive(&m,start,4) && !m.playing);
    puts("Scene FX latch, row repeats, override, restoration, MIDI PC/CC and transport OK");
}

static void test_scene_order(void) {
    for (int model=4;model<=5;++model) {
        Machine m={.model=model,.muted=0x91};
        machine_init(&m);
        Song *s=&m.song;
        press(SYMBOL);
        assert(!stage_input(&m,1ull<<ERASE) && m.notice==NO_SCENES);
        m.scenes.used=0x85;
        for (unsigned i=0;i<SCENES;++i) {
            m.scenes.bank[i].muted=(unsigned)(0xa0+i);
            for (unsigned t=0;t<8;++t) m.scenes.bank[i].slot[t]=(t+i)&7;
        }
        assert(!stage_input(&m,1ull<<ERASE) && m.scene_pick);
        assert(!stage_input(&m,1ull<<X) && m.notice==EMPTY_SCENE && !s->length);
        assert(!stage_input(&m,1ull<<BACK) && !m.scene_pick);
        assert(!stage_input(&m,1ull<<ERASE));
        assert(!stage_input(&m,1ull<<Z) && !m.scene_pick && m.changed);
        assert(s->length==1 && s->row[0].scene==1 && s->row[0].bars==1);
        press(R);
        assert(!stage_input(&m,1ull<<ERASE));
        assert(!stage_input(&m,1ull<<C));
        assert(s->row[1].scene==3 && s->row[1].bars==2);
        press(BACK);
        assert(s->length==1);
        press(BACK);
        assert(s->length==2 && s->pos==1);
        press(R);
        press(C);
        press(X);
        assert(s->row[2].scene==8);
        press(X);
        assert(s->row[2].scene==1);
        press(Z);
        press(E);
        press(E);
        assert(s->row[2].scene==8 && s->row[2].bars==1);
        press(J);
        assert(s->row[1].scene==8 && s->row[2].scene==3);
        press(L);
        press(D);
        assert(!stage_input(&m,1ull<<ERASE));
        assert(!stage_input(&m,1ull<<ERASE)); // BS followed by BS selects S8.
        press(E);
        press(E);
        assert(s->row[2].scene==8 && s->row[2].bars==1);
        press(SHIFT);
        assert(!m.bits && m.notice==UNLINK_FIRST);
        press(FLIP);
        assert(!s->row[2].scene && s->row[2].silent==0xa7);
        for (unsigned t=0;t<8;++t) assert(side_at(&s->row[2],t,0)==((t+7)&7));
        press(BACK);
        assert(s->row[2].scene==8);
        press(UP);
        assert(m.playing && m.muted==0xa7 && s->pos==2);
        press(V);
        assert(m.muted==0x91);
        press(V);
        const unsigned ids[]={1,1,3,3,3,8};
        for (int bar=0;bar<6;++bar) {
            const Scene *scene=&m.scenes.bank[ids[bar]-1];
            assert(m.playing && m.muted==scene->muted && m.scenes.current==ids[bar]);
            for (unsigned t=0;t<8;++t) {
                assert(m.tracks[t].slot==scene->slot[t]);
                assert(song_next(&m,t)==(bar==5?SLOTS:m.scenes.bank[ids[bar+1]-1].slot[t]));
            }
            step_bar(&m);
        }
        assert(!m.playing && s->ended && m.muted==0x91);
        press(A);
        press(V);
        stage_input(&m,1ull<<Q);
        assert(m.muted==0xa1);
        step_bar(&m);
        assert(m.muted==0xa0);
        stage_input(&m,1ull<<ERASE);
        step_bar(&m);
        assert(s->pos==1 && m.scenes.current==8 && m.muted==0xa7);
        stage_input(&m,1ull<<A);
        step_bar(&m);
        assert(m.scenes.current==3 && s->pass==1 && m.tracks[0].slot==3 && m.muted==0xa2);
        step_bar(&m);
        assert(s->pass==2 && m.tracks[0].slot==2);
        step_bar(&m);
        assert(s->pos==2 && !s->pass && m.muted==0xa7);
        step_bar(&m);
        assert(!s->pos && !s->pass && m.muted==0xa0);
        press(V);
        // Change a shared scene after arranging. Both occurrences must follow it.
        m.scenes.bank[0].slot[0]=7;
        m.scenes.bank[0].muted=0x33;
        press(C);
        press(FLIP);
        assert(!s->row[1].scene && s->row[1].silent==0x33);
        press(LEFT);
        press(C);
        press(V);
        for (unsigned bar=0;bar<4;++bar) {
            assert(m.tracks[0].slot==7 && m.muted==0x33);
            step_bar(&m);
        }
        assert(!s->row[s->pos].scene && m.muted==0x91 && row_cuts(&m)==0x33);
        press(V);
        s->length=SONG_ROWS;
        for (unsigned i=0;i<SONG_ROWS;++i)
            s->row[i]=(Entry){.scene=ids[i%6],.bars=MAX_BARS};
        assert(!stage_input(&m,1ull<<ERASE) && m.notice==SONG_FULL && !m.scene_pick);
        press(V);
        for (unsigned i=0;i<1024;++i) {
            assert(s->pos==i/16 && s->pass==i%16 && m.scenes.current==ids[(i/16)%6]);
            step_bar(&m);
        }
        assert(!s->pos && !s->pass);
    }
    puts("SH4/5 linked scene rows, bar counts, live return, mixed rows and 1024-bar loop OK");
}

static void test_binary(void) {
    Machine m={0};
    machine_init(&m);
    press(L);
    assert(m.notice==NO_CLIP);
    press(C);
    press(Y);
    press(SHIFT);
    press(RIGHT);
    press(RIGHT);
    assert(m.field==GATE);
    press(E);
    assert(current(&m)->stored[0].gate==7 && !current(&m)->live.gate);
    press(J);
    press(FLIP);
    press(L);
    assert(m.tracks[0].slot==1 && m.bank[0][1].live.gate==7 && !m.bank[0][1].note[0]);
    press(SHIFT);
    press(L);
    assert(current(&m)->locks==1 && current(&m)->note[0]==1);
    press(BACK);
    assert(!current(&m)->locks && !current(&m)->note[0] && m.notice==UNDONE);
    press(BACK);
    assert(current(&m)->locks && current(&m)->note[0] && m.notice==REDONE);
    press(V);
    press(FLIP);
    assert(m.tracks[0].slot==1 && m.tracks[0].next==0);
    press(BACK);
    assert(m.studio && m.playing);
    press(X);
    step_bar(&m);
    assert(m.tracks[0].slot==0 && m.cursor==1);
    press(SHIFT);
    press(BACK);
    assert(!m.studio && m.playing);
    press(V);
    press(BACK);
    assert(!m.sound_page);
    m.changed=0;
    press(LISTEN);
    int nonzero=0;
    for (int i=0;i<5000;++i) nonzero|=frame(&m)!=0;
    assert(nonzero && !m.playing && !m.audition_note && !frame(&m));
    assert(!m.step && !m.tick && !m.changed && !current(&m)->note[1]);

    m=(Machine){0};
    machine_init(&m);
    press(C);
    press(SYMBOL);
    press(C);
    press(SHIFT);
    press(X);
    press(UP);
    assert(!m.song.mode && m.tracks[0].slot==1 && m.song.row[0].part[0].sides==2 && m.song.row[0].bars==2);
    assert(!memcmp(&m.bank[0][0],&m.bank[0][1],sizeof(Pattern)));
    press(BACK);
    assert(m.song.mode && !m.song.row[0].part[0].sides && !occupied(&m.bank[0][1]));
    press(BACK);
    assert(!m.song.mode && m.tracks[0].slot==1);
    press(SYMBOL);
    press(SHIFT);
    press(UP);
    assert(m.notice==SIDE_BUSY && m.bits);
    press(L);
    assert(m.song.row[0].part[0].sides==255);
    press(J);
    assert(!m.song.row[0].part[0].sides);
    press(D);
    assert(m.song.row[0].part[0].sides==0xaa);
    press(X);
    press(C);
    assert(m.song.row[0].part[0].sides==0xa8);
    press(FLIP);
    assert(m.song.row[0].part[0].sides==0x57);
    press(FLIP);
    press(SHIFT);
    for (int i=0;i<16;++i) press(R);
    press(C);
    press(X);
    for (int i=0;i<16;++i) press(E);
    press(A);
    press(V);
    m.changed=0;
    Entry first=m.song.row[0];
    for (unsigned bar=0;bar<16;++bar) {
        assert(m.tracks[0].slot==((0xa8u>>(bar%8))&1));
        unsigned next=song_next(&m,0);
        press(FLIP);
        assert(m.tracks[0].reverse_next && song_next(&m,0)==(next^1));
        press(FLIP);
        if (bar==15) press(FLIP);
        step_bar(&m);
    }
    assert(m.tracks[0].slot==3 && !m.tracks[0].reverse_next && song_next(&m,0)==0);
    assert(!m.changed && !memcmp(&first,&m.song.row[0],sizeof first));
    press(FLIP);
    step_bar(&m);
    assert(m.tracks[0].slot==1 && !m.tracks[0].reverse_next);
    step_bar(&m);
    assert(m.tracks[0].slot==0);
    press(V);
    press(RIGHT);
    press(UP);
    press(FLIP);
    press(A);
    assert(!m.tracks[0].reverse_next && song_next(&m,0)==SLOTS);
    step_bar(&m);
    assert(m.song.ended && !m.playing);
    for (unsigned tone=0;tone<TONES;++tone)
        for (unsigned gate=1;gate<=8;++gate) {
            Voice v;
            voice_reset(&v);
            Patch p={tone,2,15,15,gate%8,0,0,0};
            for (unsigned tick=0;tick<600000;tick+=120) {
                int sample=synth(&v,&p,12,tick);
                if (tick>=gate*75000) assert(!sample);
                assert(sample>=-1024 && sample<=1024);
            }
        }
    puts("A/B edits, gate, undo/redo, audition, 8-bit repeat, one-bar override and loop wrap OK");
}

// Eight independent test oscillators at a fixed probe frequency. Compare
// every PCM word with an independently summed and gain-scaled reference.
static void test_mix(unsigned offset) {
    Machine m={0};
    machine_init(&m);
    Voice ref[TRACKS];
    for (unsigned t=0;t<TRACKS;++t) {
        assert(m.track==t);
        press(C);
        if (offset==EXTRA) current(&m)->live.tone=EXTRA+t%4;
        else for (unsigned k=0;k<t+offset;++k) press(A);
        press(SHIFT);
        press(LEFT);
        assert(m.field==LEVEL);
        for (unsigned k=0;k<t;++k) press(E);
        assert(m.tracks[t].level==16-t);
        press(RIGHT);
        press(SHIFT);
        press(NEXT_TRACK);
        voice_reset(&ref[t]);
    }
    assert(!m.track);
    press(V);
    Machine single=m;
    uint32_t buf[128];
    int prev=0;
    unsigned peak=0;
    for (unsigned n=0;n<32;++n) {
        render(&m,buf,128);
        for (unsigned j=0;j<128;j+=2) {
            int sum=0;
            for (unsigned t=0;t<TRACKS;++t) {
                int sample=synth(&ref[t],&m.bank[t][0].live,1,(128*n+j)*120);
                sum+=sample*(16-(int)t)*4;
            }
            int a=((sum<0?-sum:sum)+128)/256;
            if (a>768) a=768+(a-768)/4;
            if (a>1024) a=1024;
            int expected=sum<0?-a:a;
            assert((int16_t)buf[j]==(prev+expected)>>1);
            assert((int16_t)buf[j+1]==expected);
            if ((unsigned)a>peak) peak=a;
            prev=expected;
        }
        for (int i=0;i<128;++i) {
            assert(buf[i]==frame(&single));
            assert((buf[i]&65535)==(buf[i]>>16));
        }
    }
    assert(peak>200 && peak<=1024);
    press(LISTEN);
    assert(m.track==4);
    press(MUTE_TRACK);
    assert(m.muted==16);
    render(&m,buf,128);
    assert(!m.gain[4] && m.gain[3]);
    Voice cut=m.voice[4];
    render(&m,buf,128);
    assert(!memcmp(&cut,&m.voice[4],sizeof cut));
    press(MUTE_TRACK);
    render(&m,buf,128);
    assert(m.gain[4]==48 && memcmp(&cut,&m.voice[4],sizeof cut));
    m.muted=255;
    render(&m,buf,128);
    render(&m,buf,128);
    for (int i=0;i<128;++i) assert(buf[i]==0);

    m.muted=0;
    press(V);
    press(V);
    press(FLIP);
    press(NEXT_TRACK);
    press(RIGHT);
    step_bar(&m);
    for (int i=0;i<TRACKS;++i) assert(m.tracks[i].slot==(i==4 || i==5));
    press(V);
    press(SYMBOL);
    press(C);
    press(R);
    press(LISTEN);
    assert(m.song.row[0].silent==32);
    press(PREV_TRACK);
    press(SHIFT);
    press(D);
    press(SHIFT);
    press(V);
    press(FLIP);
    assert(song_next(&m,4)==0 && song_next(&m,5)==1);
    render(&m,buf,128);
    assert(!m.voice[5].phase && m.voice[0].phase && m.voice[4].phase);
    step_bar(&m);
    assert(m.tracks[4].slot==0 && m.tracks[5].slot==1 && m.song.pass==1);
    step_bar(&m);
    assert(!m.playing && m.song.ended);
    puts("Eight independent voices, PCM sum, cuts, fade, parallel pattern queue and song bits OK");
}

static void test_scenes(void) {
    const uint8_t matrix[3][SCENES]={
        {0x30,0x31,0x32,0x33,0x44,0x46,0x52,0x66},
        {0x61,0x62,0x63,0x34,0x32,0x10,0x42,0x30},
        {0x61,0x62,0x63,0x36,0x35,0x34,0x32,0x31}
    };
    for (int map=0;map<3;++map) {
        int model=map?5:4;
        Machine m={.model=model,.track=6,.column5=map==2};
        machine_init(&m);
        press(V);
        uint64_t key[SCENES];
        for (unsigned i=0;i<SCENES;++i) {
            unsigned rc=matrix[map][i],row=rc>>4;
            uint8_t raw[7]={0};
            assert((rc&15)!=5 || m.column5);
            raw[rc&15]=1u<<(row+(row>=5));
            key[i]=keys(model,raw);
            assert(key[i] && !(key[i]&(key[i]-1)));
            assert(!stage_input(&m,key[i]) && !m.scenes.pending && m.scenes.empty==i+1);
            for (unsigned t=0;t<TRACKS;++t) {
                m.tracks[t].slot=(i+3*t)&7;
                m.tracks[t].next=m.tracks[t].slot^1;
            }
            m.muted=(0x55^i);
            stage_input(&m,1ull<<ENTER);
            assert(m.scenes.armed);
            step_bar(&m); // Store the sound at ENTER even if the bar changes.
            assert(!stage_input(&m,key[i]) && m.scenes.stored==i+1);
            assert(!m.scenes.armed && m.scenes.bank[i].muted==(0x55^i));
            for (unsigned t=0;t<TRACKS;++t) assert(m.scenes.bank[i].slot[t]==((i+3*t)&7));
        }
        assert(m.scenes.used==255 && m.track==6 && m.changed);
        stage_input(&m,1ull<<ENTER);
        stage_input(&m,1ull<<ENTER);
        assert(!m.scenes.armed);
        stage_input(&m,key[3]);
        stage_input(&m,key[3]);
        assert(!m.scenes.pending);
        stage_input(&m,key[1]);
        stage_input(&m,1ull<<A);
        assert(!m.scenes.pending);
        for (unsigned i=0;i<SCENES;++i) {
            Track before[TRACKS];
            memcpy(before,m.tracks,sizeof before);
            unsigned mute=m.muted;
            stage_input(&m,key[i^1]);
            stage_input(&m,key[i]);
            assert(m.scenes.pending==i+1);
            assert(!memcmp(before,m.tracks,sizeof before) && m.muted==mute);
            step_bar(&m);
            assert(!m.scenes.pending && m.muted==(0x55^i));
            step_bar(&m);
            for (unsigned t=0;t<TRACKS;++t)
                assert(m.tracks[t].slot==((i+3*t)&7) && m.tracks[t].next==m.tracks[t].slot);
        }
        stage_input(&m,key[2]);
        press(V);
        assert(!m.scenes.pending && !m.scenes.armed);
        press(UP);
        assert(m.notice==COPY_FULL); // Scene references protect even silent slots.
        press(SYMBOL);
        press(C);
        press(C);
        m.song.row[0].silent=1;
        m.song.row[1].silent=255;
        m.song.loop=1;
        press(V);
        m.muted=2;
        Song original=m.song;
        stage_input(&m,1ull<<ENTER);
        stage_input(&m,key[7]);
        assert(m.scenes.bank[7].muted==3);
        stage_input(&m,key[1]);
        for (int t=0;t<TRACKS;++t) assert(song_next(&m,t)==m.scenes.bank[1].slot[t]);
        step_bar(&m);
        assert(m.song.pos==1 && !row_cuts(&m) && m.muted==0x54);
        stage_input(&m,key[2]); // Chain across the loop.
        step_bar(&m);
        assert(m.song.pos==0 && m.muted==0x57 && !row_cuts(&m));
        step_bar(&m);
        assert(m.song.pos==1 && row_cuts(&m)==255 && m.muted==2);
        assert(!memcmp(m.song.row,original.row,sizeof original.row));
        stage_input(&m,key[2]);
        press(A); // Disarming loop invalidates the next bar.
        assert(!m.scenes.pending);
        stage_input(&m,key[2]);
        assert(!m.scenes.pending);
        press(A);
        stage_input(&m,key[2]);
        step_bar(&m);
        press(V);
        assert(!m.scenes.current && m.muted==2 && !m.playing);
    }
    puts("SH4/5: 8 scenes, capture, replace, cancel, slot protection, silent rows, chain, loop, stop OK");
}

static void test_stage(void) {
    static const uint8_t cells[3][16]={
        {0x10,0x11,0x12,0x41,0x13,0x14,0x16,0x26,0x20,0x21,0x22,0x42,0x23,0x24,0x34,0x36},
        {0x51,0x52,0x53,0x16,0x14,0x13,0x12,0x11,0x54,0x26,0x24,0x23,0x22,0x21,0x20,0x31},
        {0x51,0x52,0x53,0x16,0x15,0x14,0x13,0x12,0x54,0x55,0x26,0x25,0x24,0x23,0x22,0x21}
    };
    for (unsigned map=0;map<3;map++) {
        unsigned model=map?5:4;
        Machine m={.track=3,.model=model,.column5=map==2};
        machine_init(&m);
        uint64_t code[16];
        assert(!strcmp(pad_labels(&m,0),model==4?"QWERTYIP":m.column5?"QWERTYUI":"QWERYUIO"));
        assert(!strcmp(pad_labels(&m,1),model==4?"ASDFGHJL":m.column5?"ASDFGHJK":"ADGHJKL-"));
        press(V);
        Machine initial=m;
        for (unsigned i=0;i<16;++i) {
            unsigned rc=cells[map][i],row=rc>>4;
            uint8_t raw[7]={0};
            assert(map==2 || (rc&15)!=5);
            raw[rc&15]=1u<<(row+(row>=5));
            code[i]=keys(model,raw);
            assert(code[i] && !(code[i]&(code[i]-1)));
            assert(!stage_input(&m,code[i]));
            if (i<8) assert(m.muted==1u<<i);
            else assert(m.tracks[i-8].next==1 && !m.tracks[i-8].slot);
            assert(!stage_input(&m,code[i]));
            assert(!memcmp(&m,&initial,sizeof m));
        }
        // Use the same physical pads with BS in the editor. No key leaks
        // into the headphone, muting or scene controls on either board.
        Machine live=m;
        press(V);
        press(C);
        press(Y);
        for (unsigned i=0;i<TONES;++i) {
            assert(!stage_input(&m,1ull<<ERASE) && m.tone_pick==1);
            assert(!stage_input(&m,code[i]) && !m.tone_pick);
            assert(patch_at(current(&m),0)->tone==i);
            assert(current(&m)->live.tone==RASP && current(&m)->locks==1);
            assert(!m.muted && !m.scenes.pending);
        }
        press(BACK);
        assert(patch_at(current(&m),0)->tone==PLUK);
        press(BACK);
        assert(patch_at(current(&m),0)->tone==ZAP);
        assert(!stage_input(&m,1ull<<ERASE) && m.tone_pick);
        assert(!stage_input(&m,1ull<<SHIFT) && m.tone_pick==2);
        for (unsigned i=0;i<PCM_COUNT;++i) {
            assert(!stage_input(&m,code[i]) && m.notice==NO_SAMPLE && m.tone_pick==2);
            pcm_length[i]=128;
            assert(!stage_input(&m,code[i]) && !m.tone_pick);
            Patch p=*patch_at(current(&m),0);
            assert(p.tone==TONES+i && p.octave==1 && !p.drive && !p.crush);
            assert(!stage_input(&m,1ull<<ERASE) && m.tone_pick==2);
            pcm_length[i]=0;
        }
        assert(!stage_input(&m,code[DEEP%16]) && !m.tone_pick);
        Patch deep=*patch_at(current(&m),0);
        assert(deep.tone==DEEP && deep.octave==1);
        assert(!stage_input(&m,1ull<<ERASE) && m.tone_pick==2);
        assert(!stage_input(&m,code[GRIT%16]) && !m.tone_pick);
        assert(patch_at(current(&m),0)->tone==GRIT && !m.muted);
        assert(!stage_input(&m,1ull<<ERASE) && m.tone_pick==2);
        assert(!stage_input(&m,1ull<<BACK) && !m.tone_pick);
        m=live;
        for (unsigned song=0;song<2;++song) {
            m.song.mode=song;
            m.scenes.pending=3;
            assert(!stage_input(&m,1ull<<LISTEN) && m.fx_page);
            assert(stage_input(&m,1ull<<LEFT)==1u<<Q);
            assert(stage_input(&m,1ull<<(m.column5?SPACE5:V))==1u<<V);
            for (unsigned i=0;i<8;++i) {
                assert(!stage_input(&m,code[i]) && m.muted==1u<<i);
                assert(!stage_input(&m,code[i]) && !m.muted);
                assert(!stage_input(&m,code[i+8]) && m.fx.enabled==1u<<i);
                assert(m.track==i && !m.tracks[i].next);
                assert(!stage_input(&m,1ull<<NEXT_TRACK) && m.fx.send[i]==5);
                assert(!stage_input(&m,code[i+8]) && !m.fx.enabled);
                assert(!stage_input(&m,code[i+8]) && m.fx.send[i]==5);
                assert(!stage_input(&m,1ull<<(m.column5?L:SHIFT)) && !m.fx.enabled);
                assert(!stage_input(&m,1ull<<PREV_TRACK) && m.fx.send[i]==4);
            }
            unsigned inc[]={X,m.column5?V:model==4?B_OR_M:N,m.column5?N:model==4?FLIP:P,m.column5?FLIP:ERASE};
            unsigned dec[]={Z,C,m.column5?KEY_B:model==4?N:B_OR_M,m.column5?B_OR_M:SPACE_OR_DOWN};
            for (int j=0;j<12;++j) for (int k=0;k<4;++k)
                assert(!stage_input(&m,1ull<<inc[k]));
            assert(m.fx.steps==4 && m.fx.feedback==7 && m.fx.drive==8 && m.fx.comp==8);
            for (int j=0;j<12;++j) for (int k=0;k<4;++k)
                assert(!stage_input(&m,1ull<<dec[k]));
            assert(m.fx.steps==1 && !m.fx.feedback && !m.fx.drive && !m.fx.comp);
            assert(!stage_input(&m,1ull<<ENTER) && m.fx.bypass && !m.scenes.armed);
            assert(!stage_input(&m,1ull<<BACK) && !m.fx_page && m.scenes.pending==3);
            m=live;
        }
        assert(!stage_input(&m,code[0]|code[15]));
        assert(m.muted==1 && m.tracks[7].next==1);
        assert(!stage_input(&m,code[0]|code[9]));
        step_bar(&m);
        for (int i=0;i<8;++i) assert(m.tracks[i].slot==(i==1 || i==7));
        assert(m.track==3 && !m.muted && !m.changed && !m.history);
        assert(stage_input(&m,1u<<LEFT)==1u<<Q && stage_input(&m,1u<<RIGHT)==1u<<W);
        assert(!stage_input(&m,1ull<<TEMPO_INC) && !stage_input(&m,1ull<<TEMPO_DEC));
        press(BACK);
        assert(stage_input(&m,1u<<Q)==1u<<Q && stage_input(&m,1u<<A)==1u<<A);
        press(V);
        assert(stage_input(&m,1u<<P)==1u<<P);
        press(SYMBOL);
        press(C);
        press(R);
        press(R);
        press(V);
        Song before=m.song;
        for (int i=0;i<8;++i) {
            assert(!stage_input(&m,code[i+8]));
            assert(song_next(&m,i)==(side_at(&before.row[0],i,1)^1u));
        }
        assert(!memcmp(&before,&m.song,sizeof before));
        step_bar(&m);
        for (int i=0;i<8;++i) {
            assert(!m.tracks[i].reverse_next);
            assert(m.tracks[i].slot==(side_at(&before.row[0],i,1)^1u));
        }
        m.song.row[0].silent=1;
        assert(!stage_input(&m,code[8]) && !m.tracks[0].reverse_next);
        step_bar(&m);
        assert(!stage_input(&m,code[10]) && !m.tracks[2].reverse_next);
        press(A);
        assert(!stage_input(&m,code[10]) && m.tracks[2].reverse_next);
        assert(!stage_input(&m,code[10]) && !m.tracks[2].reverse_next);
    }
    puts("SH4 and SH5 live pads: all physical edges, repeat, pair, studio, SONG, OFF and loop OK");
}

static void test_pcm(void) {
    Machine m={0};
    machine_init(&m);
    Voice v;
    voice_reset(&v);
    Patch p={TONES,0,0,0,0,0,0,0};
    assert(!synth(&v,&p,1,0));
    pcm_length[0]=PCM_POINTS;
    // Signed data probes, including interpolation across full scale.
    pcm_data[0][0]=-32768;
    pcm_data[0][1]=32767;
    assert(synth(&v,&p,1,0)==-1024);
    assert(synth(&v,&p,1,240)==-1);
    assert(synth(&v,&p,1,480)==1023);
    p.octave=1;
    for (unsigned i=0;i<PCM_POINTS;++i) pcm_data[0][i]=(int16_t)(i+8192);
    voice_reset(&v);
    for (unsigned i=0;i<PCM_POINTS;++i) {
        int sample=synth(&v,&p,1,i*240);
        if (i<PCM_POINTS-32) assert(sample==pcm_data[0][i]>>5);
        assert(sample>=-1024 && sample<=1024);
    }
    assert(!synth(&v,&p,1,PCM_POINTS*240));
    current(&m)->live=p;
    press(C);
    press(V);
    Machine single=m;
    uint32_t buf[128];
    for (int k=0;k<64;++k) {
        render(&m,buf,128);
        for (int i=0;i<128;++i) assert(buf[i]==frame(&single));
    }
    assert(m.step==1 && m.voice[0].pos==4096u*65536 && buf[127]);
    current(&m)->note[2]=1;
    while (m.step==1) frame(&m);
    assert(!m.voice[0].pos);
    frame(&m);
    assert(m.voice[0].pos==65536);
    current(&m)->live.gate=1;
    while (m.step==2) frame(&m);
    assert(!frame(&m) && !m.voice[0].tail_note);
    press(V);
    current(&m)->live=p;
    press(LISTEN);
    for (unsigned i=0;i<PCM_POINTS*2;++i) frame(&m);
    assert(!m.audition_note && !frame(&m));
    pcm_length[0]=0;
    puts("PCM interpolation, bounds, rest tails, retrigger, gate and full audition OK");
}

// Check the sample bus using isolated digital probes, never a song fixture.
static void test_fx(void) {
    Machine m={0};
    machine_init(&m);
    pcm_length[0]=PCM_POINTS;
    memset(pcm_data[0],0,sizeof pcm_data[0]);
    pcm_data[0][0]=16384;
    current(&m)->note[0]=1;
    current(&m)->live=(Patch){TONES,1,0,0,0,0,0,0};
    m.fx.enabled=1;
    m.fx.send[0]=8;
    uint32_t buf[128];
    // Verify the delay clock at every supported tempo and delay time.
    for (unsigned tempo=50;tempo<=200;tempo+=5) {
        m.bpm=tempo;
        for (unsigned time=1;time<=4;++time) {
            m.fx.steps=time;
            press(V);
            unsigned d=(330750*time+tempo/2)/tempo;
            render(&m,buf,128);
            assert(m.bus.distance==d && (int16_t)buf[1]==128);
            m.muted=1;
            for (unsigned n=128;n<2*d;) {
                unsigned count=2*d-n>128?128:2*d-n;
                render(&m,buf,count);
                for (unsigned i=0;i<count;++i) assert(!buf[i]);
                n+=count;
            }
            assert((int16_t)frame(&m)==64 && (int16_t)frame(&m)==128);
            assert(m.bus.left && m.delay[d]==64);
            m.fx_page=1;
            press(V);
            assert(!m.bus.left && !m.bus.valid && !m.fx_page && !frame(&m));
            m.muted=0;
        }
    }
    m.bpm=120;
    m.tracks[0].level=8;
    m.fx.send[0]=4;
    press(V);
    render(&m,buf,128);
    assert((int16_t)buf[1]==64 && m.delay[0]==32);
    m.fx.steps=1;
    render(&m,buf,64);
    assert(m.bus.old==11025 && m.bus.distance==2756 && m.bus.fade==96);
    m.fx.bypass=1;
    render(&m,buf,128);
    assert(!m.bus.left && !m.bus.valid && !m.bus.mix);
    m.fx.bypass=0;
    render(&m,buf,128);
    assert(!m.bus.left && m.bus.mix==64);
    press(V);

    // A steady input makes the gain computer, release and clipping observable.
    for (unsigned i=0;i<PCM_POINTS;++i) pcm_data[0][i]=24576;
    m.fx.enabled=0;
    m.tracks[0].level=16;
    m.fx.drive=8;
    press(V);
    render(&m,buf,128);
    assert((int16_t)buf[1]==192); // The direct onset arrives before the body branch.
    m.fx.comp=8;
    for (int i=0;i<12;++i) render(&m,buf,128);
    assert(m.bus.reduction>96 && (int16_t)buf[127]<128);
    m.fx.bypass=1;
    render(&m,buf,128);
    assert((int16_t)buf[127]==192 && !m.bus.reduction);
    m.fx.bypass=0;
    for (int i=0;i<12;++i) render(&m,buf,128);
    m.muted=1;
    for (int i=0;i<120;++i) render(&m,buf,128);
    assert(!m.bus.reduction && !buf[127]);
    press(V);
    m.muted=0;
    m.fx.enabled=255;
    m.fx.feedback=7;
    for (unsigned t=0;t<TRACKS;++t) {
        m.bank[t][0]=m.bank[0][0];
        m.fx.send[t]=8;
    }
    press(V);
    Machine ref=m;
    for (unsigned i=0;i<640;++i) {
        if (i==100) m.bpm=ref.bpm=200;
        if (i==250) m.fx.steps=ref.fx.steps=4;
        if (i==300) m.fx.enabled=ref.fx.enabled=0;
        render(&m,buf,128);
        for (unsigned j=0;j<128;++j) {
            int sample=(int16_t)buf[j];
            assert(sample>=-1024 && sample<=1024 && buf[j]==frame(&ref));
        }
    }
    assert(m.bus.write==(640*64)%DELAY_SIZE);
    for (unsigned j=0;j<DELAY_SIZE;++j)
        assert(m.delay[j]>=-16384 && m.delay[j]<=16384);
    pcm_length[0]=0;
    puts("FX: 124 tap timings, mute tails, feedback, faders, drive, compressor, bypass and ring wrap OK");
}

static void test_motion_editor(void) {
    for (unsigned model=4;model<=5;++model) {
        Machine m={.model=model};
        machine_init(&m);
        Pattern *p=current(&m);
        Motion *a=&p->motion;
        stage_input(&m,1ull<<SPACE_OR_DOWN);
        stage_input(&m,1u<<A);
        assert(m.motion_tab==MOTION_MOD && !m.lane);
        stage_input(&m,1u<<G);
        assert(a->filter==1 && mod_value(a,CUTOFF,0)==72);
        stage_input(&m,1u<<Z);
        stage_input(&m,1u<<H);
        stage_input(&m,1u<<UP);
        assert(a->mod[0][8]==82);
        stage_input(&m,1u<<RIGHT);
        stage_input(&m,1u<<C);
        assert(a->mod[1][15]==33);
        stage_input(&m,1u<<I);
        for (unsigned j=0;j<16;++j) assert(a->mod[1][j]==33);
        stage_input(&m,1u<<ENTER);
        assert(!a->mod[1][8] && a->mod[1][15]==33);
        stage_input(&m,1u<<RIGHT);
        stage_input(&m,1u<<C);
        assert(a->mod[2][15]==65);
        for (unsigned i=FILTER;i<=HEAT;++i) {
            stage_input(&m,1u<<RIGHT);
            stage_input(&m,1u<<H);
        }
        assert(a->filter==3 && a->wave==3 && a->rate==6 && a->heat==8);
        stage_input(&m,1u<<A);
        assert(m.motion_tab==MOTION_GROOVE && m.lane==NUDGE);
        stage_input(&m,1u<<G);
        stage_input(&m,1u<<L);
        assert(nudge(a->time[15])==-4 && step_link(a,15)==SLIDE);
        stage_input(&m,1u<<J);
        assert(step_link(a,15)==TIE);
        stage_input(&m,1u<<ENTER);
        assert(step_link(a,15)==SLIDE && nudge(a->time[15])==-4);
        stage_input(&m,1u<<SHIFT);
        stage_input(&m,1u<<C);
        stage_input(&m,1u<<RIGHT);
        stage_input(&m,1u<<C);
        assert(a->swing==8 && a->glide==3 && offset_at(a,15)==4);
        stage_input(&m,1u<<A);
        stage_input(&m,1u<<BACK);
        assert(m.motion_tab==MOTION_TRIG);
        edit(&m,1u<<J);
        edit(&m,1u<<X);
        edit(&m,1u<<L);
        assert(!a->time[0] && a->mod[2][0]==65);
        edit(&m,1u<<X);
        edit(&m,1u<<L);
        assert(a->time[1]==a->time[15] && a->mod[0][1]==a->mod[0][15]);
        edit(&m,1u<<UP);
        assert(!memcmp(a,&current(&m)->motion,sizeof *a));
    }
    puts("MOD/GROOVE editor, ramp, defaults, links, undo, step and pattern copy OK");
}

static void test_groove(void) {
    // Eight independently shifted streams against the unshifted transport.
    for (unsigned bpm=50;bpm<=200;bpm+=5) {
        Machine m={.ports=MIDI_TX};
        machine_init(&m);
        m.bpm=bpm;
        m.routing.clock=1;
        m.song=(Song){.mode=1,.length=1,.row={{.bars=1}}};
        unsigned next[TRACKS]={0},offs[TRACKS]={0},clocks=0,elapsed=0;
        for (unsigned t=0;t<TRACKS;++t) {
            Pattern *p=&m.bank[t][0];
            m.routing.route[t]=LAYER;
            p->motion.swing=t==7?16:t;
            for (unsigned j=0;j<16;++j) {
                p->motion.time[j]=!j?t:(j&1)?12:20;
                p->note[j]=1;
            }
        }
        edit(&m,1u<<V);
        while (m.playing) {
            render(&m,0,1);
            while (m.tx.count) {
                unsigned msg=pop(&m),t=(msg>>8)&15;
                if ((msg&15)==9) {
                    unsigned i=next[t]++;
                    assert(i<16 && offs[t]==i);
                    int shift=!i?(int)t:(i&1)?12+(t==7?16:(int)t):-12;
                    unsigned at=i*STEP_TICKS+shift*MICRO;
                    assert(elapsed==(at+bpm-1)/bpm);
                } else if ((msg&15)==8) ++offs[t];
                else if (msg==0xf80f) {
                    assert(elapsed==(clocks*110250+bpm-1)/bpm);
                    ++clocks;
                } else assert(msg==0xfa0f || msg==0xfc0f);
            }
            ++elapsed;
        }
        for (unsigned t=0;t<TRACKS;++t) assert(next[t]==16 && offs[t]==16);
        assert(clocks==96 && elapsed==(16*STEP_TICKS+bpm-1)/bpm);
    }
    puts("Groove: 31 tempos, 8 shifted lanes, 128 strikes and releases, 96 stable clocks OK");
}

static void test_links(void) {
    Machine m={.ports=MIDI_TX};
    machine_init(&m);
    m.routing.route[0]=LAYER;
    Pattern *p=current(&m);
    p->live=(Patch){SUB,1,3,0,1,0,0,0};
    p->note[0]=1;
    p->note[2]=12;
    p->motion.lane[0][0]=40;
    p->motion.time[1]=TIE<<5;
    p->motion.time[2]=SLIDE<<5;
    p->motion.time[3]=TIE<<5;
    p->motion.glide=3;
    edit(&m,1u<<V);
    unsigned attack=0;
    for (unsigned i=0;i<5513;++i) if (i>5000) attack|=frame(&m); else frame(&m);
    assert(attack && m.step==1 && m.head[0].link==TIE);
    assert((pop(&m)&15)==9 && !m.tx.count && m.voice[0].phase);
    unsigned start=m.voice[0].pitch;
    frame(&m);
    assert(m.gain[0]==20);
    while (m.step==1) frame(&m);
    assert(m.voice[0].glide && m.voice[0].pitch==start && !m.tx.count);
    uint32_t buf[128];
    render(&m,buf,128);
    unsigned middle=m.voice[0].pitch;
    assert(middle>start && middle<48100060 && (pop(&m)&15)==8 && (pop(&m)&15)==9);
    while (m.step==2) frame(&m);
    assert(!m.voice[0].glide && m.voice[0].pitch==48100060 && m.voice[0].phase);
    render(&m,buf,128);
    assert(!m.tx.count);
    while (m.step==3) frame(&m);
    assert((pop(&m)&15)==8 && !m.tx.count && !m.voice[0].phase);
    edit(&m,1u<<V);
    // A tied PCM advances through a rest. Slide changes speed, not position.
    pcm_length[0]=PCM_POINTS;
    p->live=(Patch){TONES,1,0,0,1,0,0,0};
    edit(&m,1u<<V);
    while (m.step==0) frame(&m);
    unsigned pos=m.voice[0].pos;
    assert(pos>2700u*65536);
    while (m.step==1) frame(&m);
    assert(m.voice[0].pos>pos && m.voice[0].glide);
    render(&m,buf,128);
    assert(m.voice[0].pitch>65536 && m.voice[0].pos>pos);
    pcm_length[0]=0;
    puts("Tie/slide: short gates, phase continuity, intermediate and final pitch, PCM and MIDI OK");
}

static void test_modulation(void) {
    unsigned signature[12]={0};
    for (unsigned k=0;k<12;++k) {
        Machine m={0};
        machine_init(&m);
        Pattern *p=current(&m);
        p->note[0]=1;
        p->motion=(Motion){.filter=1+k/4,.wave=k%4,.rate=6,.heat=15};
        p->motion.mod[1][0]=p->motion.mod[2][0]=128;
        edit(&m,1u<<V);
        for (unsigned i=0;i<5000;++i) {
            int sample=(int16_t)frame(&m);
            signature[k]=signature[k]*33+(unsigned)sample;
            assert(sample>=-256 && sample<=256);
            assert(m.voice[0].lp>=-4096 && m.voice[0].lp<=4096);
            assert(m.voice[0].bp>=-4096 && m.voice[0].bp<=4096);
        }
        assert(signature[k]);
        for (unsigned j=0;j<k;++j) assert(signature[k]!=signature[j]);
    }
    Machine m={0};
    machine_init(&m);
    m.bpm=185;
    m.fx=(Effects){2,7,5,4,0,255,{8,8,8,8,8,8,8,8}};
    for (unsigned t=0;t<TRACKS;++t) {
        Pattern *p=&m.bank[t][0];
        p->live=(Patch){2*t,1,15,3,0,0,0,0};
        p->motion=(Motion){.filter=1+t%3,.wave=t%4,.rate=t%7,.heat=15,.swing=16,.glide=7};
        for (unsigned j=0;j<16;++j) {
            p->note[j]=1+(j%12);
            p->motion.time[j]=j?((j%3)<<5)|((j&1)?12:20):t;
            p->motion.mod[0][j]=8*j+8;
            p->motion.mod[1][j]=128;
            p->motion.mod[2][j]=120;
        }
    }
    edit(&m,1u<<V);
    Machine one=m;
    uint32_t b[128];
    for (int i=0;i<520;++i) {
        render(&m,b,128);
        for (int j=0;j<128;++j) {
            int sample=(int16_t)b[j];
            assert(sample>=-1024 && sample<=1024 && b[j]==frame(&one));
        }
    }
    puts("MOD: 12 filter/LFO combinations, max feedback, 8 voices with swing, links and FX, block equivalence OK");
}

static void test_browser(void) {
    Machine m={.model=5,.column5=1};
    machine_init(&m);
    Pattern *p=current(&m);
    p->note[0]=4;
    p->locks=1;
    p->stored[0]=p->live;
    m.ports=MIDI_TX;
    m.routing.route[0]=EXTERNAL;
    Pattern original=*p;
    // The Ichiran origin key now goes to LIVE/FX. The tone picker is the
    // VOICE family's front door: Eiwa opens VOICE, Eiwa again the picker.
    assert(!panel_key(&m,1ull<<LIST_KEY,0) && m.fx_page);
    m.fx_page=0;
    assert(!panel_key(&m,1ull<<EIWA,0) && m.sound_page && !m.tone_pick);
    assert(!panel_key(&m,1ull<<EIWA,0) && m.tone_pick==1 && m.tone_choice==RASP);
    assert(!stage_input(&m,1ull<<RIGHT) && m.tone_choice==KICK);
    assert(!stage_input(&m,1ull<<UP) && m.tone_choice==ZAP);
    assert(!stage_input(&m,1ull<<SPACE_OR_DOWN) && m.tone_choice==KICK);
    unsigned preview=stage_input(&m,panel_key(&m,1ull<<SYMBOL,0));
    assert(preview==1u<<LISTEN);
    edit(&m,preview);
    assert(m.audition_note==4 && m.audition.tone==KICK && !m.tx.preview);
    uint32_t out[128],any=0;
    render(&m,out,128);
    for (unsigned i=0;i<128;i++) any|=out[i];
    assert(any && !memcmp(&original,p,sizeof original) && !m.changed);
    assert(!stage_input(&m,1ull<<BACK) && !m.tone_pick && !m.changed);
    assert(!stage_input(&m,1ull<<ERASE));
    assert(!stage_input(&m,1ull<<SHIFT) && m.tone_choice==TONES);
    assert(!stage_input(&m,1ull<<RIGHT) && m.tone_choice==TONES+4);
    assert(!stage_input(&m,1ull<<SYMBOL) && m.notice==NO_SAMPLE);
    assert(!stage_input(&m,1ull<<ENTER) && m.tone_pick==2 && !m.changed);
    assert(!stage_input(&m,1ull<<SHIFT) && m.tone_choice==RASP);
    assert(!stage_input(&m,1ull<<RIGHT));
    assert(!stage_input(&m,1ull<<ENTER) && !m.tone_pick);
    assert(p->stored[0].tone==KICK && p->live.tone==RASP && m.changed);
    puts("Tone cursor, local audition, cancel, empty PCM and locked commit OK");
}

static void workshop(void) {
    Machine m={.model=5,.column5=1};
    machine_init(&m);
    assert(header_out_hit(760,32)==TAP_OUT);
    assert(!header_out_hit(699,32) && !header_out_hit(760,62));
    m.home=4; // OUTPUT in the fixed 10-item menu
    assert(panel_key(&m,1ull<<ENTER,1)==1ull<<P);
    edit(&m,1u<<V);
    assert(!panel_key(&m,1ull<<L,1) && m.studio==PREP);
    assert(!stage_touch(&m,60,160,1));
    assert(stage_touch(&m,480,160,1));
    assert(m.bank[0][1].note[0] && !m.bank[0][0].note[0]);
    assert(!panel_key(&m,1ull<<FLIP,1) && !m.studio && m.tracks[0].next==1);
    assert(!panel_key(&m,1ull<<L,1) && m.notice==WAIT_BAR);
    step_bar(&m);
    assert(m.tracks[0].slot==1 && m.notice!=WAIT_BAR);
    edit(&m,1u<<V);
    pcm_length[0]=4;
    for(int i=0;i<4;i++) pcm_data[0][i]=100*i;
    source_init();
    sample_open(&m,0);
    sample_key(&m,1ull<<R,1);
    sample_key(&m,1ull<<SYMBOL,0);
    assert(pcm_length[0]==4 && pcm_data[0][0]==300);
    sample_key(&m,1ull<<BACK,1);
    assert(!m.sampler.open && pcm_data[0][0]==0);
    sample_open(&m,0);
    sample_key(&m,1ull<<P,1);
    assert(m.sampler.message==CUT_RECORD);
    m.sampler.message=CUT_IDLE;
    sample_key(&m,1ull<<SHIFT,1);
    assert(sample_touch(&m,27,124,1) && sample_touch(&m,825,315,0));
    assert(sample_point(&m.sampler.draft,0)==15 && !sample_point(&m.sampler.draft,31));
    sample_key(&m,1ull<<Z,1);
    sample_key(&m,1ull<<ENTER,1);
    assert(!m.sampler.open && pcm_length[0]==PCM_POINTS && sample_point(&m.cuts[0],31)==15);
    factory_kit();
    source_init();
    puts("PREP, cue, speaker choice, sampler cancel, direct record and draw OK");
}

static void test_voice(void) {
    Machine m={0};
    machine_init(&m);
    unsigned bpm=m.bpm;
    edit(&m,1<<SHIFT);
    assert(m.sound_page);
    // G/H are the coarse keys on VOICE: +-4, clamped at the range ends,
    // and the tempo must not move while the sound page is open.
    m.field=DRIVE;
    assert(current(&m)->live.drive==6);
    edit(&m,1<<H);
    assert(current(&m)->live.drive==10);
    edit(&m,1<<H);
    edit(&m,1<<H);
    assert(current(&m)->live.drive==15);
    edit(&m,1<<G);
    assert(current(&m)->live.drive==11);
    m.field=GATE;
    edit(&m,1<<G);
    assert(current(&m)->live.gate==4);
    edit(&m,1<<H);
    assert(!current(&m)->live.gate);
    m.field=OCTAVE;
    edit(&m,1<<H);
    assert(current(&m)->live.octave==2);
    m.field=MODEL;
    edit(&m,1<<H);
    assert(current(&m)->live.tone==SUB);
    edit(&m,1<<G);
    assert(current(&m)->live.tone==RASP);
    m.field=LEVEL;
    edit(&m,1<<H);
    assert(m.tracks[0].level==16);
    edit(&m,1<<G);
    assert(m.tracks[0].level==12);
    // A coarse step from the middle lands on the end, not past it.
    m.tracks[0].level=14;
    edit(&m,1<<H);
    assert(m.tracks[0].level==16);
    // GATE clamps onto its floor of 1 unit instead of refusing the step.
    m.field=GATE;
    current(&m)->live.gate=2;
    edit(&m,1<<G);
    assert(current(&m)->live.gate==1);
    edit(&m,1<<G);
    assert(current(&m)->live.gate==1);
    assert(m.bpm==bpm);
    // CUT / RES edit the pattern filter in place, MOTION / MOD semantics:
    // unset inherits the default, the first touch enables the filter (LP),
    // and G/H move by 8 as on the MOD page.
    m.field=VCUT;
    assert(!current(&m)->motion.filter);
    assert(mod_value(&current(&m)->motion,0,0)==80);
    edit(&m,1<<R);
    assert(mod_value(&current(&m)->motion,0,0)==81);
    assert(current(&m)->motion.filter==1);
    edit(&m,1<<H);
    assert(mod_value(&current(&m)->motion,0,0)==89);
    edit(&m,1<<G);
    assert(mod_value(&current(&m)->motion,0,0)==81);
    m.field=VRES;
    edit(&m,1<<R);
    assert(mod_value(&current(&m)->motion,1,0)==33);
    // I on a filter field fills every step with the current step's stored
    // byte (MOTION semantics), and does not cycle the octave.
    m.field=VCUT;
    unsigned octave=current(&m)->live.octave;
    edit(&m,1<<I);
    for (unsigned i=0;i<16;++i) assert(mod_value(&current(&m)->motion,0,i)==81);
    assert(current(&m)->live.octave==octave);
    // DECAY / COLOR are plain patch fields: E/R step, G/H coarse, clamped.
    m.field=VDECAY;
    edit(&m,1<<R); assert(current(&m)->live.decay==1);
    edit(&m,1<<H); assert(current(&m)->live.decay==5);
    edit(&m,1<<H); edit(&m,1<<H); edit(&m,1<<H);
    assert(current(&m)->live.decay==15);
    edit(&m,1<<G); assert(current(&m)->live.decay==11);
    m.field=VCOLOR;
    edit(&m,1<<H); assert(current(&m)->live.color==4);
    edit(&m,1<<G); assert(current(&m)->live.color==0);
    // TYPE edits the pattern filter in place (L2): R steps, G/H clamp.
    m.field=VTYPE;
    assert(current(&m)->motion.filter==1); // LP from the CUT edit above
    edit(&m,1<<R); assert(current(&m)->motion.filter==2);
    edit(&m,1<<H); assert(current(&m)->motion.filter==3);
    edit(&m,1<<G); assert(current(&m)->motion.filter==0);
    edit(&m,1<<R); assert(current(&m)->motion.filter==1);
    // Leaving VOICE for MOTION lands on the MOD (filter) tab.
    assert(!stage_input(&m,1ull<<SPACE_OR_DOWN));
    assert(m.motion_page && m.motion_tab==MOTION_MOD && !m.sound_page);
    puts("VOICE: G/H coarse +-4 clamped, tempo held, SPACE opens MOD OK");
}

static void test_sample_sources(void) {
    Machine m={.model=5,.column5=1};
    machine_init(&m);
    pcm_length[0]=4;
    for (unsigned i=0;i<4;++i) pcm_data[0][i]=100*i;
    source_init();
    sample_open(&m,0);
    m.sampler.take=1;
    take_pcm[1]=923;
    sample_key(&m,1ull<<ENTER,1);
    assert(mic_slots==1 && (m.cuts[0].flags&MIC_CUT) && pcm_data[0][1]==923);
    assert(source_pcm[0][1]==100 && source_length[0]==4);
    sample_open(&m,0);
    assert(sample_touch(&m,SAMPLE_SRC_X+5,SAMPLE_REC_Y+5,1) && !m.sampler.draft.flags);
    sample_key(&m,1ull<<SYMBOL,0);
    assert(pcm_length[0]==4 && pcm_data[0][1]==100);
    sample_key(&m,1ull<<BACK,1);
    assert(pcm_length[0]==PCM_POINTS && pcm_data[0][1]==923);
    sample_open(&m,0);
    sample_key(&m,1ull<<I,1);
    sample_key(&m,1ull<<ENTER,1);
    assert(!(m.cuts[0].flags&MIC_CUT) && pcm_data[0][1]==100 && mic_pcm[0][1]==923);
    factory_kit();
    source_init();
    puts("SAMPLE: KIT and MIC keep separate originals, audition cancels and source changes commit OK");
}

static void test_voice_panel(void) {
    Machine m={.model=5,.column5=1,.sound_page=1};
    machine_init(&m);
    unsigned bpm=m.bpm;
    assert(!stage_input(&m,panel_key(&m,1ull<<SPACE_OR_DOWN,0)) && m.field==OCTAVE);
    edit(&m,stage_input(&m,panel_key(&m,1ull<<RIGHT,0)));
    assert(current(&m)->live.octave==1 && m.field==OCTAVE && m.bpm==bpm);
    edit(&m,stage_input(&m,panel_key(&m,1ull<<LEFT,0)));
    assert(!current(&m)->live.octave);
    assert(!stage_input(&m,panel_key(&m,1ull<<UP,0)) && m.field==MODEL);
    assert(!stage_input(&m,panel_key(&m,1ull<<UP,0)) && m.field==LEVEL);

    Pattern *pat=current(&m);
    pat->note[1]=4;
    pat->locks=1u<<1;
    pat->stored[1]=pat->live;
    assert(stage_touch(&m,78,407,1) && m.cursor==1);
    int gate=VOICE_Y+VOICE_DY+23;
    assert(stage_touch(&m,VOICE_X+80,gate,1) && m.field==GATE && pat->stored[1].gate==4);
    assert(stage_touch(&m,VOICE_X+VOICE_COL+50,gate,0));
    assert(!pat->stored[1].gate && !pat->live.gate && !pat->motion.filter);
    assert(stage_touch(&m,VOICE_X+40,gate,0) && pat->stored[1].gate==2);
    assert(!panel_key(&m,(1ull<<SHIFT)|(1ull<<BACK),0) && !pat->stored[1].gate);

    int filter_x=VOICE_X+VOICE_COL+VOICE_SLIDER_X;
    assert(stage_touch(&m,filter_x+100,VOICE_Y+VOICE_DY+23,1) && m.field==VTYPE && pat->motion.filter==2);
    assert(!stage_touch(&m,filter_x+10,VOICE_Y+VOICE_DY+23,0) && pat->motion.filter==2);
    assert(stage_touch(&m,filter_x+VOICE_SLIDER_W,VOICE_Y+2*VOICE_DY+23,1));
    assert(m.field==VCUT && pat->motion.mod[CUTOFF][1]==128);
    assert(!stage_input(&m,1ull<<ERASE) && !pat->motion.mod[CUTOFF][1]);
    assert(stage_touch(&m,VOICE_X+VOICE_W-2,VOICE_PLOT_TOP+12,1) && pat->stored[1].drive==15);
    assert(stage_touch(&m,VOICE_X+VOICE_SIDE+10,99,1) && m.tracks[0].slot==1);
    m.playing=m.studio=1;
    assert(!stage_touch(&m,VOICE_X+10,99,1) && m.tracks[0].slot==1);
    assert(!stage_touch(&m,VOICE_MIC_X+10,444,1) && !m.sampler.open);
    m.playing=m.studio=0;
    current(&m)->live.tone=WTAB;
    current(&m)->live.color=2;
    assert(stage_touch(&m,VOICE_SIDE+VOICE_X+10,VOICE_PLOT_TOP+12,1) && m.wave_page && m.wave_no==2);
    assert(!stage_touch(&m,WAVE_X+6,WAVE_Y,0)); // The opening contact cannot draw.
    m.wave_page=0;
    assert(!stage_input(&m,panel_key(&m,1ull<<P,1)) && m.sampler.open);
    assert(!panel_key(&m,1ull<<P,0) && m.sampler.message==CUT_RECORD);
    assert(!sample_touch(&m,SAMPLE_REC_X+4,SAMPLE_REC_Y+4,1));
    m.sampler.take=1;
    m.sampler.message=CUT_TAKEN;
    assert(sample_touch(&m,SAMPLE_SAVE_X+4,SAMPLE_SAVE_Y,1) && m.sampler.message==CUT_INDEX);
    named_takes[0]=(NamedTake){.name="FIRST",.ready=1};
    named_takes[1]=(NamedTake){.ready=1};
    sample_name_ready(&m.sampler);
    assert(m.sampler.archive==1 && !strcmp(m.sampler.name,"TAKE 02"));
    assert(!panel_key(&m,1ull<<B_OR_M,1) && !panel_key(&m,1ull<<I,1) &&
           !panel_key(&m,1ull<<C,1) && !strcmp(m.sampler.name,"MIC"));
    assert(!panel_key(&m,1ull<<ENTER,1) && m.sampler.message==CUT_CONFIRM);
    assert(!panel_key(&m,1ull<<ENTER,1) && m.sampler.message==CUT_SAVE);
    puts("VOICE: physical axes, locked step, fader capture, undo, TYPE, WAVE and recorder access OK");
}

static void test_voice_crush_cap(void) {
    Machine m={0};
    machine_init(&m);
    edit(&m,1<<SHIFT);
    assert(m.sound_page);
    // EXTRA tones cap CRUSH at 3: coarse steps stop there, never reach 15.
    current(&m)->live.tone=PING;
    current(&m)->live.crush=0;
    m.field=CRUSH;
    for (int i=0;i<4;++i) edit(&m,1<<H);
    assert(current(&m)->live.crush==3);
    // A stale crush above the cap (tone changed after the value was set)
    // is frozen, as before: neither direction moves it.
    current(&m)->live.crush=15;
    edit(&m,1<<G);
    assert(current(&m)->live.crush==15);
    edit(&m,1<<H);
    assert(current(&m)->live.crush==15);
    puts("VOICE: CRUSH per-tone cap and stale-value freeze OK");
}

static void test_voice_studio_live(void) {
    Machine m={0};
    machine_init(&m);
    unsigned bpm=m.bpm;
    m.playing=1;
    m.studio=1;
    m.sound_page=1;
    m.field=DRIVE;
    current(&m)->live.drive=6;
    // In studio the VOICE grammar holds during playback: G/H edit the
    // field and the tempo stays put.
    edit(&m,1<<H);
    assert(current(&m)->live.drive==10 && m.bpm==bpm);
    // Leaving studio, G/H are inert: tempo lives only on the SHIFT macro.
    m.studio=0;
    edit(&m,1<<H);
    assert(m.bpm==bpm && current(&m)->live.drive==10);
    m.model=5; m.column5=1;
    assert(!panel_key(&m,(1ull<<SHIFT)|(1ull<<H),0) && m.bpm==bpm+5);
    assert(!panel_key(&m,(1ull<<SHIFT)|(1ull<<UP),0) && m.bpm==bpm+6);
    assert(!panel_key(&m,(1ull<<SHIFT)|(1ull<<SPACE_OR_DOWN),0) && m.bpm==bpm+5);
    assert(!panel_key(&m,(1ull<<SHIFT)|(1ull<<G),0) && m.bpm==bpm);
    puts("VOICE: studio live G/H edit, tempo only on SHIFT macro OK");
}

static void test_motion_tab_kept(void) {
    Machine m={0};
    machine_init(&m);
    // The MOD landing applies only when arriving from VOICE. From GRID
    // the remembered tab is kept.
    m.motion_tab=MOTION_MIDI;
    assert(!stage_input(&m,1ull<<SPACE_OR_DOWN));
    assert(m.motion_page && m.motion_tab==MOTION_MIDI);
    puts("MOTION: tab kept from GRID, MOD landing only from VOICE OK");
}

static void test_panel_voice_gh(void) {
    // The SH5 panel remap must not eat the coarse keys on the sound page.
    Machine m5={.model=5,.column5=1,.sound_page=1};
    machine_init(&m5);
    m5.sound_page=1;
    assert(panel_key(&m5,1ull<<G,0)==1ull<<G);
    assert(panel_key(&m5,1ull<<H,0)==1ull<<H);
    Machine m4={.model=4,.sound_page=1};
    machine_init(&m4);
    m4.sound_page=1;
    assert(panel_key(&m4,1ull<<G,0)==1ull<<G);
    assert(panel_key(&m4,1ull<<H,0)==1ull<<H);
    puts("PANEL: G/H pass through on SH4 and SH5 sound pages OK");
}

static void test_route_coarse(void) {
    Machine m={0};
    machine_init(&m);
    // TEMPO_DEC opens the route page while stopped.
    assert(!stage_input(&m,1ull<<TEMPO_DEC) && m.route_page);
    m.routing.channel[0]=0;
    assert(!stage_input(&m,1ull<<H));
    assert(m.routing.channel[0]==4);
    assert(!stage_input(&m,1ull<<H));
    assert(m.routing.channel[0]==8);
    assert(!stage_input(&m,1ull<<G));
    assert(m.routing.channel[0]==4);
    // Wrapping matches L/R: 14 + 4 wraps to 2, and L/R still step by 1.
    m.routing.channel[0]=14;
    assert(!stage_input(&m,1ull<<H));
    assert(m.routing.channel[0]==2);
    assert(!stage_input(&m,1ull<<RIGHT));
    assert(m.routing.channel[0]==3);
    assert(!stage_input(&m,1ull<<BACK) && !m.route_page);
    puts("ROUTE: G/H channel +-4 wrapping, L/R +-1 OK");
}

static void test_song_coarse(void) {
    Machine m={0};
    machine_init(&m);
    edit(&m,1<<SYMBOL);
    assert(m.song.mode);
    edit(&m,1<<C);
    assert(m.song.length==1 && m.song.row[0].bars==1);
    unsigned bpm=m.bpm;
    edit(&m,1<<H);
    assert(m.song.row[0].bars==5 && m.bpm==bpm);
    edit(&m,1<<H);
    edit(&m,1<<H);
    edit(&m,1<<H);
    assert(m.song.row[0].bars==16);
    edit(&m,1<<G);
    assert(m.song.row[0].bars==12);
    edit(&m,1<<V);
    assert(m.playing);
    edit(&m,1<<H);
    assert(m.bpm==bpm && m.song.row[0].bars==12);
    edit(&m,1<<V);
    assert(!m.playing);
    puts("SONG: G/H coarse bars while editing, inert while playing OK");
}

static void test_macro_chord(void) {
    // The predicate main.c applies to the HELD mask: exact SHIFT chords
    // only. (The edge mask can never hold both bits of a natural chord
    // press — SHIFT edges first — which is why the held mask is tested.)
    assert(macro_chord((1ull<<SHIFT)|(1ull<<UP)));
    assert(macro_chord((1ull<<SHIFT)|(1ull<<SPACE_OR_DOWN)));
    assert(macro_chord((1ull<<SHIFT)|(1ull<<G)));
    assert(macro_chord((1ull<<SHIFT)|(1ull<<H)));
    assert(macro_chord((1ull<<SHIFT)|(1ull<<BACK)));
    assert(!macro_chord(1ull<<UP));
    assert(!macro_chord(1ull<<SHIFT));
    assert(!macro_chord((1ull<<SHIFT)|(1ull<<UP)|(1ull<<G)));
    assert(!macro_chord((1ull<<SHIFT)|(1ull<<E)));
    puts("MACRO: held-mask SHIFT chord predicate OK");
}

static void test_origins(void) {
    Machine m={0};
    machine_init(&m);
    m.model=5; m.column5=1;
    m.song.length=2;
    // From a messy state, each top-row key lands on its family root.
    m.motion_page=1; m.motion_tab=3;
    assert(!panel_key(&m,1ull<<NEXT_TRACK,0) && !m.motion_page && !m.song.mode);
    assert(!panel_key(&m,1ull<<EIWA,0) && m.sound_page);
    assert(!panel_key(&m,1ull<<MUTE_TRACK,0) && m.motion_page && m.motion_tab==MOTION_MOD && !m.sound_page);
    assert(!panel_key(&m,1ull<<TEMPO_DEC,0) && m.song.mode && !m.motion_page);
    assert(!panel_key(&m,1ull<<TOOLS_KEY,0) && m.flow.page==PARTS_VIEW);
    assert(!panel_key(&m,1ull<<PREV_TRACK,0) && library.page && m.home && !m.flow.page);
    // With the output live the library opens locked, like the HOME menu.
    assert(library.message==LIB_LOCKED);
    library=(Library){0}; m.home=0;
    // With the output off it opens with a fresh scan, like the HOME menu.
    assert(!panel_key(&m,1ull<<PREV_TRACK,1) && library.page==FILES_VIEW &&
        library.action==LIB_SCAN && m.home);
    library=(Library){0}; m.home=0;
    // Kokugo at the GRID root steps the edit track instead of jumping.
    m.song.mode=0;
    assert(panel_key(&m,1ull<<NEXT_TRACK,0)==1ull<<NEXT_TRACK);
    edit(&m,stage_input(&m,1ull<<NEXT_TRACK));
    assert(m.track==1);
    // FX origin works stopped, and BACK leaves the stopped FX editor.
    assert(!panel_key(&m,1ull<<LIST_KEY,0) && m.fx_page);
    assert(!stage_input(&m,1ull<<BACK) && !m.fx_page);
    // Live: the FX key cycles FX -> pad pages -> live root.
    m.playing=1;
    assert(!panel_key(&m,1ull<<LIST_KEY,0) && m.fx_page);
    assert(panel_key(&m,1ull<<LIST_KEY,0)==1ull<<MUTE_TRACK && !m.fx_page);
    m.play.page=1;
    assert(!panel_key(&m,1ull<<LIST_KEY,0) && !m.play.page && !m.fx_page);
    // GRID origin during song playback enters the song studio.
    m.song.mode=1;
    assert(!panel_key(&m,1ull<<NEXT_TRACK,0) && m.studio && !m.sound_page);
    assert(!panel_key(&m,1ull<<EIWA,0) && m.song.mode && m.studio && m.sound_page);
    assert(!panel_key(&m,1ull<<TOOLS_KEY,0) && !m.flow.page && m.playing && m.song.mode);
    assert(!panel_key(&m,1ull<<LIST_KEY,0) && m.fx_page && !m.studio && !m.sound_page && m.playing);
    assert(!panel_key(&m,1ull<<TEMPO_DEC,0) && !m.fx_page && m.playing && m.song.mode);
    assert(!panel_key(&m,1ull<<TEMPO_DEC,0) && m.flow.armed);
    m.playing=m.flow.armed=0;
    assert(!panel_key(&m,1ull<<EIWA,0) && m.sound_page && !m.song.mode);
    puts("ORIGINS: seven top-row families, FX cycle, song studio OK");
}

static void test_wave_editor(void) {
    Machine m={0};
    machine_init(&m);
    m.model=5; m.column5=1;
    m.bank[0][0].live.tone=WTAB;
    m.bank[0][0].live.color=3;
    Patch *p=&m.bank[0][0].live;
    m.sound_page=1;
    assert(!panel_key(&m,1ull<<ENTER,1));
    assert(m.wave_page && m.wave_no==3 && !m.wave_pos);
    // Cursor walks with wrap; values edit with fine and coarse steps.
    assert(!stage_input(&m,1ull<<X) && m.wave_pos==1);
    int8_t before=m.waves[3][1];
    assert(!stage_input(&m,1ull<<R) && m.waves[3][1]==before+1);
    assert(!stage_input(&m,1ull<<E) && m.waves[3][1]==before);
    m.waves[3][1]=120;
    assert(!stage_input(&m,1ull<<H) && m.waves[3][1]==127);
    assert(!stage_input(&m,1ull<<G) && m.waves[3][1]==111);
    // Touch paints a point and interpolates between scanned pen positions.
    assert(stage_touch(&m,WAVE_X+WAVE_DX*5+6,WAVE_Y-50,1) && m.wave_pos==5 && m.waves[3][5]==50);
    assert(stage_touch(&m,WAVE_X+WAVE_DX*8+6,WAVE_Y+10,0) && m.waves[3][6]==30 && m.waves[3][7]==10 && m.waves[3][8]==-10);
    assert(!stage_touch(&m,WAVE_X-1,WAVE_Y,1) && m.wave_pos==8);
    assert(!stage_touch(&m,WAVE_X+WAVE_DX*WAVE_POINTS,WAVE_Y,1) && m.wave_pos==8);
    assert(stage_touch(&m,WAVE_X+WAVE_DX*WAVE_POINTS-1,WAVE_Y,1) && m.wave_pos==WAVE_POINTS-1);
    // I fills the next factory shape; ERASE zeroes; U/D switch the slot.
    m.waves[3][0]=1;
    assert(!stage_input(&m,1ull<<I) && m.waves[3][8]==127); // sine
    assert(!stage_input(&m,1ull<<ERASE) && !m.waves[3][8]);
    assert(!panel_key(&m,1ull<<SPACE_OR_DOWN,0) && m.wave_no==4);
    assert(!panel_key(&m,1ull<<UP,0) && m.wave_no==3);
    assert(stage_touch(&m,356+58*6+12,380,1) && m.wave_no==6);
    assert(!panel_key(&m,1ull<<ENTER,0) && !m.wave_page && p->color==6);
    edit(&m,1u<<ENTER);
    assert(!panel_key(&m,1ull<<BACK,0) && !m.wave_page && p->color==6);
    // COLOR on a WAVE patch is the wave selector and clamps to the bank.
    m.sound_page=1; m.field=VCOLOR;
    m.bank[0][0].live.color=7;
    edit(&m,1u<<R);
    assert(m.bank[0][0].live.color==7);
    edit(&m,1u<<E);
    assert(m.bank[0][0].live.color==6);
    puts("WAVE EDITOR: entry, cursor, value, shape, slot and touch OK");
}

static void test_song_studio(void) {
    Machine m={0};
    machine_init(&m);
    m.model=5; m.column5=1;
    edit(&m,1<<SYMBOL);
    assert(m.song.mode);
    edit(&m,1<<C);
    m.playing=1;
    // SHIFT enters the studio over the playing song, as in pattern mode.
    edit(&m,stage_input(&m,1ull<<SHIFT));
    assert(m.studio && m.sound_page);
    // VOICE edits reach the sounding pattern, not the song.
    m.field=DRIVE;
    unsigned before=patch_at(current(&m),m.cursor)->drive;
    edit(&m,1u<<R);
    assert(patch_at(current(&m),m.cursor)->drive==before+1);
    assert(m.song.row[0].bars==1);
    // SHIFT again drops to the GRID inside the studio; SPACE opens MOTION.
    edit(&m,stage_input(&m,1ull<<SHIFT));
    assert(m.studio && !m.sound_page);
    assert(!stage_input(&m,1ull<<SPACE_OR_DOWN) && m.motion_page);
    // BACK leaves MOTION and the studio: back at the song.
    assert(!stage_input(&m,1ull<<BACK) && !m.motion_page && !m.studio);
    // HOME is the other way back.
    edit(&m,stage_input(&m,1ull<<SHIFT));
    assert(m.studio && m.sound_page);
    assert(!panel_key(&m,1ull<<HOME_KEY,0) && !m.studio && !m.sound_page);
    puts("SONG LIVE: SHIFT studio, VOICE/GRID/MOTION reach, HOME return OK");
}

int main(int argc,char **argv) {
    workshop();
    Machine touch={.model=5,.column5=1};
    machine_init(&touch);
    touch.tone_pick=2;
    assert(stage_touch(&touch,470,320,1)==2 && touch.tone_choice==PING);
    assert(stage_touch(&touch,100,355,1)==2 && touch.tone_choice==WTAB);
    assert(stage_touch(&touch,550,355,1)==2 && touch.tone_choice==DEEP);
    assert(stage_touch(&touch,550,395,1)==2 && touch.tone_choice==GRIT);
    unsigned listed=0;
    for (unsigned bank=TONE_SYNTH;bank<=TONE_EXTRA;++bank)
        for (unsigned side=0;side<2;++side)
            for (unsigned row=0;row<tone_rows(bank,side);++row)
                listed|=1u<<tone_cell(bank,side,row);
    assert(listed==(1u<<MODELS)-1);
    touch.tone_pick=0;
    touch.sound_page=1;
    assert(stage_touch(&touch,VOICE_PRESET_X+2,200,1) && touch.tone_pick==TONE_FACTORY);
    assert(!stage_input(&touch,1ull<<ENTER) && !touch.tone_pick);
    assert(factory_match(current(&touch)->live)==0);
    assert(stage_touch(&touch,VOICE_PRESET_X+2,200,1) && touch.tone_pick==TONE_FACTORY);
    assert(!stage_input(&touch,1ull<<SPACE_OR_DOWN) && touch.tone_choice==1);
    assert(!stage_input(&touch,1ull<<ENTER) && !touch.tone_pick);
    assert(factory_match(current(&touch)->live)==1);
    assert(!stage_input(&touch,1ull<<Q) && touch.engine_panel && touch.field==VCOLOR);
    assert(!stage_input(&touch,1ull<<SPACE_OR_DOWN) && touch.field==VATTACK);
    edit(&touch,stage_input(&touch,1ull<<RIGHT));
    assert(current(&touch)->live.shape==0x15);
    assert(stage_touch(&touch,390,VOICE_Y+2*VOICE_DY+23,1));
    assert(touch.field==VFOLD && current(&touch)->live.shape==0x1f);
    assert(!stage_input(&touch,1ull<<Q) && !touch.engine_panel);
    touch.sound_page=0;
    touch.playing=touch.song.mode=touch.song.length=touch.song.loop=1; touch.song.row[0].bars=4;
    assert(stage_touch(&touch,60,300,1) && touch.muted==255);
    assert(!stage_touch(&touch,420,319,0));
    assert(stage_touch(&touch,66,310,1) && !touch.muted);
    for (int i=0;i<2;i++) {
        assert(stage_touch(&touch,62,331,1) && live_log.tap==0x2ff);
        for (int j=0;j<8;j++) assert(touch.tracks[j].reverse_next==1-i);
    }
    assert(stage_touch(&touch,110,300,1) && touch.muted==1);
    assert(stage_touch(&touch,820,329,0) && touch.muted==255);
    assert(!stage_touch(&touch,110,310,0) && touch.muted==255);
    assert(!stage_touch(&touch,110,350,0));
    assert(stage_touch(&touch,110,350,1) && touch.tracks[0].reverse_next);
    assert(stage_touch(&touch,110,450,1) && live_log.hits[0]==1);
    assert(!stage_touch(&touch,210,450,0) && !live_log.hits[1]);
    assert(stage_touch(&touch,510,400,1) && live_log.hits[4]==1);
    assert(stage_touch(&touch,300,479,1) && live_log.hits[2]==1);
    factory_kit();
    for (int i=0;i<8;i++) {
        int peak=0;
        for (unsigned j=0;j<pcm_length[i];j++) peak|=pcm_data[i][j];
        assert(peak);
        pcm_length[i]=0;
    }
    kit_factory=0;
    test_browser();
    live_test();
    test_motion_editor();
    test_groove();
    test_links();
    test_modulation();
    test_motion();
    test_program_cues();
    test_midi_out();
    test_midi_map();
    test_scene_fx();
    test_scene_order();
    test_stage();
    test_scenes();
    test_mix(0);
    test_mix(8);
    test_mix(EXTRA);
    test_pcm();
    test_fx();
    test_binary();
    test_song();
    test_patterns();
    test_patches();
    test_voice();
    test_sample_sources();
    test_voice_panel();
    test_voice_crush_cap();
    test_voice_studio_live();
    test_motion_tab_kept();
    test_panel_voice_gh();
    test_route_coarse();
    test_song_coarse();
    test_song_studio();
    test_wave_editor();
    test_macro_chord();
    test_origins();
    test_synth();
    test_drive();
    test_decay_color();
    test_sub_depth();
    test_wave_model();
    test_panel_key();
    test_motion_tabs();
    static uint8_t data[1024*1024];
    for (int i=1;i<argc;++i) {
        FILE *f=fopen(argv[i],"rb");
        assert(f);
        unsigned n=fread(data,1,sizeof data,f);
        fclose(f);
        int model=model_from_fdt(data,n);
        assert(model==(strstr(argv[i],"pwsh4.dtb")?4:5));
        assert(!model_from_fdt(data,n-1));
        data[0]^=1;
        assert(!model_from_fdt(data,n));
        printf("DTB SH%d OK\n",model);
    }
    uint8_t cols[7]={0};
    cols[0]=8;
    assert(keys(4,cols)==1);
    cols[0]=0;
    cols[1]=128;
    assert(keys(5,cols)==1);
    cols[1]=32;
    assert(!keys(5,cols));
    for (unsigned j=0;j<7;j++) cols[j]=j==5?0:0x12;
    assert(!keys(5,cols) && !keys(4,cols));
    cols[3]|=128;
    assert(keys(5,cols)==1ull<<C);
    cols[2]|=128;
    assert(keys(5,cols)==((1ull<<C)|(1ull<<X)));
    Machine m={0};
    machine_init(&m);
    edit(&m,1<<Z);
    assert(m.cursor==15);
    edit(&m,1<<X);
    edit(&m,1<<V);
    for (int i=0;i<88200;++i) assert(frame(&m)==0);
    assert(!m.tick && !m.step);
    edit(&m,1<<C);
    int active=0;
    for (int i=0;i<5513;++i) {
        uint32_t v=frame(&m);
        assert((v&65535)==(v>>16));
        assert((int16_t)v<=1024 && (int16_t)v>=-1024);
        active|=v!=0;
    }
    assert(m.step==1 && m.tick==60 && active);
    edit(&m,1<<D);
    edit(&m,1<<V);
    assert(!m.playing && !current(&m)->note[0] && frame(&m)==0);
    m.model=5; m.column5=1;
    for(int i=0;i<40;++i) panel_key(&m,(1ull<<SHIFT)|(1ull<<G),0);
    assert(m.bpm==50);
    for(int i=0;i<40;++i) panel_key(&m,(1ull<<SHIFT)|(1ull<<H),0);
    assert(m.bpm==200);
    puts("keys, rests, pitch, step timing and bounds OK");
}
