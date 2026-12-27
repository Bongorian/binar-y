#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "perf.h"
#include "midi.h"

static Entry entry(unsigned slot,unsigned bars) {
    Entry e={.bars=bars};
    e.part[0]=part_for(slot);
    return e;
}


extern unsigned pixel_writes;
static unsigned calls;
void service(void) { ++calls; }

static void save(const char *file) {
    FILE *out=fopen(file,"wb");
    assert(out && fwrite(pixels,sizeof pixels,1,out)==1);
    assert(!fclose(out));
}

// Compare a partial update against a clean render of the same machine.
static void check_refresh(Machine *m,enum output out,unsigned vol) {
    static uint16_t expected[HEIGHT][WIDTH];
    memcpy(expected,pixels,sizeof pixels);
    Machine other={0};
    machine_init(&other);
    other.song.mode=!m->song.mode;
    ui_draw(&other,OFF,8,0);
    ui_draw(m,out,vol,0);
    assert(!memcmp(expected,pixels,sizeof pixels));
}

static void stage_labels(Machine *m) {
    const unsigned tones[]={KICK,REES,HAT,CLAP,ACID,WIRE,BEND,FOLD};
    for (unsigned t=0;t<8;t++) m->bank[t][m->tracks[t].slot].live.tone=tones[t];
    m->model=5;
    m->column5=1;
}

static void scene_fixture(Machine *m) {
    m->scenes.used=0x77;
    for (unsigned i=0;i<SCENES;++i) {
        if (!(m->scenes.used&(1u<<i))) continue;
        Scene *s=&m->scenes.bank[i];
        s->muted=i?i*41:m->muted|row_cuts(m);
        for (unsigned t=0;t<TRACKS;++t) s->slot[t]=m->tracks[t].slot^((i>>((t+1)%3))&1);
    }
}

static void test_midi_scene_display(void) {
    Machine m={.model=5,.column5=1,.storage=SD_OK};
    machine_init(&m);
    m.route_page=1;
    m.midi=MIDI_LINK;
    m.ports=MIDI_TX|MIDI_RX;
    m.routing.clock=1;
    m.track=3;
    m.routing.route[3]=EXTERNAL;
    m.routing.channel[3]=9;
    m.routing.route[5]=LAYER;
    m.routing.route[6]=EXTERNAL;
    ui_draw(&m,OFF,8,0);
    save("build/route.rgb565");
    check_refresh(&m,OFF,8);
    m.route_page=m.ports=0;
    scene_fixture(&m);
    const unsigned states[]={MIDI_OFF,MIDI_WAIT,MIDI_LINK,MIDI_ERROR,MIDI_OFF};
    for (unsigned live=0;live<2;++live) {
        m.playing=live;
        for (unsigned i=0;i<sizeof states/sizeof states[0];++i) {
            m.midi=states[i];
            ui_draw(&m,OFF,8,0);
            check_refresh(&m,OFF,8);
        }
    }
    // Even an inactive send stores its value. The scene match must reflect it.
    uint16_t match=pixels[431][93];
    m.fx.send[7]=8;
    ui_draw(&m,OFF,8,0);
    assert(pixels[431][93]!=match);
    check_refresh(&m,OFF,8);
    m.fx=m.scenes.bank[0].fx;
    ui_draw(&m,OFF,8,0);
    assert(pixels[431][93]==match);
    check_refresh(&m,OFF,8);
}

static void test_motion_display(void) {
    Machine m={.model=5,.column5=1,.track=4,.ports=3,.midi=MIDI_LINK,.motion_page=1,.lane=AUTO_A};
    machine_init(&m);
    m.routing.route[4]=EXTERNAL;
    m.routing.channel[4]=9;
    Pattern *p=current(&m);
    p->motion=(Motion){.cc={75,72},.program=18,.transpose=-12};
    m.cursor=6;
    m.step=10;
    m.playing=1;
    for (unsigned i=0;i<16;++i) {
        p->note[i]=i%3!=2;
        p->motion.lane[0][i]=p->note[i]?127-(i*43)%96:0;
        p->motion.lane[1][i]=8+8*i;
        p->motion.lane[2][i]=i%4==1?0:128-(i%4)*32-i;
    }
    ui_draw(&m,HP,8,0);
    save("build/motion.rgb565");
    check_refresh(&m,HP,8);
    pixel_writes=0;
    ++m.step;
    ui_draw(&m,HP,8,0);
    assert(pixel_writes && pixel_writes<5000);
    check_refresh(&m,HP,8);
    m.routing.route[4]=LOCAL;
    m.ports=m.midi=0;
    p->motion.filter=1;
    p->motion.rate=3;
    p->motion.heat=11;
    p->motion.swing=8;
    p->motion.glide=3;
    for (unsigned i=0;i<16;++i) {
        p->motion.mod[0][i]=19+(i*7);
        p->motion.mod[1][i]=i%4==3?121:48+5*i;
        p->motion.mod[2][i]=i%4==2?0:113-6*i;
        p->motion.time[i]=i?((i%5==1?TIE:i%4==3?SLIDE:0)<<5)|((i*7%21-10)&31):0;
    }
    for (unsigned tab=1;tab<=2;++tab) {
        m.motion_tab=tab;
        m.cursor=7;
        m.lane=0;
        ui_draw(&m,HP,8,0);
        save(tab==MOTION_MOD?"build/mod.rgb565":"build/groove.rgb565");
        check_refresh(&m,HP,8);
        pixel_writes=0;
        ++m.step;
        ui_draw(&m,HP,8,0);
        assert(pixel_writes && pixel_writes<5000);
        for (unsigned j=0;j<(tab==MOTION_MOD?MOTION_FIELDS:GROOVE_FIELDS);++j) {
            m.lane=j;
            m.cursor=j;
            p->motion.wave=j%4;
            ui_draw(&m,HP,8,0);
            check_refresh(&m,HP,8);
        }
    }
    m.motion_tab=MOTION_TRIG;
    m.lane=CONDITION;
    m.cursor=6;
    m.head[4]=(Playhead){.index=4,.length=11,.cycle=2,.allowed=1};
    Rhythm *r=&p->motion.rhythm;
    *r=(Rhythm){.length=11,.pulses=12,.seed=23};
    for (unsigned i=0;i<11;++i) {
        r->step[i].skip=(i%4)*20;
        r->step[i].extra=i%3==0?i/3+1:0;
        p->note[i]=i%4!=1;
    }
    r->step[2].condition=FIRST;
    r->step[4].condition=PERIODIC;
    r->step[6].condition=PERIODIC+8;
    r->step[8].condition=ELSE;
    r->step[10].condition=PREV;
    ui_draw(&m,HP,8,0);
    save("build/trig.rgb565");
    check_refresh(&m,HP,8);
    for (unsigned i=0;i<CONDITIONS;++i) {
        m.lane=i%TRIG_FIELDS;
        m.cursor=i%16;
        r->step[m.cursor]=(Trigger){i%2?0:100,i,i%8};
        m.head[4].index=i%11;
        m.head[4].allowed=i%2;
        m.head[4].cycle=i*37;
        ui_draw(&m,HP,8,0);
        check_refresh(&m,HP,8);
    }
    m.motion_tab=MOTION_MIDI;
    m.playing=0;
    for (unsigned j=0;j<MOTION_FIELDS;++j) {
        m.lane=j;
        m.cursor=j;
        m.learn=j==AUTO_B;
        p->motion.cc[0]=j?0:120;
        p->motion.program=j?128:0;
        p->motion.transpose=j?24:0;
        ui_draw(&m,OFF,8,0);
        check_refresh(&m,OFF,8);
    }
}

static void test_scene_list(void) {
    // Silent display fixtures, with references to empty pattern slots.
    Machine m={.model=5,.column5=1,.storage=SD_OK};
    machine_init(&m);
    m.song.mode=1;
    scene_fixture(&m);
    for (unsigned i=0;i<8;++i) {
        if (m.scenes.used&(1u<<i))
            for (unsigned t=0;t<8;++t) m.scenes.bank[i].slot[t]=(i*3+t)&7;
        unsigned ids[]={1,2,5,3,7,2,6,1};
        m.song.row[i]=(Entry){.bars=1u<<(i%5),.scene=ids[i]};
    }
    m.scenes.bank[2].fx=(Effects){3,5,4,2,0,0xb2,{4,6,7,1,8,2,3,5}};
    m.song.length=8;
    m.song.pos=3;
    m.song.loop=1;
    ui_draw(&m,OFF,8,0);
    save("build/chain.rgb565");
    check_refresh(&m,OFF,8);
    assert(!stage_input(&m,1ull<<ERASE));
    ui_draw(&m,OFF,8,0);
    save("build/picker.rgb565");
    check_refresh(&m,OFF,8);
    assert(!stage_input(&m,1ull<<BACK));
    edit(&m,1u<<UP);
    m.song.pass=7;
    stage_labels(&m);
    m.step=12;
    ui_draw(&m,HP,8,0);
    save("build/chain-live.rgb565");
    check_refresh(&m,HP,8);
    for (int i=0;i<10;++i) {
        if (i==1) stage_input(&m,1ull<<X);
        if (i==2) stage_input(&m,1ull<<W);
        m.step=15;
        m.tick=661500-m.bpm;
        render(&m,0,1);
        ui_draw(&m,HP,8,0);
        check_refresh(&m,HP,8);
    }
    edit(&m,1u<<V);
    m.song.length=64;
    for (int i=0;i<64;++i) m.song.row[i]=(Entry){.scene=2,.bars=16};
    m.song.pos=63;
    ui_draw(&m,OFF,8,0);
    check_refresh(&m,OFF,8);
}

static void test_shared_header(void) {
    enum { X=426, Y=19, W=404, H=32 };
    static uint16_t expected[2][H][W];
    Machine base={.model=5,.column5=1,.track=6,.storage=SD_OK};
    machine_init(&base);
    base.bpm=200;
    base.song.length=1;
    base.song.row[0]=entry(0,1);
    monitor=(Monitor){0};
    library=(Library){0};
    memset(&report,0,sizeof report);
    touch.phase=touch.down=0;
    for (unsigned muted=0;muted<2;++muted) {
        base.muted=muted<<base.track;
        ui_draw(&base,HP,24,0);
        for (unsigned y=0;y<H;++y) memcpy(expected[muted][y],&pixels[Y+y][X],sizeof expected[muted][y]);
    }
    assert(memcmp(expected[0],expected[1],sizeof expected[0]));
    enum { HOME, LIB, VOICE, WAVE, BEAT, PARTS, DRAW, TAKE, MOTION, MIDI_ROUTE, LIVE, FX, SAMPLE_EDIT,
        TOUCH_PAD, ALTER_PAD, KEYS, PERF, VIEWS };
    for (unsigned view=0;view<VIEWS;++view) {
        Machine m=base;
        switch (view) {
        case HOME: m.home=1; m.changed=1; break;
        case LIB: m.home=1; library.page=FILES_VIEW; break;
        case VOICE: m.sound_page=1; break;
        case WAVE: m.wave_page=1; break;
        case BEAT: m.flow.page=BEAT_VIEW; break;
        case PARTS: m.flow.page=PARTS_VIEW; break;
        case DRAW: m.flow.page=DRAW_VIEW; m.flow.fine=1; break;
        case TAKE: m.flow.page=TAKE_VIEW; break;
        case MOTION: m.motion_page=1; break;
        case MIDI_ROUTE: m.route_page=1; break;
        case LIVE: m.playing=1; break;
        case FX: m.fx_page=1; break;
        case SAMPLE_EDIT: m.sampler.open=1; break;
        case TOUCH_PAD: m.play.page=TOUCH_VIEW; m.play.focus=m.track; break;
        case ALTER_PAD: m.play.page=ALTER_VIEW; break;
        case KEYS: m.play.page=TEST_VIEW; break;
        case PERF: monitor.page=1; break;
        }
        for (unsigned muted=0;muted<2;++muted) {
            m.muted=muted<<m.track;
            ui_draw(&m,HP,24,0);
            for (unsigned y=0;y<H;++y) {
                // The PERF USB status sits below the output readout.
                unsigned count=view==PERF && y+Y>43?696-X:W;
                if (memcmp(expected[muted][y],&pixels[Y+y][X],count*sizeof(uint16_t))) {
                    fprintf(stderr,"Shared header differs in view %u, row %u, mute %u\n",view,Y+y,muted);
                    assert(0);
                }
            }
        }
        library.page=monitor.page=0;
    }
}

int main(void) {
    Machine m={0};
    ui_audio_fault(4,UINT32_MAX,UINT32_MAX);
    ui_splash(5);
    save("build/boot.rgb565");
    m.model=5; m.column5=1; // Match the full SH5 matrix in tests/emulate.py.
    machine_init(&m);
    m.storage=SD_OK;
    ui_draw(&m,OFF,8,0);
    save("build/ready.rgb565");
    {
        Machine a=m;
        a.song.mode=a.song.length=1;
        a.song.row[0]=(Entry){.scene=1,.bars=8};
        a.scenes.used=1;
        for (int i=0;i<8;i++) {
            a.scenes.bank[0].slot[i]=i&1;
            a.bank[i][i&1].live.tone=(int[]){KICK,REES,HAT,CLAP,ACID,PLUK,BEND,FOLD}[i];
            for (int j=i%4;j<16;j+=i%4+2) a.bank[i][i&1].note[j]=1+(i+j)%12;
        }
        a.flow.page=PARTS_VIEW;
        ui_draw(&a,OFF,8,0); save("build/parts.rgb565");
        Machine beat=a;
        beat.song.mode=0;beat.flow.page=BEAT_VIEW;beat.flow.beat=1;
        for (int j=0;j<8;j++) {
            beat.tracks[j].slot=beat.tracks[j].next=j&1;
            beat.bank[j][1-(j&1)].note[(j*3)%16]=4;
        }
        beat.track=2;beat.cursor=7;beat.muted=16;
        ui_draw(&beat,HP,16,0); save("build/beat.rgb565");
        beat.playing=1;beat.step=6;beat.tracks[3].next=0;
        ui_draw(&beat,HP,16,0);check_refresh(&beat,HP,16);
        beat.flow.add=4;ui_draw(&beat,HP,16,0);check_refresh(&beat,HP,16);
        a.flow.page=DRAW_VIEW; a.flow.lane=PEN_FILTER;
        for (int i=0;i<16;i++) current(&a)->motion.mod[0][i]=20+(i*21)%105;
        a.cursor=8;ui_draw(&a,OFF,8,0); save("build/pen.rgb565");
        a.flow.fine=1; ui_draw(&a,HP,16,0); check_refresh(&a,HP,16); save("build/fine.rgb565");
        a.flow.fine=0;
        a.flow.page=TAKE_VIEW; a.flow.count=6;
        for (int i=0;i<6;i++) { a.flow.run[i].scene=i+1; a.flow.run[i].bars=2<<(i%4); }
        ui_draw(&a,OFF,8,0); save("build/take.rgb565");
        a.flow.confirm=1;
        ui_draw(&a,OFF,8,0); check_refresh(&a,OFF,8); save("build/take-confirm.rgb565");
        a.flow.confirm=0;
    }
    m.model=5; m.column5=1;
    for (m.home=10;m.home;m.home--) {
        ui_draw(&m,OFF,8,0);
        if (m.home==1) save("build/home.rgb565");
    }
    m.home=1;
    m.changed=1;
    m.track=6;
    m.bpm=200;
    ui_draw(&m,HP,24,0);
    save("build/home-dirty.rgb565");
    library_new_from_home();
    ui_draw(&m,HP,24,0);
    save("build/new-song.rgb565");
    library=(Library){0};
    m.changed=m.track=0;
    m.bpm=120;
    library=(Library){.page=FILES_VIEW,.index=2};
    for (unsigned j=0;j<8;j++) library.file[j].ready=1;
    library.file[0]=(SongFile){.name="SET",.bpm=150,.rows=32,.scenes=255,.ready=1,.bars=128};
    library.file[1]=(SongFile){.name="IRONWALL",.bpm=140,.rows=8,.scenes=27,.ready=1,.bars=32};
    library.file[2]=(SongFile){.name="RIVET",.bpm=160,.rows=12,.scenes=119,.ready=1,.bars=96};
    library.file[3]=(SongFile){.name="BREACH",.bpm=168,.rows=12,.scenes=99,.ready=1,.bars=100};
    ui_draw(&m,OFF,0,0);
    save("build/files.rgb565");
    library.page=DEMO_VIEW;
    static const char *const demo_title[DEMO_COUNT]={"PRESS","RIVET","BREACH","SPLIT","CINDER","BASALT","SHIVER","VOLTAGE"};
    static const unsigned demo_bpm[DEMO_COUNT]={150,160,168,135,175,144,180,147};
    static const unsigned demo_bars[DEMO_COUNT]={96,96,100,88,96,96,104,96};
    for (unsigned j=0;j<DEMO_COUNT;++j) {
        SongFile *f=&library.file[DEMO_FIRST+j];
        *f=(SongFile){.bpm=demo_bpm[j],.rows=12,.scenes=255,.ready=1,.bars=demo_bars[j]};
        strcpy(f->name,demo_title[j]);
    }
    library.index=0;
    ui_draw(&m,OFF,0,0);
    save("build/demos.rgb565");
    library.page=FACTORY_VIEW;
    ui_draw(&m,OFF,0,0);
    save("build/factory.rgb565");
    library=(Library){0};
    m.home=0;
    m.model=0; m.column5=0;
    ui_draw(&m,OFF,8,0);
    // Pixel fixture only. Exercise all bar heights and both highlight states.
    for (int i=0;i<16;++i) current(&m)->note[i]=(7*i+2)%13;
    current(&m)->locks=0x1109;
    m.cursor=5;
    m.step=8;
    current(&m)->stored[8].tone=BEND;
    m.bank[0][1]=m.bank[0][0];
    m.bank[0][1].live=(Patch){SYNC,1,8,12,4,0,0,0};
    for (int i=0;i<16;i+=3) m.bank[0][1].note[i]=0;
    m.bank[0][1].locks=0x1100;
    m.bank[0][2].live.tone=RUST;
    current(&m)->live=(Patch){RASP,0,11,5,0,9,5,0};
    m.playing=0;
    m.tracks[0].next=0;
    ui_draw(&m,HP,8,0);
    save("build/edit.rgb565");
    Machine prep=m;
    prep.model=5; prep.column5=1;
    prep.flow.page=BEAT_VIEW; ui_draw(&prep,HP,8,0); prep.flow.page=0;
    for (unsigned i=0;i<16;i++) {
        prep.cursor=i;
        ui_draw(&prep,HP,8,0);
        for (unsigned j=0;j<16;j++)
            assert((pixels[18+8*(j/4)][24+8*(j%4)]==0xffff)==(i==j));
    }
    prep.cursor=m.cursor;
    ui_draw(&prep,HP,8,0);
    save("build/grid5.rgb565");
    prep.model=5; prep.column5=1; prep.playing=1; prep.studio=PREP;
    ui_draw(&prep,HP,16,0); check_refresh(&prep,HP,16);
    save("build/prep.rgb565");
    ui_draw(&m,HP,8,0);
    edit(&m,1u<<SHIFT);
    m.field=GATE;
    ui_draw(&m,HP,8,0);
    save("build/voice.rgb565");
    // Filter ON: the FILT readout, CUT/RES values and the filtered scope
    // must render and converge like any other VOICE state.
    current(&m)->motion.filter=1;
    current(&m)->motion.mod[0][m.cursor]=90;
    current(&m)->motion.mod[1][m.cursor]=40;
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    save("build/voice-filt.rgb565");
    current(&m)->motion.filter=0;
    current(&m)->motion.mod[0][m.cursor]=0;
    current(&m)->motion.mod[1][m.cursor]=0;
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    m.model=5; m.column5=1;
    // A fresh SH5 machine for the column5 VOICE fixture: the model never
    // changes at runtime, so switch machines, not fields.
    Machine v5={0}; machine_init(&v5); v5.model=5; v5.column5=1;
    v5.cursor=5;
    Pattern *va=&v5.bank[0][0],*vb=&v5.bank[0][1];
    va->live=(Patch){.tone=RASP,.octave=1,.drive=9,.crush=3,.gate=6,.decay=5,.color=4};
    va->note[1]=va->note[5]=va->note[9]=2;
    va->motion.filter=1;
    va->motion.mod[0][5]=90;
    va->motion.mod[1][5]=40;
    vb->live=(Patch){.tone=WTAB,.octave=1,.drive=4,.gate=5,.decay=8,.color=2};
    vb->note[5]=8;
    ui_draw(&v5,HP,8,0);
    edit(&v5,1u<<SHIFT);
    v5.field=VCUT;
    ui_draw(&v5,HP,8,0);
    check_refresh(&v5,HP,8);
    save("build/voice5.rgb565");
    va->live=factory_preset[0].patch;
    vb->live=factory_preset[1].patch;
    stage_input(&v5,1ull<<Q);
    v5.field=VATTACK;
    ui_draw(&v5,HP,8,0);
    check_refresh(&v5,HP,8);
    save("build/voice-engine.rgb565");
    assert(stage_touch(&v5,VOICE_PRESET_X+2,200,1) && v5.tone_pick==TONE_FACTORY);
    ui_draw(&v5,HP,8,0);
    check_refresh(&v5,HP,8);
    save("build/voice-presets.rgb565");
    // WAVE editor fixture: a WTAB patch opens the full-screen table editor.
    Machine wv={0}; machine_init(&wv); wv.model=5; wv.column5=1;
    wv.bank[0][0].live.tone=WTAB; wv.bank[0][0].live.color=1;
    wv.sound_page=1;
    edit(&wv,1u<<ENTER);
    assert(wv.wave_page && wv.wave_no==1);
    wv.wave_pos=9;
    ui_draw(&wv,HP,8,0);
    check_refresh(&wv,HP,8);
    save("build/wave.rgb565");
    assert(!stage_input(&m,1ull<<ERASE) && m.tone_pick);
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    assert(!stage_input(&m,1ull<<RIGHT) && m.tone_choice==KICK);
    pixel_writes=0;
    ui_draw(&m,HP,8,0);
    assert(pixel_writes && pixel_writes<50000);
    check_refresh(&m,HP,8);
    save("build/tones.rgb565");
    assert(!stage_input(&m,1ull<<LEFT) && m.tone_choice==RASP);
    factory_kit();
    assert(!stage_input(&m,1ull<<SHIFT) && m.tone_pick==2);
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    save("build/pcm.rgb565");
    source_init();
    Machine cut=m;
    sample_open(&cut,0);
    cut.sampler.draft.start=210;
    cut.sampler.draft.end=3490;
    ui_draw(&cut,HP,8,0); check_refresh(&cut,HP,8);
    save("build/sample.rgb565");
    sample_key(&cut,1ull<<P,0);
    ui_draw(&cut,HP,8,0);
    save("build/mic-record.rgb565");
    for (unsigned i=0;i<PCM_POINTS;++i)
        take_pcm[i]=((int)(i%191)-95)*(int)(1+(PCM_POINTS-i)/104);
    cut.sampler.take=1;
    cut.sampler.draft=(SampleCut){0};
    cut.sampler.message=CUT_TAKEN;
    ui_draw(&cut,OFF,0,0); check_refresh(&cut,OFF,0);
    save("build/mic-ready.rgb565");
    sample_open(&cut,0);
    cut.sampler.draft.flags=MIC_CUT;
    mic_slots=1;
    memcpy(mic_name[0],"WWWWWWWW",9);
    ui_draw(&cut,OFF,0,0); check_refresh(&cut,OFF,0);
    save("build/sample-long.rgb565");
    mic_name[0][0]=0;
    mic_slots=0;
    sample_open(&cut,0);
    sample_key(&cut,1ull<<SHIFT,0);
    sample_key(&cut,1ull<<X,0);
    sample_touch(&cut,392,142,1); sample_touch(&cut,615,250,0);
    ui_draw(&cut,HP,8,0); check_refresh(&cut,HP,8);
    save("build/draw.rgb565");
    ui_draw(&m,HP,8,0);
    kit_factory=0;
    pcm_length[0]=0;
    Machine fresh={0}; machine_init(&fresh); ui_draw(&fresh,OFF,8,0); ui_draw(&m,HP,8,0);
    assert(!stage_input(&m,1ull<<Q) && m.notice==NO_SAMPLE);
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    memset(pcm_length,0,sizeof pcm_length);
    assert(!stage_input(&m,1ull<<SHIFT) && m.tone_pick==1);
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    assert(!stage_input(&m,1ull<<A) && !m.tone_pick);
    ui_draw(&m,HP,8,0);
    for (unsigned tone=0;tone<TONES;++tone) {
        current(&m)->live.tone=tone^8;
        ui_draw(&m,HP,8,0);
        current(&m)->live.tone=tone;
        ui_draw(&m,HP,8,0);
        check_refresh(&m,HP,8);
    }
    current(&m)->live.tone=TONES+7;
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    current(&m)->live.tone=RASP;
    edit(&m,1u<<SHIFT);
    m.tracks[0].next=1;
    m.playing=1;
    // A non-playing framebuffer fixture for track states and gain extremes.
    for (unsigned t=1;t<TRACKS;++t) {
        Track *tr=&m.tracks[t];
        tr->level=16-t;
        tr->slot=tr->next=(t*3)%SLOTS;
        if (t==4) tr->next^=1;
        for (unsigned i=0;i<16;++i)
            m.bank[t][tr->slot].note[i]=(i*t+3*t)%13;
    }
    m.muted=0x24;
    stage_labels(&m);
    scene_fixture(&m);
    Machine copy=m;
    ui_draw(&m,HP,8,0);
    assert(!memcmp(&copy,&m,sizeof m));
    save("build/screen.rgb565");
    pixel_writes=0;
    ui_draw(&m,HP,8,0);
    assert(pixel_writes==0);
    ++m.step;
    calls=0;
    ui_draw(&m,HP,8,0);
    printf("Playback step: %u pixel writes, %u service calls\n",pixel_writes,calls);
    assert(pixel_writes==552 && calls);
    check_refresh(&m,HP,8);
    Machine poly=m;
    poly.step=11;
    for (unsigned t=0;t<TRACKS;++t) {
        unsigned len=(unsigned[]){16,5,7,12,3,16,11,8}[t];
        poly.bank[t][poly.tracks[t].slot].motion.rhythm.length=len%16;
        poly.head[t]=(Playhead){.index=11%len,.length=len,.allowed=t!=3};
    }
    ui_draw(&poly,HP,8,0);
    save("build/poly.rgb565");
    check_refresh(&poly,HP,8);
    pixel_writes=0;
    for (unsigned t=0;t<TRACKS;++t) poly.head[t].index=12%poly.head[t].length;
    ui_draw(&poly,HP,8,0);
    assert(pixel_writes && pixel_writes<=8*2*23*3);
    check_refresh(&poly,HP,8);
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    assert(!stage_input(&m,1ull<<W));
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    assert(!stage_input(&m,1ull<<F_OR_K));
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    assert(!stage_input(&m,1ull<<B_OR_M));
    ui_draw(&m,HP,8,0);
    save("build/scene.rgb565");
    check_refresh(&m,HP,8);
    assert(!stage_input(&m,1ull<<ENTER));
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    assert(!stage_input(&m,1ull<<B_OR_M));
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    m.tracks[0].next=m.tracks[0].slot;
    m.notice=STOP_FIRST;
    ui_draw(&m,HP,0,0);
    check_refresh(&m,HP,0);
    for (int i=0;i<16;++i) {
        m.cursor=i;
        m.storage=i%(SD_BUSY+1);
        m.notice=i%(SONG_EMPTY+1);
        m.changed=i%2;
        current(&m)->note[i]=i%13;
        *patch_at(current(&m),i)=(Patch){i%TONES,i%3,i,15-i,i%8,0,0,0};
        ui_draw(&m,FAULT,20,i%7);
    }
    // Display-only fixtures. No playback or persistent pattern data.
    Pattern a=m.bank[0][0],b=m.bank[0][1];
    m=(Machine){0};
    machine_init(&m);
    m.storage=SD_OK;
    m.song.mode=1;
    ui_draw(&m,OFF,8,0);
    save("build/empty.rgb565");
    edit(&m,1u<<C);
    ui_draw(&m,OFF,8,0);
    check_refresh(&m,OFF,8);
    m.bank[0][0]=a;
    m.bank[0][1]=b;
    m.song.length=12;
    for (int i=0;i<12;++i) m.song.row[i]=entry((i*5+1)%8,1u<<(i%4));
    m.song.row[3].part[0].sides=0x68;
    m.song.pos=3;
    m.song.pass=3;
    m.song.row[3].silent=0x42;
    m.song.row[4].silent=0x90;
    for (unsigned t=0;t<TRACKS;++t) {
        if (t) m.song.row[3].part[t]=part_for(t);
        m.tracks[t].slot=side_at(&m.song.row[3],t,3);
    }
    m.playing=1;
    m.step=6;
    m.muted=4;
    m.tracks[5].reverse_next=1;
    scene_fixture(&m);
    ui_draw(&m,HP,8,0);
    save("build/song.rgb565");
    assert(!stage_input(&m,1ull<<X));
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    assert(!stage_input(&m,1ull<<X));
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    pixel_writes=0;
    ++m.step;
    ui_draw(&m,HP,8,0);
    printf("Song step: %u pixel writes\n",pixel_writes);
    assert(pixel_writes==1056);
    for (unsigned q=1;q<=4;q++) {
        m.tick=(q%4)*(STEP_TICKS/4);
        pixel_writes=0;
        ui_draw(&m,HP,8,0);
        assert(pixel_writes>0 && pixel_writes<=44*12*2);
        check_refresh(&m,HP,8);
    }
    for (unsigned i=0;i<TRACKS;++i) {
        m.track=i;
        m.muted^=1u<<i;
        ui_draw(&m,HP,8,0);
        check_refresh(&m,HP,8);
    }
    // A frame can be superseded while its track columns are still pending.
    ui_budget=6;
    m.muted^=255;
    ui_draw(&m,HP,8,0);
    assert(ui_pending);
    m.muted^=0x53;
    for (unsigned i=0;i<TRACKS;++i) m.tracks[i].reverse_next^=1;
    for (unsigned i=0;i<8;++i) {
        m.tick=i*STEP_TICKS/8;
        ui_draw(&m,HP,8,0);
    }
    assert(!ui_pending);
    check_refresh(&m,HP,8);
    pixel_writes=0;
    m.tick+=STEP_TICKS/44+1;
    ui_draw(&m,HP,8,0);
    assert(pixel_writes==12);
    check_refresh(&m,HP,8);
    // Exercise all rows with simultaneous slot, scene and mute changes.
    // Compare the converged frame with a fresh render, pixel for pixel.
    Machine saved=m;
    for (unsigned row=0;row<m.song.length;row++) {
        m.song.pos=row;
        m.song.pass=0;
        m.step=(row*5)%16;
        m.tick=(row*42175)%STEP_TICKS;
        m.track=row%TRACKS;
        m.scenes.current=(row%3)?1+row%3:0;
        m.scenes.pending=(row%2)?2:0;
        m.muted^=255;
        for (unsigned t=0;t<TRACKS;t++) {
            m.tracks[t].slot=(row+t)%SLOTS;
            m.tracks[t].reverse_next^=1;
        }
        unsigned frames=0;
        do {
            ui_draw(&m,HP,8,0);
            assert(++frames<=6);
        } while (ui_pending);
        check_refresh(&m,HP,8);
    }
    m=saved;
    ui_budget=0;
    m.tick=0;
    for (unsigned i=0;i<TRACKS;++i) m.tracks[i].reverse_next^=1;
    m.track=m.muted=0;
    m.tracks[5].reverse_next=0;
    m.playing=0;
    m.song.pass=0;
    m.step=0;
    ui_draw(&m,HP,8,0);
    save("build/order.rgb565");
    edit(&m,1u<<SHIFT);
    m.bit=3;
    ui_draw(&m,HP,8,0);
    save("build/bits.rgb565");
    edit(&m,1u<<SHIFT);
    m.playing=1;
    m.song.pos=11;
    m.song.pass=5;
    m.tracks[0].slot=side_at(&m.song.row[11],0,5);
    m.step=12;
    ui_draw(&m,HP,8,0);
    save("build/outro.rgb565");
    check_refresh(&m,HP,8);
    // Sweep through 01:00 and the 00:08 alert, including the loop boundary.
    for (int i=0;i<12;++i) {
        m.song.pos=i;
        for (int j=0;j<m.song.row[i].bars;++j) {
            m.song.pass=j;
            for (int k=0;k<16;k+=8) {
                m.step=k;
                ui_draw(&m,HP,8,0);
                check_refresh(&m,HP,8);
            }
        }
    }
    m.song.loop=1;
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    m.song.pos=m.song.pass=m.step=0;
    ui_draw(&m,HP,8,0);
    check_refresh(&m,HP,8);
    m.song.loop=0;
    m.song.length=SONG_ROWS;
    for (int i=0;i<SONG_ROWS;++i) m.song.row[i]=entry(7,MAX_BARS);
    m.song.pos=63;
    m.song.pass=15;
    m.tracks[0].slot=7;
    m.playing=0;
    m.song.ended=1;
    ui_draw(&m,HP,20,0);
    save("build/end.rgb565");
    check_refresh(&m,HP,20);
    m.notice=MUTE_FIRST;
    ui_draw(&m,HP,20,0);
    check_refresh(&m,HP,20);
    m.notice=NORMAL;
    ui_draw(&m,OFF,20,0);
    check_refresh(&m,OFF,20);
    for (int i=0;i<64;++i) {
        m.song.length=i+1;
        m.song.pos=i;
        m.song.loop=i&1;
        m.song.ended=0;
        m.playing=1;
        m.bpm=50;
        m.song.row[i]=entry(i%8,16);
        m.step=i%16;
        ui_draw(&m,HP,20,0);
    }
    m.playing=0;
    ui_draw(&m,HP,20,0);
    check_refresh(&m,HP,20);
    m.bits=1;
    ui_draw(&m,HP,20,0);
    check_refresh(&m,HP,20);
    for (int i=0;i<8;++i) {
        m.bit=i;
        ui_draw(&m,HP,20,0);
        check_refresh(&m,HP,20);
    }
    m=(Machine){0};
    machine_init(&m);
    m.playing=m.studio=1;
    for (int v=0;v<2;++v) {
        m.sound_page=v;
        for (int i=0;i<32;++i) {
            m.step=i%16;
            m.tracks[0].slot=m.tracks[0].next=(i/2)%8;
            m.field=i%FIELDS;
            m.cursor=(15-i%16);
            current(&m)->live=(Patch){i%8,i%3,i%16,15-i%16,i%8,0,0,0};
            current(&m)->note[m.cursor]=i%13;
            ui_draw(&m,HP,8,0);
            check_refresh(&m,HP,8);
        }
    }
    test_midi_scene_display();
    test_motion_display();
    test_scene_list();
    for (int model=4;model<=5;++model) {
        m=(Machine){.column5=model==5,.model=model,.playing=1,.track=5,.step=7,.muted=0x44};
        machine_init(&m);
        m.fx=(Effects){3,5,3,5,0,0x36,{4,3,2,4,6,8,3,4}};
        assert(!stage_input(&m,1ull<<LISTEN) && m.fx_page);
        ui_draw(&m,HP,8,0);
        check_refresh(&m,HP,8);
        if (model==5) save("build/fx.rgb565");
        pixel_writes=0;
        ++m.step;
        ui_draw(&m,HP,8,0);
        assert(pixel_writes==616);
        for (unsigned k=0;k<8;++k) {
            m.fx.enabled^=1u<<k;
            m.fx.send[k]=k+1;
            m.fx.drive=m.fx.comp=k+1;
            m.fx.feedback=k;
            m.fx.steps=1+k%4;
            m.track=k;
            m.fx.bypass=k&1;
            ui_draw(&m,HP,8,0);
            check_refresh(&m,HP,8);
        }
        assert(!stage_input(&m,1ull<<BACK) && !m.fx_page);
        ui_draw(&m,HP,8,0);
        check_refresh(&m,HP,8);
        if (model==5) {
            // The FX origin also opens the FX editor while stopped.
            Machine fs={0}; machine_init(&fs); fs.model=5; fs.column5=1;
            fs.fx=(Effects){3,5,3,5,0,0x36,{4,3,2,4,6,8,3,4}};
            assert(!panel_key(&fs,1ull<<LIST_KEY,0) && fs.fx_page);
            ui_draw(&fs,HP,8,0);
            check_refresh(&fs,HP,8);
            save("build/fx-stop.rgb565");
        }
    }
    for (int model=4;model<=5;++model) {
        m=(Machine){.column5=model==5,.model=model};
        machine_init(&m);
        for (int i=0;i<16;i+=3) current(&m)->note[i]=4;
        instrument_key(&m,1ull<<MUTE_TRACK,1);
        instrument_key(&m,1ull<<W,1);
        ui_draw(&m,OFF,0,0);
        save("build/bit-live.rgb565");
        instrument_key(&m,1ull<<MUTE_TRACK,1);
        m.play.op=3;
        instrument_key(&m,1ull<<C,1);
        ui_draw(&m,OFF,0,0);
        save("build/ghost.rgb565");
        instrument_key(&m,1ull<<MUTE_TRACK,1);
        for (int i=0;i<16;++i) instrument_touch(&m,16*i,((i*3)&15)*16,1);
        ui_draw(&m,OFF,0,0);
        save("build/dual.rgb565");
        instrument_key(&m,1ull<<BACK,1);
        edit(&m,1u<<V);
        instrument_key(&m,1ull<<MUTE_TRACK,0);
        instrument_touch(&m,162,80,1);
        ui_draw(&m,HP,8,0);
        save("build/touch.rgb565");
        for (int i=0;i<MODES;++i) {
            m.play.mode=i;
            instrument_touch(&m,255,255,1);
            ui_draw(&m,HP,8,0);
            instrument_touch(&m,0,0,1);
            ui_draw(&m,HP,8,0);
        }
        instrument_key(&m,1ull<<MUTE_TRACK,0);
        instrument_key(&m,1ull<<R,0);
        ui_draw(&m,HP,8,0);
        save("build/alter.rgb565");
        m.device.unit=1;
        ui_draw(&m,HP,8,0);
        save("build/unit-one.rgb565");
        m.device.unit=0;
        m.play.page=TEST_VIEW;
        touch.keys=1ull<<Q;
        for (unsigned i=1;i<=6;++i) {
            touch.phase=i%6;
            ui_draw(&m,OFF,0,0);
        }
        save("build/keytest.rgb565");
    }
    m.play.page=m.playing=0;
    monitor.page=1;
    monitor.choice=PERF_BENCH;
    ui_draw(&m,OFF,8,0);
    save("build/perf-ready.rgb565");
    perf_begin(5,PERF_BENCH);
    for (unsigned i=0;i<38000;++i) {
        perf_tick(2902*i,390+(i*11%7+i%17+i%379)*3,8);
        if (i%20==0) perf_draw();
        if (i%4==0) perf_scan(4030,i%3200==0?7372:0);
    }
    monitor.usb=2;
    report.uptime=report.elapsed+12000000;
    perf_tick(2902*38000,2163,8);
    ui_draw(&m,HP,0,0);
    save("build/perf.rgb565");
    perf_finish(STOPPED);
    monitor.usb=0;
    ui_draw(&m,OFF,0,0);
    assert(pixels[438][544]!=pixels[438][818]); // ENT / SAVE cap is present.
    save("build/perf-result.rgb565");
    for (unsigned i=0;i<=USB_FAILED;++i) {
        monitor.message=i;
        ui_draw(&m,OFF,0,0);
    }
    for (unsigned i=0;i<PERF_MODES;++i) {
        perf_begin(4,i);
        ui_draw(&m,HP,8,0);
        perf_finish(DONE);
    }
    test_shared_header();
    puts("UI bounds, shared header, preview isolation and dirty flag OK");
}
