#include "machine.h"

int16_t pcm_data[PCM_COUNT][PCM_POINTS];
uint32_t pcm_length[PCM_COUNT];
int kit_error;

// Integer DDS. Unsigned phase and phase modulation wrap by design.
// All signed shifts to the right are arithmetic on our GCC targets.
static int triangle(uint32_t phase) {
    int t=phase>>19;
    return (t<4096?t:8191-t)-2048;
}

// Parabolic approximation of a sine, peak 2048.
static int round_wave(uint32_t phase) {
    int t=triangle(phase+0x40000000u);
    return (t*(4096-(t<0?-t:t)))>>11;
}

static int limit(int x, int max) {
    return x>max?max:x< -max?-max:x;
}

void voice_reset(Voice *v) {
    v->color=v->backwards=v->shape=0;
    v->phase=v->mod=v->left=v->tail_note=v->pos=0;
    v->dc=v->held=v->feedback=v->low=0;
    v->noise=0x91c4571u;
    v->sweep=65536;
    v->pitch=v->glide=v->divider=v->ramp=0;
    v->delta=v->lp=v->bp=v->freq=0;
}

// note 1..12, tick 0..599999. Returned amplitude never exceeds 1024.
// A fresh voice also drives the on-screen preview without advancing playback.
static uint32_t increment(unsigned note,unsigned octave) {
    static const uint32_t inc[]={0,25480119,26995246,28600467,30301139,32102938,
        34011878,36034330,38177043,40447168,42852281,45400411,48100060};
    return (inc[note]*2u)>>(2-octave);
}

static int white(Voice *v) {
    uint32_t n=v->noise;
    n^=n<<13; n^=n>>17; n^=n<<5;
    v->noise=n;
    return (int)(n>>20)-2048;
}

// FORMAT 15 patch DECAY: exponential fall across the gate, indexed by
// gate progress in sixteenths. Returns a 0..256 multiplier.
static unsigned decay_scale(unsigned decay,unsigned tick,unsigned total) {
    static const uint16_t fall[15][17]={
        {256,249,242,235,229,222,216,210,204,199,193,188,183,178,173,168,163},
        {256,242,229,216,204,193,183,173,163,154,146,138,130,123,116,110,104},
        {256,235,216,199,183,168,154,142,130,120,110,101,93,85,79,72,66},
        {256,229,204,183,163,146,130,116,104,93,83,74,66,59,53,47,42},
        {256,222,193,168,146,127,110,96,83,72,63,55,47,41,36,31,27},
        {256,216,183,154,130,110,93,79,66,56,47,40,34,29,24,20,17},
        {256,210,173,142,116,96,79,65,53,44,36,29,24,20,16,13,11},
        {256,204,163,130,104,83,66,53,42,34,27,22,17,14,11,9,7},
        {256,199,154,120,93,72,56,44,34,26,20,16,12,10,7,6,4},
        {256,193,146,110,83,63,47,36,27,20,15,12,9,7,5,4,3},
        {256,188,138,101,74,55,40,29,22,16,12,9,6,5,3,2,2},
        {256,183,130,93,66,47,34,24,17,12,9,6,4,3,2,2,1},
        {256,178,123,85,59,41,29,20,14,10,7,5,3,2,2,1,1},
        {256,173,116,79,53,36,24,16,11,7,5,3,2,2,1,1,0},
        {256,168,110,72,47,31,20,13,9,6,4,2,2,1,1,0,0},
    };
    unsigned progress=total?((uint64_t)tick<<4)/total:16;
    if (progress>16) progress=16;
    return fall[decay-1][progress];
}

static inline int table_point(Voice *v,uint32_t d) {
    static const int8_t sine[WAVE_POINTS]={
        0,25,49,71,90,106,117,125,127,125,117,106,90,71,49,25,
        0,-25,-49,-71,-90,-106,-117,-125,-127,-125,-117,-106,-90,-71,-49,-25};
    const int8_t *tab=v->wave?v->wave:sine;
    v->phase+=d;
    unsigned i=v->phase>>27,f=(v->phase>>11)&0xffff;
    int a=tab[i],b=tab[(i+1)&(WAVE_POINTS-1)];
    return (a+(((b-a)*(int)f)>>16))*16;
}

#include "drums.inc"

static inline int logic_point(Voice *v,uint32_t d) {
    // Two taps of a single phase register create the upper harmonics.
    // The triangle underneath keeps the note centred as COLOR changes.
    v->phase+=d;
    uint32_t edges=v->phase^(v->phase<<(3+(v->color>>2)));
    int grit=(int)(edges>>21)-1024;
    return (triangle(v->phase)*3>>2)+((grit*(6+(v->color>>1)))>>4);
}

static inline unsigned attack_curve(unsigned shape,unsigned tick) {
    unsigned rate=16-(shape>>4);
    if (tick>262144) return 32768;
    unsigned attack=(tick*rate*rate)>>3;
    return attack<32768?attack:32768;
}

static inline int wavefold(int x,unsigned depth) {
    // Fold an amplified copy and blend it with the centre waveform.
    int folded=triangle((uint32_t)(x*(12+(int)depth*4))*65536u+0x40000000u);
    return x+((folded-x)*(int)depth>>4);
}

// The engine supplies an unscaled point and an optional native envelope.
// CRUSH, DC rejection and gate shaping are common to all generated tones.
static inline __attribute__((always_inline))
int source_point(Voice *v,unsigned tone,int drive,uint32_t d,unsigned tick,unsigned *level) {
    int x;
    switch (tone) {
    case VOW: {
        // Sweep two phase-locked formants against the stable carrier.
        v->phase+=d;
        v->sweep-=(v->sweep+511)>>9;
        unsigned ratio=2+(v->sweep>>14)+(drive>>2);
        int a=triangle(v->phase*ratio),b=round_wave(v->phase*(ratio+3));
        x=(round_wave(v->phase)>>1)+((a+b)>>1);
        break;
    }
    case BELL: {
        v->phase+=d;
        v->mod+=d*3+(d>>1)+(d>>5);
        int hit=(round_wave(v->mod)*(int)v->sweep)>>16;
        v->sweep-=(v->sweep+511)>>9;
        x=round_wave(v->phase+(uint32_t)(hit*(drive+1))*32768u);
        *level=(600000-tick)>>4;
        break;
    }
    case RAZR:
        v->phase+=d;
        v->mod+=d+(d>>8)*(1+drive);
        x=((int)((v->phase^(v->mod*3u))>>20)-2048)+(triangle(v->phase)>>1);
        break;
    case PING:
        v->phase+=d+(d>>15)*v->sweep;
        v->mod+=d*2+(d>>4);
        v->sweep-=(v->sweep+255)>>8;
        x=round_wave(v->phase)+(triangle(v->mod)>>1);
        *level=8192+(v->sweep>>1);
        break;
    case WTAB:
        x=table_point(v,d);
        break;
    case BEND: {
        // Fast exponential pitch dive. Shift before multiplying to keep 32 bits.
        uint32_t bend=(d>>16)*v->sweep;
        v->phase+=d+6*bend;
        v->sweep-=(v->sweep+127)>>7;
        x=round_wave(v->phase);
        x=(x*(600000-(int)tick))>>19;
        break;
    }
    case FOLD: {
        // A short burst of FM crosses the fold before the sustained core.
        v->phase+=d;
        v->mod+=3*d+(d>>1)+(d>>7);
        int mod=triangle(v->mod)+(v->feedback>>2);
        int index=2+drive+(int)(v->sweep>>13);
        v->sweep-=(v->sweep+255)>>8;
        int carrier=triangle(v->phase+(uint32_t)(mod*index)*65536u);
        v->feedback=carrier;
        int folded=triangle((uint32_t)(carrier*(2+drive))*262144u+0x40000000u);
        x=folded-(folded>>2)+(round_wave(v->phase)>>2);
        break;
    }
    case RUST: {
        // XOR two pulses, blend short deterministic noise into the attack.
        v->phase+=d;
        v->mod+=7*d+(d>>2);
        int noise=white(v);
        int metal=((v->phase^v->mod)>>31)?768:-768;
        int env=(600000-(int)tick)>>8;
        x=(((noise+metal)*env)>>11)*env>>11;
        break;
    }
    case SUB: {
        // Depth blends a clean fundamental and sub-octaves. Drive works
        // primarily on the folded attack, in parallel with that clean body.
        v->phase+=d;
        v->mod+=d>>1;
        int centre=round_wave(v->phase);
        x=centre+((v->mod>>31)?512:-512);
        x+=triangle(2*v->phase+0x40000000u)>>2;
        if (v->color) {
            v->pos+=d>>2;
            int low=(3*round_wave(v->mod)+round_wave(v->pos))>>2;
            int strike=v->sweep>>13;
            int modulation=triangle(3*v->phase)*(2+drive+strike);
            v->sweep-=(v->sweep+127)>>7;
            int upper=triangle(v->phase+(uint32_t)modulation*65536u);
            int fold=triangle((uint32_t)(upper*(2+(drive>>2)))*262144u+0x40000000u);
            int deep=((low*5+centre*3)>>3)+((fold*(4+drive+strike))>>6);
            x+=((deep-x)*(v->color+1))>>4;
        }
        break;
    }
    case SYNC: {
        // Sweep the slave ratio and reset it at each master wrap.
        v->phase+=d;
        uint32_t ratio=2+(v->sweep>>13);
        v->mod=v->phase<d?0:v->mod+d*ratio;
        v->sweep-=(v->sweep+511)>>9;
        x=(int)(v->mod>>20)-2048;
        break;
    }
    case WIRE: {
        // Two inharmonic modes. Feedback fades with the initial strike.
        v->phase+=d;
        v->mod+=5*d+(d>>1)+(d>>3);
        int index=v->color+((drive*(int)v->sweep)>>16);
        int overtone=triangle(v->mod+(uint32_t)(v->feedback*index)*8192u);
        v->sweep-=(v->sweep+511)>>9;
        x=(triangle(v->phase)*overtone)>>11;
        v->feedback=x;
        x+=round_wave(v->phase+v->mod)>>2;
        x=(x*(600000-(int)tick))>>19;
        break;
    }
    case BITE: {
        // A moving pulse pair tears against the slightly detuned octave.
        v->phase+=d;
        v->mod+=2*d+(d>>7);
        v->sweep-=(v->sweep+511)>>9;
        int width=32768-((int)v->sweep*(8+drive)>>6);
        x=(int)(v->phase>>21)-1024;
        x+=(int)(v->mod>>16)<width?640:-640;
        x+=triangle(v->phase+0x80000000u)>>1;
        x+=((v->phase^v->mod)>>31)?320:-320;
        break;
    }
    case KICK: case SNAR: case CLAP: case HAT: case DEEP:
        x=drum_point(v,tone,drive,d,tick,level);
        break;
    case GRIT:
        x=logic_point(v,d);
        break;
    case ACID: {
        // Swept state-variable low pass. Bound both states for live edits.
        v->phase+=d;
        v->mod+=d+(d>>7);
        int f=14+((int)v->sweep*(21+drive)>>14);
        v->sweep-=(v->sweep+511)>>9;
        v->low=limit(v->low+((f*v->feedback)>>8),8192);
        int saw=(int)(v->phase>>20)-2048;
        int pulse=(v->mod>>31)?512:-512;
        int high=saw+pulse-v->low-((v->feedback*(40-v->color-drive))>>7);
        v->feedback=limit(v->feedback+((f*high)>>8),8192);
        x=v->low+(v->feedback>>2);
        break;
    }
    case REES: {
        // Symmetric detuning leaves a stable centre oscillator even at
        // the deepest cancellation of the outer saws.
        v->phase+=d;
        v->mod+=(d>>10)*(3+drive+v->color);
        int pair=(int)((v->phase+v->mod)>>21)+(int)((v->phase-v->mod)>>21)-2048;
        x=pair-(pair>>2)+(round_wave(v->phase+0x80000000u)>>1);
        x+=triangle(v->phase*2u+v->mod)>>2;
        break;
    }
    case PLUK: {
        // Phase modulation dies away faster than the fundamental.
        v->phase+=d;
        v->mod+=3*d;
        int pm=triangle(v->mod)*(int)v->sweep;
        x=round_wave(v->phase+((uint32_t)pm<<3));
        v->sweep-=(v->sweep+255)>>8;
        *level=(600000-tick)>>4;
        break;
    }
    case ZAP:
        // Descending saw through a bipolar fold, octave-spanning sweep.
        v->phase+=(d>>1)+(d>>12)*v->sweep;
        v->sweep-=(v->sweep+255)>>8;
        x=triangle(v->phase*2u) + ((int)(v->phase>>21)-1024);
        *level=(600000-tick)>>4;
        break;
    default: {
        // Phase-distorted tri core, flanked by opposite saw detunes.
        v->phase+=d;
        v->mod+=(d>>10)*(drive+3);
        int bend=triangle(2*v->phase+v->mod)*(drive+2);
        unsigned centre=v->phase+(uint32_t)bend*8192u;
        int pair=(int)((centre+v->mod)>>20)+(int)((centre-v->mod)>>20)-4096;
        x=(pair>>2)+triangle(centre+0x80000000u);
        break;
    }
    }
    return x;
}

static inline __attribute__((always_inline))
int point(Voice *v,unsigned tone,int drive,unsigned crush,uint32_t d,unsigned tick,unsigned remaining) {
    unsigned level=32768;
    int x=source_point(v,tone,drive,d,tick,&level);
    // Symmetric saturation, then sample-and-hold with reduced resolution.
    int bass=is_kick(tone) || tone==SUB || tone==REES || tone==BITE || tone==GRIT;
    if (tone==SUB && v->color) {
        int mag=(((x<0?-x:x)*(4+(drive>>2)))>>2);
        if (mag>1280) mag=1280+((mag-1280)*3>>3);
        x=x<0?-mag:mag;
        x=limit(x,2047);
    } else if (tone==DEEP) x=limit(x,2047);
    else x=limit((x*(4+(bass?drive>>1:drive*2)))>>2,2047);
    unsigned fold=v->shape&15;
    if (fold) x=wavefold(x,fold);
    if (!v->left || v->left>crush) {
        unsigned shift=crush>>1;
        int mask=(1<<shift)-1;
        int mag=(x<0?-x:x)&~mask;
        v->held=x<0?-mag:mag;
        v->left=crush;
    } else --v->left;
    // Leaky DC estimate with fractional state, followed by a finite gate.
    unsigned shift=bass?9:8;
    v->dc+=v->held-(v->dc>>shift);
    x=limit(v->held-(v->dc>>shift),2048);
    unsigned attack=v->shape>>4?attack_curve(v->shape,tick):
        is_drum(tone)?tick*8:tone==SUB && v->color?tick*4:tick;
    // Preserve short ratchet attacks even at the minimum gate. The
    // instrument's own decay and pitch sweep keep their original speed.
    attack<<=v->ramp;
    unsigned env=attack<32768?attack:32768;
    if (level<env) env=level;
    unsigned release=(remaining>>1)<<v->ramp;
    if (release<env) env=release;
    // Patch DECAY (FORMAT 15): an exponential fall across the gate itself.
    // decay 0 keeps the legacy absolute-tick curves above untouched.
    if (v->decay) env=(env*decay_scale(v->decay,tick,tick+remaining))>>8;
    return (x*(int)env)>>16;
}

// Sample transport uses Q16.16 source positions. C3 plays at unity.
// Only 8 fractional bits are needed to keep interpolation in signed 32 bits.
static unsigned pcm_rate(unsigned note,unsigned octave) {
    static const unsigned rate[]={0,65536,69433,73562,77936,82570,87480,92682,
                                  98193,104032,110218,116772,123715};
    return (rate[note]<<octave)>>1;
}

static inline __attribute__((always_inline))
int pcm_point(Voice *v,Patch p,unsigned rate,unsigned tick,unsigned end) {
    unsigned slot=p.tone-TONES,idx=v->pos>>16,len=pcm_length[slot];
    if (idx>=len) return 0;
    if (!v->left || v->left>p.crush) {
        const int16_t *data=pcm_data[slot];
        unsigned at=v->backwards?len-idx-1:idx;
        int a=data[at],b=idx+1<len?data[v->backwards?at-1:at+1]:0;
        int x=a+(((b-a)*(int)((v->pos>>8)&255))>>8);
        v->held=limit((x*(4+p.drive))>>7,1024);
        if (p.shape&15) v->held=wavefold(v->held*2,p.shape&15)>>1;
        v->left=p.crush;
    } else --v->left;
    v->pos+=rate;
    int x=v->held;
    if (len-idx<32) x=(x*(int)(len-idx))>>5;
    unsigned fade=14-v->ramp;
    if (end-tick<(1u<<fade)) x=(x*(int)(end-tick))>>fade;
    if (p.shape>>4) x=(x*(int)attack_curve(p.shape,tick))>>15;
    if (v->decay && end!=UINT32_MAX) x=(x*(int)decay_scale(v->decay,tick,end))>>8;
    return x;
}

int synth(Voice *v,const Patch *p,unsigned note,unsigned tick) {
    v->decay=p->decay;
    v->shape=p->shape;
    if (!v->color) v->color=p->color;
    unsigned end=75000u*gate_units(*p);
    if (tick>=end && (!is_pcm(p->tone) || p->gate)) return 0;
    if (is_pcm(p->tone))
        return pcm_point(v,*p,pcm_rate(note,p->octave),tick,p->gate?end:UINT32_MAX);
    return point(v,p->tone,p->drive,p->crush,increment(note,p->octave),tick,end-tick);
}

// A slide only divides at the junction. Linear DDS / PCM-rate increments
// converge from the actual pitch, including an interrupted previous glide.
static unsigned pitch_for(Patch p,unsigned note) {
    return !is_pcm(p.tone)?increment(note,p.octave):pcm_rate(note,p.octave);
}

void slide_voice(Voice *v,Patch p,unsigned note,unsigned frames) {
    unsigned target=pitch_for(p,note);
    if (!v->pitch || !frames) { v->glide=0; return; }
    v->delta=((int)target-(int)v->pitch)/(int)frames;
    v->glide=frames;
}

// One to 64 cycles per bar. Evaluate only once per 16 synthesis points.
// The high word implements Q16 phase without divide or a phase accumulator
// in RAM. Sample & hold is deterministic even after rests and mute changes.
static int cutoff(const Motion *a,unsigned i,unsigned clock) {
    unsigned phase=(unsigned)(((uint64_t)clock*26594386u)>>32)<<a->rate;
    int x=(phase>>8)&255;
    switch (a->wave) {
    case 0: x=(x<128?x:255-x)*2-127; break;
    case 1: x-=128; break;
    case 2: x=x<128?127:-128; break;
    default: x=(int)(((phase>>16)*2654435761u+0x317b9a51u)>>24)-128; break;
    }
    int f=mod_value(a,CUTOFF,i)+((x*mod_value(a,DEPTH,i))>>7);
    f=f<0?0:f>127?127:f;
    return 4+((3*f*f)>>8);
}

// Saturating state-variable filter after the voice, before level and send.
// Both states have explicit headroom. Maximum coefficient 193/256, damping
// 8..256/256. HEAT overdrives the integrators, then folds the output.
static inline __attribute__((always_inline))
int filtered(Voice *v,const Motion *a,unsigned i,unsigned clock,int damp,int x) {
    if (!v->divider) {
        int f=cutoff(a,i,clock);
        v->freq=v->freq?(3*v->freq+f+2)>>2:f;
        v->divider=16;
    }
    --v->divider;
    int f=v->freq;
    v->lp=limit(v->lp+((v->bp*f)>>8),4096);
    int hp=((x*(8+a->heat))>>3)-v->lp-((v->bp*damp)>>8);
    v->bp=limit(v->bp+((hp*f)>>8),4096);
    x=a->filter==1?v->lp:a->filter==2?v->bp:hp;
    if (a->heat) {
        int folded=(int)(((unsigned)x+1024)&4095);
        folded=(folded<2048?folded:4095-folded)-1024;
        x+=((folded-x)*a->heat)>>4;
    }
    return limit(x,1024);
}

static int damping(const Motion *a,unsigned i) {
    return 256-((mod_value(a,RESONANCE,i)*250)>>7);
}

int filter_point(Voice *v,const Motion *a,unsigned i,unsigned clock,int x) {
    return filtered(v,a,i,clock,damping(a,i),x);
}

#if defined(__arm__) && defined(__GNUC__) && !defined(__clang__)
#define HOT_LOOP __attribute__((optimize("O3")))
#else
#define HOT_LOOP
#endif

// Keep the normal strike path small. Timing offsets have already been
// applied, so no per-sample test for modulation, linking or glide is needed.
static HOT_LOOP void dry_span(Voice *v,Patch p,unsigned tick,unsigned end,unsigned stride,
                              int *sum,unsigned n,uint8_t *gain,int target,int *send,unsigned amount) {
    int g=*gain;
    unsigned rate=v->pitch;
    if (is_pcm(p.tone)) {
        for (unsigned j=0;j<n && tick<end;++j,tick+=stride) {
            if (g!=target) g+=g<target?1:-1;
            if (!g || (v->pos>>16)>=pcm_length[p.tone-TONES]) break;
            int sample=pcm_point(v,p,rate,tick,end)*g;
            sum[j]+=sample;
            if (amount) send[j]+=sample*(int)amount;
        }
    } else {
        for (unsigned j=0;j<n && tick<end;++j,tick+=stride) {
            if (g!=target) g+=g<target?1:-1;
            if (!g) break;
            int sample=point(v,p.tone,p.drive,p.crush,rate,tick<600000?tick:600000,end-tick)*g;
            sum[j]+=sample;
            if (amount) send[j]+=sample*(int)amount;
        }
    }
    *gain=g;
}

// Separate the stateful oscillator from filtering and mixing. On ARM926
// each inner loop then needs fewer live registers and fewer stack spills.
static HOT_LOOP unsigned raw_span(Voice *v,Patch p,int *raw,unsigned n,unsigned tick,
                                  unsigned end,unsigned stride,unsigned pitch,unsigned age) {
    unsigned j=0,rate=v->pitch,glide=v->glide;
    for (;j<n && tick<end;++j,tick+=stride) {
        if (glide) {
            rate+=v->delta;
            if (!--glide) rate=pitch;
        }
        if (is_pcm(p.tone)) {
            if ((v->pos>>16)>=pcm_length[p.tone-TONES]) break;
            raw[j]=pcm_point(v,p,rate,tick,end);
        } else {
            unsigned elapsed=age+tick;
            raw[j]=point(v,p.tone,p.drive,p.crush,rate,elapsed<600000?elapsed:600000,end-tick);
        }
    }
    v->pitch=rate;
    v->glide=glide;
    return j;
}

HOT_LOOP void add_voice(Machine *m,unsigned track,Patch p,unsigned note,unsigned tick,
               int *sum,unsigned n,int target,int *send,unsigned amount) {
    const Playhead *h=&m->head[track];
    const Motion *a=&sounding(m,track)->motion;
    // One contiguous load/store per span. On target the DMA render stack
    // is in OCRAM, so oscillator and filter updates stay off the LCD bus.
    Voice local=m->voice[track];
    Voice *v=&local;
    v->decay=p.decay;
    v->shape=p.shape;
    if (voice_engine(p.tone)==ENGINE_WAVETABLE) v->wave=m->waves[p.color&(WAVES-1)];
    unsigned stride=2*m->bpm,clock=m->step*STEP_TICKS+h->origin+tick;
    unsigned end=h->gate_unit*gate_units(p);
    if (end>h->duration) end=h->duration;
    if (h->hold || (is_pcm(p.tone) && !p.gate)) end=UINT32_MAX;
    unsigned pitch=pitch_for(p,note);
    if (!v->glide) v->pitch=pitch;
    if (!a->filter && !h->age && !h->hold && !v->glide) {
        dry_span(v,p,tick,end,stride,sum,n,&m->gain[track],target,send,amount);
        m->voice[track]=local;
        return;
    }
    int raw[64],g=m->gain[track];
    int fade_out=!target && n>=(unsigned)g;
    if (fade_out) n=g?g-1:0;
    unsigned count=raw_span(v,p,raw,n,tick,end,stride,pitch,h->age);
    unsigned i=h->index;
    int damp=damping(a,i);
    for (unsigned j=0;j<count;++j,clock+=stride) {
        if (g!=target) g+=g<target?1:-1;
        int sample=raw[j];
        if (a->filter) sample=filtered(v,a,i,clock,damp,sample);
        sample*=g;
        sum[j]+=sample;
        if (amount) send[j]+=sample*(int)amount;
    }
    m->gain[track]=fade_out?0:g;
    m->voice[track]=local;
}

// Original mono one-shots generated once at boot, then played through
// exactly the same interpolator, gate and reverse paths as user samples.
int kit_factory;
const char *const factory_sample[PCM_COUNT]={"SUB KIK","SNARE","CLAP","METAL","PUNCH","ACID","PULSE","REESE"};
void factory_kit(void) {
    static const struct { Patch p; uint16_t frames; uint8_t note; } shots[PCM_COUNT]={
        {{DEEP,1,3,0,0,0,13,0},7424,1}, {{SNAR,1,4,0,0,0,0,0},4352,4},
        {{CLAP,1,5,0,0,0,0,0},4608,3},  {{HAT,2,4,0,0,1,2,0},1536,7},
        {{KICK,0,6,0,0,6,2,0},4864,5},  {{ACID,1,7,0,0,3,12,0},6144,1},
        {{BITE,0,5,0,0,4,5,0},5632,1},  {{REES,0,5,0,0,2,9,0},6144,1},
    };
    for (unsigned i=0;i<PCM_COUNT;i++) {
        Voice v;
        voice_reset(&v);
        unsigned n=shots[i].frames,stride=599999/n;
        for (unsigned j=0;j<n;j++) {
            int x=synth(&v,&shots[i].p,shots[i].note,j*stride)*24;
            if (n-j<256) x=(x*(int)(n-j))>>8;
            pcm_data[i][j]=x;
        }
        pcm_length[i]=n;
    }
    kit_factory=1;
}

// The sequencer reads only pcm_data. Transform on preview/commit while stopped,
// keeping the IRQ-free render loop independent of the editor and its options.
#ifdef __arm__
#define SAMPLE_RAM __attribute__((section(".samples"),aligned(32)))
#else
#define SAMPLE_RAM
#endif
int16_t source_pcm[PCM_COUNT][PCM_POINTS] SAMPLE_RAM;
int16_t mic_pcm[PCM_COUNT][PCM_POINTS] SAMPLE_RAM;
int16_t take_pcm[PCM_POINTS] SAMPLE_RAM;
uint32_t source_length[PCM_COUNT];
unsigned mic_slots;
char mic_name[PCM_COUNT][9];
void source_init(void) {
    mic_slots=0;
    __builtin_memset(mic_name,0,sizeof mic_name);
    for (unsigned i=0;i<PCM_COUNT;i++) {
        source_length[i]=pcm_length[i];
        __builtin_memcpy(source_pcm[i],pcm_data[i],pcm_length[i]*2);
    }
}
unsigned sample_point(const SampleCut *p,unsigned i) {
    return (p->points[(i&31)>>1]>>((i&1)*4))&15;
}
const int16_t *sample_source(unsigned slot,const SampleCut *cut,int take,unsigned *length) {
    if (take) { *length=PCM_POINTS; return take_pcm; }
    if (cut->flags&MIC_CUT) {
        *length=mic_slots&(1u<<slot)?PCM_POINTS:0;
        return mic_pcm[slot];
    }
    *length=source_length[slot];
    return source_pcm[slot];
}
unsigned cut_length(const SampleEditor *s) {
    if (s->draft.flags&DRAW_CUT) return PCM_POINTS;
    unsigned length;
    sample_source(s->slot,&s->draft,s->take,&length);
    return length;
}
void sample_render(unsigned i,const SampleCut *p,int take) {
    unsigned size;
    const int16_t *src=sample_source(i,p,take,&size);
    int draw=p->flags&DRAW_CUT;
    if (draw) size=PCM_POINTS;
    unsigned end=p->end && p->end<size?p->end:size;
    unsigned n=end>p->start?end-p->start:0;
    unsigned a=p->attack*32,b=p->release*32;
    unsigned ga=a?32768/a:0,gb=b?32768/b:0;
    unsigned gain=p->gain?p->gain:100;
    int sum=0;
    if (draw) for (unsigned j=0;j<32;j++) sum+=sample_point(p,j);
    // One 32-point period at C3, DC removed. Playback follows the normal
    // sample pitch and gate paths, including reverse and step locks.
    for (unsigned j=0;j<n;j++) {
#ifdef __arm__
        extern void service(void);
        if (!(j&255)) service();
#endif
        unsigned k=p->start+((p->flags&REVERSE_CUT)?n-1-j:j);
        int x=draw?((int)sample_point(p,(k*25480119u)>>27)*32-sum)*64:src[k];
        if (j<a) x=x*(int)(ga*j)>>15;
        if (n-1-j<b) x=x*(int)(gb*(n-1-j))>>15;
        x=x*(int)gain/100;
        pcm_data[i][j]=x>32767?32767:x< -32768?-32768:x;
    }
    pcm_length[i]=n;
}
