// The drum engine owns each strike's excitation and tail. Pitch, CRUSH,
// mixer gain and the gate remain shared with the oscillator engines.
static inline __attribute__((always_inline))
int drum_point(Voice *v,unsigned tone,int drive,uint32_t d,unsigned tick,unsigned *level) {
    int x;
    switch (tone) {
    case DEEP: {
        // The pitch dive, the body and the beater decay independently.
        // C3 settles at 49 Hz. The floor keeps the lowest notes audible.
        if (v->sweep==65536) v->low=32768;
        uint32_t floor=(d>>2)+(d>>3);
        if (floor<6622612u) floor=6622612u; // 34 Hz at 22.05 kHz
        v->phase+=floor+(d>>14)*v->sweep;
        v->mod+=12*d;
        int hit=(triangle(v->mod)*(int)v->sweep)>>16;
        v->sweep-=(v->sweep+63)>>6;
        int body=round_wave(v->phase);
        body+=((round_wave(2*v->phase)*body)>>15);
        unsigned fall=10+(v->color>>2);
        v->low-=(v->low+((1u<<fall)-1))>>fall;
        // HIT raises the beater's harmonics while the low body stays clean.
        int beater=limit((hit*(5+drive))>>4,640);
        x=((body*v->low)>>15)+beater;
        break;
    }
    case KICK: {
        // A beater mode at 7.5x dies in the first few milliseconds.
        // Keep the pitched shell and its original tail at the same level.
        unsigned rate=d-(d>>3)+((d>>13)*v->sweep);
        v->phase+=rate;
        v->mod+=7*d+(d>>1);
        int hit=(triangle(v->mod)*(int)v->sweep)>>16;
        int bite=hit*(drive+2);
        v->sweep-=(v->sweep+63)>>6;
        x=round_wave(v->phase+(uint32_t)bite*16384u);
        x+=bite>>5;
        x+=((x>0?1024:-1024)*v->color)>>3;
        x+=triangle(2*v->phase+0x40000000u)>>2;
        *level=32768-(tick>>5);
        break;
    }
    case SNAR: {
        // Two non-harmonic shell modes underneath band-limited snare wires.
        v->phase+=3*d+(d>>17)*v->sweep;
        v->mod+=5*d+(d>>3);
        int noise=white(v);
        v->low+=(noise-v->low)>>1;
        v->feedback+=(v->low-v->feedback)>>3;
        int snap=((v->low-v->feedback)*(int)v->sweep)>>15;
        v->sweep-=(v->sweep+511)>>9;
        x=(round_wave(v->phase)>>1)+(triangle(v->mod)>>2)+snap*2;
        *level=(600000-tick)>>4;
        break;
    }
    case CLAP: {
        // Three noise attacks 256 samples apart, then a diffuse tail.
        v->phase+=d*4;
        int n=white(v);
        x=(n-v->feedback)+((v->phase>>31)?320:-320);
        v->feedback=n;
        if (v->mod<512) *level=32768-((v->mod++&255)<<7);
        else {
            *level=v->sweep>>1;
            v->sweep-=(v->sweep+511)>>9;
        }
        break;
    }
    default: {
        // High-passed noise plus inharmonic pulse edges.
        v->phase+=23*d;
        v->mod+=17*d+(d>>1);
        int n=white(v);
        // Cross two additional pulse edges into the differentiator.
        unsigned edge=(v->phase*3u)^(v->mod*5u);
        int metal=(v->phase^v->mod)>>31?704:-704;
        metal+=(edge>>31)?320:-320;
        x=((n-v->feedback)>>1)+metal+(((n-metal)*v->color)>>4);
        v->feedback=n;
        *level=v->sweep>>1;
        v->sweep-=(v->sweep+255)>>8;
        break;
    }
    }
    return x;
}
