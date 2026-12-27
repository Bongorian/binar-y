#pragma once
#include <stdint.h>

#define SH5_SCENES Z,X,C,V,KEY_B,N,B_OR_M,FLIP
enum key { Z, X, C, V, D, G, H, N, P, Q, W, A, E, R, J, L, I, Y, LEFT, RIGHT, UP, ENTER, SYMBOL, SHIFT, BACK, FLIP, LISTEN, PREV_TRACK, NEXT_TRACK, MUTE_TRACK, T_OR_U, S_OR_O, F_OR_K, B_OR_M, SPACE_OR_DOWN, ERASE, TEMPO_DEC, TEMPO_INC, HOME_KEY, LIST_KEY, TOOLS_KEY, UNUSED56, EIWA, KEY_T, KEY_F, KEY_B, SPACE5, KEY_S, MINUS5, KEY_COUNT, VOL_DOWN, VOL_UP };
enum tone { RASP, BEND, FOLD, RUST, SUB, SYNC, WIRE, BITE,
            KICK, SNAR, CLAP, HAT, ACID, REES, PLUK, ZAP, TONES };
enum { PCM_COUNT=8, PCM_POINTS=32768 };
extern int16_t pcm_data[PCM_COUNT][PCM_POINTS];
extern uint32_t pcm_length[PCM_COUNT];
extern int kit_error;
enum { EXTRA=TONES+PCM_COUNT, VOW=EXTRA, BELL, RAZR, PING, WTAB, DEEP, GRIT, MODELS };
_Static_assert(MODELS<=32,"five-bit tone IDs in the UI caches");
enum { WAVES=8, WAVE_POINTS=32, WAVE_X=44, WAVE_DX=24, WAVE_Y=218 };
enum VoiceEngine { ENGINE_OSCILLATOR, ENGINE_SAMPLE, ENGINE_WAVETABLE, ENGINE_DRUM, ENGINE_LOGIC };
static inline int is_drum(unsigned tone) { return tone==DEEP || (tone>=KICK && tone<=HAT); }
static inline enum VoiceEngine voice_engine(unsigned tone) {
    if (tone==WTAB) return ENGINE_WAVETABLE;
    if (is_drum(tone)) return ENGINE_DRUM;
    if (tone==GRIT) return ENGINE_LOGIC;
    return tone>=TONES && tone<EXTRA?ENGINE_SAMPLE:ENGINE_OSCILLATOR;
}
static inline int is_pcm(unsigned tone) { return tone>=TONES && tone<EXTRA; }
static inline int is_kick(unsigned tone) { return tone==KICK || tone==DEEP; }
static inline unsigned max_crush(unsigned tone) { return tone<TONES || tone>=DEEP?15:is_pcm(tone)?7:3; }
void factory_kit(void);
extern int kit_factory;
extern const char *const factory_sample[PCM_COUNT];
typedef struct {
    uint8_t tone, octave, drive, crush, gate; // gate 0 is full length, 1..7 are eighths
    uint8_t decay, color;
    uint8_t shape; // high nibble attack, low nibble wavefold; zero uses the native curve
} Patch;
static inline unsigned patch_controls(Patch p) {
    return p.octave|(p.drive<<2)|(p.crush<<6)|(p.gate<<10);
}
static inline unsigned patch_code(Patch p) { return patch_controls(p)|(p.tone<<13); }
static inline uint64_t patch_id(Patch p) {
    return patch_code(p)|((uint32_t)p.decay<<18)|((uint32_t)p.color<<22)|((uint64_t)p.shape<<26);
}
typedef struct {
    uint32_t phase, mod, noise, sweep;
    int32_t dc, held, feedback, low;
    uint32_t pos, pitch, glide;
    int32_t delta;
    int32_t lp, bp, freq;
    uint8_t divider, ramp, backwards, color;
    uint8_t decay, shape;
    const int8_t *wave; // WAVE model table, latched at trigger (NULL = sine)
    Patch tail;
    uint8_t left, tail_note, tail_slot, tail_velocity;
} Voice;
enum { TRACKS=8, SLOTS=8, SCENES=8, SONG_ROWS=64, MAX_BARS=16 };
typedef struct { uint8_t pair, sides; } Part;
typedef struct {
    Part part[TRACKS];
    int8_t shift[MAX_BARS];
    uint8_t bars, silent, scene; // 0 = track parts, 1..8 = linked scene
} Entry;
static inline Part part_for(unsigned slot) {
    return (Part){slot>>1,(slot&1)?255:0};
}
static inline unsigned side_at(const Entry *e,unsigned t,unsigned bar) {
    Part p=e->part[t];
    return 2*p.pair+((p.sides>>(bar&7))&1);
}
static inline unsigned gate_units(Patch p) { return p.gate?p.gate:8; }
enum field { MODEL, OCTAVE, GATE, DRIVE, CRUSH, VDECAY, VCOLOR, VTYPE, VCUT, VRES, LEVEL, VATTACK, VFOLD, FIELDS };
enum { VOICE_SIDE=427, VOICE_X=24, VOICE_W=381, VOICE_COL=199, VOICE_Y=213, VOICE_DY=37,
       VOICE_ROW_W=177, VOICE_SLIDER_X=8, VOICE_SLIDER_W=161,
       VOICE_PLOT_TOP=122, VOICE_PLOT_END=179, VOICE_MIC_X=435, VOICE_MIC_W=105 };
static inline unsigned voice_row(unsigned engine,unsigned col,unsigned row) {
    static const uint8_t fields[]={VCOLOR,VATTACK,VFOLD};
    if (engine && col) return row<sizeof fields?fields[row]:FIELDS;
    return OCTAVE+5*col+row;
}
enum { TONE_CURRENT, TONE_MAIN, TONE_STEP };
enum { TONE_SYNTH=1, TONE_EXTRA, TONE_FACTORY };
enum { TONE_TAB_X=24, TONE_TAB_Y=76, TONE_TAB_DX=132, TONE_TAB_H=30,
       VOICE_PRESET_X=102, VOICE_PRESET_W=96 };
enum { GRID_TONE_X=55, GRID_TONE_W=143, GRID_LOCK_X=61, GRID_LOCK_W=27, GRID_LOCK_Y=3, GRID_LOCK_H=22 };
typedef struct {
    Entry row[SONG_ROWS];
    uint8_t length, loop, mode, pos, pass, ended;
} Song;
enum storage_state { RAM_ONLY, SD_OK, SD_RECOVER, SD_FAILED, SD_SAVED, SD_BUSY };
enum { PREP=2 }; // studio=0 live, 1 sounding pattern, 2 opposite pattern
enum notice { NORMAL, STOP_FIRST, MUTE_FIRST, COPY_FULL, COPY_OK, SONG_FULL, SONG_EMPTY, NO_CLIP, UNDONE, REDONE, NO_UNDO, AUDITION, NEED_HP, SIDE_BUSY, NO_SCENES, EMPTY_SCENE, UNLINK_FIRST, UNLINKED, NO_SAMPLE, NEED_MIDI, NEED_INPUT, NEED_ENDS, WAIT_BAR, NO_WAVE_SLOT };
// Zero means inherit for velocity, unset for CC numbers, CC values and
// program. MIDI 0..127 is stored as 1..128 so an explicit zero survives.
enum { VELOCITY, AUTO_A, AUTO_B, NUMBER_A, NUMBER_B, PROGRAM, TRANSPOSE, MOTION_FIELDS };
enum { MOTION_MIDI, MOTION_MOD, MOTION_GROOVE, MOTION_TRIG, MOTION_TABS };
enum { CHANCE, CONDITION, RATCHET, LENGTH, PULSES, SEED, TRIG_FIELDS };
enum { ALWAYS, FIRST, LATER, PREV, ELSE, PERIODIC, CONDITIONS=40, MAX_HITS=8 };
// All zeroes mean 16 cells, 16 pulses/bar, 100 percent, always, one hit.
typedef struct { uint8_t skip, condition, extra; } Trigger;
typedef struct {
    uint8_t length, pulses, seed;
    Trigger step[16];
} Rhythm;
static inline unsigned steps_in(unsigned value) { return value?value:16; }
// Periodic codes in display order 1/2, 2/2, 1/3, ... 8/8.
static inline unsigned period_of(unsigned code,unsigned *phase) {
    unsigned n=2;
    code-=PERIODIC;
    while (code>=n) { code-=n; ++n; }
    *phase=code;
    return n;
}
enum { CUTOFF, RESONANCE, DEPTH, FILTER, WAVE, RATE, HEAT };
enum { NUDGE, TIE, SLIDE, SWING, GLIDE, GROOVE_FIELDS };
enum { STEP_TICKS=661500, MICRO=13500, MAX_SHIFT=12, MAX_SWING=16 };
typedef struct {
    uint8_t lane[3][16], cc[2], program;
    int8_t transpose;
    uint8_t mod[3][16], time[16]; // signed five-bit offset and two-bit link
    uint8_t filter, wave, rate, heat, swing, glide;
    Rhythm rhythm;
    uint8_t dual[16], send[16];
} Motion;
static inline int nudge(unsigned code) { return (int)((code&31)^16)-16; }
static inline unsigned step_link(const Motion *v,unsigned i) { return v->time[i]>>5; }
static inline int offset_at(const Motion *v,unsigned i) {
    int shift=nudge(v->time[i])+((i&1)?v->swing:0);
    return !i && shift<0?0:shift;
}
static inline int mod_value(const Motion *v,unsigned row,unsigned i) {
    unsigned value=v->mod[row][i];
    return value?(int)value-1:row==CUTOFF?80:row==RESONANCE?32:0;
}
// origin and due are relative to the master sixteenth. Local cell and
// cycle counters run independently. Index 16 is silence before a late onset.
typedef struct {
    int origin, due;
    unsigned age, duration, spacing, gate_unit, cycle;
    uint8_t index, source, pitch, accent, link, hold;
    uint8_t variant, blend, slot, length, pulses, pulse, part, hits, spare, allowed, previous, next;
} Playhead;
typedef struct {
    uint8_t note[16];
    Patch live, stored[16];
    uint16_t locks;
    Motion motion;
} Pattern;

typedef struct {
    uint8_t slot, next, level, reverse_next;
} Track;
typedef struct {
    Pattern bank[SLOTS]; // An edit only writes the selected track's patterns.
    Song song;
    Track tracks[TRACKS];
    uint8_t track, cursor, bpm;
} Snapshot;
typedef struct {
    Patch patch;
    uint8_t valid, note, locked, dual, lane[3], mod[3], time;
    Trigger trigger;
    uint8_t send;
} Clip;
// One post-fader send per track. The switch and remembered amount are
// independent so a live punch always returns to the previous setting.
typedef struct {
    uint8_t steps, feedback, drive, comp, bypass, enabled, send[TRACKS];
} Effects;

typedef struct {
    uint8_t slot[TRACKS], muted;
    Effects fx;
} Scene;
typedef struct {
    Scene bank[SCENES], capture;
    Effects song_fx;
    uint8_t manual;
    // Zero = no selection, otherwise 1..8. Only the bank and used mask persist.
    uint8_t used, armed, pending, current, song_mutes, stored, empty;
} Scenes;
enum { DELAY_SIZE=32768 };
typedef struct {
    unsigned write, valid, left, distance, old, fade, tempo;
    int mix, drive, envelope, reduction, target;
    int bass_body, bass_dc;
    unsigned divider;
} FxState;

enum { LOCAL, EXTERNAL, LAYER, MIDI_TX=1, MIDI_RX=2, EVENTS=64 };
typedef struct {
    uint8_t route[TRACKS], channel[TRACKS], clock;
} Routing;
// USB-MIDI packets are queued in render order. No USB access from the mixer.
typedef struct {
    uint32_t packet[EVENTS], preview;
    uint8_t rd, count, running, pulse, overflow;
    uint8_t key[TRACKS], program[16];
} MidiOut;

typedef struct {
        uint8_t page, mode, hold, active, x, y, focus, op, seed, audition, all, pad, finger;
        uint16_t mask;
        Pattern draft;
} Surface;

// 24 bytes per PCM slot. Range is half open. end=0 means source end.
typedef struct {
    uint16_t start,end;
    uint8_t attack,release,gain,flags;
    uint8_t points[16];
} SampleCut;
enum { REVERSE_CUT=1, DRAW_CUT=2, HAS_POINTS=4, MIC_CUT=8 };
enum { CUT_START, CUT_END, CUT_IN, CUT_OUT, CUT_GAIN, CUT_REVERSE, CUT_DRAW, CUT_FIELDS };
enum { CUT_IDLE, CUT_RECORD=2, CUT_FAIL, CUT_TAKEN, CUT_EMPTY, CUT_MUTE, CUT_HP, CUT_SILENT,
       CUT_SAVE, CUT_SAVED, CUT_SD_ERROR, CUT_SD_MISSING, CUT_INDEX, CUT_NAME, CUT_CONFIRM };
enum { TAKE_SLOTS=24 };
typedef struct { char name[9]; uint8_t ready; } NamedTake;
extern NamedTake named_takes[TAKE_SLOTS];
extern char mic_name[PCM_COUNT][9];
enum { SAMPLE_REC_X=27, SAMPLE_REC_Y=76, SAMPLE_REC_W=126, SAMPLE_REC_H=32,
       SAMPLE_SRC_X=168, SAMPLE_SRC_W=152,
       SAMPLE_REV_X=436, SAMPLE_REV_W=170, SAMPLE_DRAW_X=634, SAMPLE_DRAW_W=185,
       SAMPLE_SAVE_X=676, SAMPLE_SAVE_Y=411 };
typedef struct {
    SampleCut draft;
    unsigned slot,open,field,message,take,last,drag,revision;
    uint8_t archive,typed;
    char name[9];
} SampleEditor;
extern uint32_t source_length[PCM_COUNT];
extern int16_t source_pcm[PCM_COUNT][PCM_POINTS],mic_pcm[PCM_COUNT][PCM_POINTS],take_pcm[PCM_POINTS];
extern unsigned mic_slots;
void source_init(void);
const int16_t *sample_source(unsigned slot,const SampleCut *cut,int take,unsigned *length);
int sample_can_save(const SampleEditor *s);
void sample_accept_take(SampleEditor *s);
void sample_name_ready(SampleEditor *s);
void sample_render(unsigned i,const SampleCut *p,int take);
unsigned sample_point(const SampleCut *p,unsigned i);
unsigned cut_length(const SampleEditor *s);
enum { BEAT_X=238, BEAT_Y=101, BEAT_DX=37, BEAT_DY=40 };
enum { PARTS_VIEW=1, DRAW_VIEW, TAKE_VIEW, BEAT_VIEW };
enum { PEN_NOTE, PEN_GATE, PEN_FILTER, PEN_MOD, PEN_CHANCE, PEN_REPEAT, PEN_SEND, PEN_COUNT };
typedef struct {
    uint8_t page, linked, bar, lane, drag, old, previous, error;
    uint8_t fine, anchor, detail; uint16_t anchor_y;
    uint8_t armed, count, full, skip, beat, add, last, saved, confirm;
    struct { uint8_t scene,bars; } run[SONG_ROWS];
} Workflow;
typedef struct {
    Effects fx;
    uint8_t fx_page, midi;
    Track tracks[TRACKS];
    uint8_t track, muted, cursor, step, playing, bpm;
    uint8_t changed, storage, notice, model;
    uint32_t tick;
    Song song;
    uint8_t studio, sound_page, field, bits, bit;
    uint8_t wave_page, wave_pos, wave_no; // WAVE editor: open, cursor, bank slot
    struct { uint8_t field,track,slot,step,dirty; } voice_drag;
    uint8_t engine_panel;
    uint8_t wave_drag;
    int8_t waves[WAVES][WAVE_POINTS]; // user wavetable bank (FORMAT 16 page)
    uint8_t scene_pick, tone_pick, home, column5;
    Scenes scenes;
    Routing routing;
    uint8_t ports, route_page, motion_page, lane, learn, motion_tab, tone_choice, tone_target;
    uint8_t tone_track,tone_slot,tone_step;
    Pattern bank[TRACKS][SLOTS];
    Voice voice[TRACKS];
    Playhead head[TRACKS];
    unsigned edge, strikes, movement;
    uint8_t gain[TRACKS], odd;
    int16_t previous, held;
    Clip clip;
    Patch audition;
    uint8_t audition_note, history, monitor_key, monitor_channel, monitor_velocity;
    uint32_t audition_tick;
    MidiOut tx;
    Snapshot undo;
    FxState bus;
    int16_t delay[DELAY_SIZE];
    unsigned voices;
    Surface play;
    struct { uint16_t xy[6]; uint8_t unit, calibrated; } device;
    SampleCut cuts[PCM_COUNT];
    SampleEditor sampler;
    uint8_t diag_exit;
    Workflow flow;
} Machine;

enum { TAP_OUT=4 };
// The header output cluster (BPM divider at x=696, readout ending at
// x=830) is a touch target on instrument pages that accept touch.
// See header_cluster in ui.c.
enum { HEADER_FX_X=311, HEADER_FX_W=92, HEADER_FX_Y=20, HEADER_FX_H=28 };
static inline int header_fx_hit(unsigned x,unsigned y) {
    return x>=HEADER_FX_X && x<HEADER_FX_X+HEADER_FX_W && y>=HEADER_FX_Y && y<HEADER_FX_Y+HEADER_FX_H;
}
static inline int header_out_hit(unsigned x,unsigned y) {
    return x>=700 && y<62 ? TAP_OUT : 0;
}
// SHIFT macro chords (tempo, undo) are recognised on the HELD key mask,
// never on the edge mask: a natural chord press edges SHIFT first and
// the second key a moment later, so the edge mask never holds both
// bits at once. main.c tests the held mask with this predicate and
// hands the whole chord to panel_key.
static inline int macro_chord(uint64_t held) {
    uint64_t shift=1ull<<SHIFT;
    return held==(shift|(1ull<<UP)) || held==(shift|(1ull<<SPACE_OR_DOWN)) ||
        held==(shift|(1ull<<G)) || held==(shift|(1ull<<H)) ||
        held==(shift|(1ull<<BACK));
}
static inline int grid_touchable(const Machine *m) {
    return m->column5 && (m->playing?m->studio==1:!m->song.mode && !m->studio) && !m->home &&
        !m->play.page && !m->sound_page && !m->motion_page && !m->route_page && !m->fx_page &&
        !m->tone_pick && !m->scene_pick && !m->sampler.open && !m->flow.page;
}
unsigned flow_refs(const Machine *,unsigned,unsigned);
unsigned pen_read(const Machine *,unsigned);
int flow_touch(Machine *,unsigned,unsigned,int);
static inline int song_shift(const Machine *m) {
    const Song *s=&m->song;
    if (m->flow.beat && m->flow.linked) return s->row[s->pos].shift[m->flow.bar];
    return s->mode && s->pos<s->length && s->pass<MAX_BARS?s->row[s->pos].shift[s->pass]:0;
}
static inline unsigned shifted(const Machine *m,Patch *p,unsigned n) {
    int d=song_shift(m);
    if (!d || !n) return n;
    int pitch=(int)n-1+12*p->octave+d;
    pitch=pitch<0?0:pitch>35?35:pitch;
    p->octave=pitch/12;
    return 1+pitch%12;
}
enum { TRACK_VIEW, TOUCH_VIEW, ALTER_VIEW, BIT_VIEW, GHOST_VIEW, DUAL_VIEW, TEST_VIEW };
enum { MORPH, FILTER_PAD, DAMAGE, ECHO_PAD, REPEAT_PAD, GATE_PAD, DRONE, SPACE_PAD, DUAL_PAD, MODES };
typedef struct {
    unsigned rawx,rawy,x,y,down,phase,error,bridged;
    uint16_t xy[6];
    uint64_t keys;
} Touch;
extern Touch touch;
int instrument_key(Machine *m,uint64_t down,int off);
void instrument_release(Machine *m,uint64_t held);
int instrument_touch(Machine *m,unsigned x,unsigned y,int down);
void instrument_audio(Machine *m,uint32_t *data,unsigned n);
void instrument_reset(Machine *m);
int touch_poll(Machine *m,unsigned now);
int stage_touch(Machine *m,unsigned x,unsigned y,int edge);
unsigned panel_origin(const Machine *m,uint64_t key);
static inline unsigned tone_cell(unsigned bank,unsigned side,unsigned row) {
    if (bank==1) return side*8+row;
    if (row<4) return TONES+4*side+row;
    if (row<6) return EXTRA+2*side+row-4;
    if (row==6) return side?DEEP:WTAB;
    return GRIT; // right column only
}
static inline unsigned tone_rows(unsigned bank,unsigned side) { return 8-(bank==2 && !side); }
typedef struct {
    unsigned hits[8], applied, last, flips, flip_mask, touches, tap, bars, bad;
} LiveLog;
extern LiveLog live_log;
static inline Pattern *sounding(Machine *m,unsigned t) {
    unsigned v=m->head[t].variant;
    return v==2?&m->play.draft:&m->bank[t][m->tracks[t].slot^v];
}

static inline Pattern *current(Machine *m) {
    return &m->bank[m->track][m->tracks[m->track].slot];
}

static inline Patch *patch_at(Pattern *pat, unsigned i) {
    return (pat->locks & (1u<<i)) ? &pat->stored[i] : &pat->live;
}

static inline unsigned row_slot(const Machine *m,const Entry *e,unsigned t,unsigned bar) {
    return e->scene?m->scenes.bank[e->scene-1].slot[t]:side_at(e,t,bar);
}

static inline unsigned row_cuts(const Machine *m) {
    return m->song.mode && !m->scenes.current ? m->song.row[m->song.pos].silent : 0;
}
static inline const Scene *queued_scene(const Machine *m) {
    return m->scenes.pending?&m->scenes.bank[m->scenes.pending-1]:0;
}
const char *scene_label(const Machine *m,unsigned i);
unsigned song_next(const Machine *m,unsigned t);
unsigned next_row(const Song *s);
void render(Machine *m,uint32_t *out,unsigned count);
int occupied(const Pattern *pat);
void learn_cc(Machine *m,unsigned number);
void monitor_note(Machine *m,unsigned channel,unsigned key,unsigned velocity);
int model_from_fdt(const uint8_t *dt, unsigned available);
uint64_t panel_key(Machine *m,uint64_t key,int off);
uint64_t keys(int model, const uint8_t raw[7]);
const char *pad_labels(const Machine *m,int flip);
void sample_open(Machine *m,unsigned slot);
void sample_use_archive(Machine *m,unsigned slot);
void sample_key(Machine *m,uint64_t key,int off);
int sample_touch(Machine *m,unsigned x,unsigned y,int edge);
unsigned stage_input(Machine *m,uint64_t down);
void machine_init(Machine *m);
void wave_defaults(Machine *m);
void edit(Machine *m, unsigned pressed);
uint32_t frame(Machine *m);
void voice_reset(Voice *v);
int synth(Voice *v, const Patch *p, unsigned note, unsigned tick);
void slide_voice(Voice *v,Patch p,unsigned note,unsigned frames);
int filter_point(Voice *v,const Motion *motion,unsigned i,unsigned clock,int x);
void add_voice(Machine *m,unsigned track,Patch p,unsigned note,unsigned tick,
               int *sum,unsigned n,int target,int *send,unsigned amount);

// Stopped-only library. The sequencer snapshot never copies this structure.
enum { FILES_VIEW=1, PATCH_VIEW, FACTORY_VIEW, DEMO_VIEW, SAMPLES_VIEW, LIB_TABS=5,
       FACTORY_COUNT=31, USER_PRESETS=16, DEMO_COUNT=8, DEMO_FIRST=9, LIB_FILES=DEMO_FIRST+DEMO_COUNT };
enum { LIB_X=24, LIB_W=379, LIB_TAB_Y=76, LIB_TAB_H=28, LIB_TAB_DX=71,
       LIB_LIST_Y=116, LIB_ROW_H=36, LIB_CANCEL_X=240, LIB_CANCEL_W=130,
       LIB_NEW_X=649, LIB_NEW_Y=417, HOME_NEW_X=453, HOME_NEW_Y=242, NEW_SONG_W=172 };
enum { LIB_BROWSE, LIB_NAME, LIB_LOAD, LIB_NEW, LIB_REPLACE, LIB_CHOOSE_PC };
enum { LIB_IDLE, LIB_SCAN, LIB_READ, LIB_WRITE, LIB_CLEAR, LIB_SCAN_TAKES, LIB_USE_TAKE };
enum { LIB_OK, LIB_SAVED, LIB_EMPTY, LIB_ERROR, LIB_NOSD, LIB_LOCKED, LIB_PCM, LIB_TAKES_MISSING, LIB_MIC_MISSING, LIB_WAVE_FULL };
typedef struct {
    char name[9];
    Patch patch;
    uint8_t filter, cutoff, resonance;
    int8_t wave[WAVE_POINTS];
} Preset;
typedef struct {
    char name[9];
    uint8_t bpm,rows,scenes,ready;
    uint16_t bars;
} SongFile;
typedef struct {
    uint8_t page,index,mode,action,message,typed,patch_ready;
    char text[9];
    SongFile file[LIB_FILES]; // 0..7 writable, 8 reserved for patches, then read-only demos
    uint8_t quick, home_new, pc_slot;
    Preset user[USER_PRESETS];
} Library;
extern Library library;
extern const uint8_t library_tabs[LIB_TABS];
extern const Preset factory_preset[FACTORY_COUNT];
const int8_t *preset_wave(const Preset *p,int factory);
int factory_match(Patch patch);
static inline unsigned library_count(unsigned page) {
    return page==FACTORY_VIEW?FACTORY_COUNT:page==PATCH_VIEW?USER_PRESETS:
        page==SAMPLES_VIEW?TAKE_SLOTS:page==DEMO_VIEW?DEMO_COUNT:8;
}
void library_new_from_home(void);
void library_key(Machine *m,uint64_t key);
int library_touch(Machine *m,unsigned x,unsigned y,int edge);
