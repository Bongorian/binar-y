// Host-only comparison of one held test tone through the firmware mixer.
// The two passes use identical pitch, articulation and playback gain.
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "machine.h"

enum { FRAMES=88200, GAP=11025 };
static int16_t samples[2*FRAMES+GAP];

static void probe(int mod,int16_t *out) {
    Machine m={0};
    machine_init(&m);
    Pattern *p=current(&m);
    p->live=(Patch){FOLD,0,9,1,0,0,0,0};
    p->note[0]=1;
    p->motion=(Motion){.filter=mod,.heat=8,.rate=3};
    for (int i=0;i<16;++i) {
        if (i) p->motion.time[i]=TIE<<5;
        p->motion.mod[0][i]=49;
        p->motion.mod[1][i]=105;
        p->motion.mod[2][i]=65;
    }
    edit(&m,1u<<V);
    int remain=FRAMES;
    while (remain) {
        uint32_t buf[128];
        int n=remain>128?128:remain;
        render(&m,buf,n);
        for (int j=0;j<n;++j) {
            int x=(int16_t)buf[j];
            assert(x>=-256 && x<=256);
            *out++=x*32;
        }
        remain-=n;
    }
}

static void little(unsigned n,unsigned count) {
    while (count--) {
        putchar(n&255);
        n>>=8;
    }
}

int main(void) {
    int16_t *wet=samples+FRAMES+GAP;
    probe(0,samples);
    probe(1,wet);
    unsigned different=0;
    for (int i=0;i<FRAMES;++i) different+=samples[i]!=wet[i];
    assert(different>FRAMES/2 && !samples[FRAMES-1] && !wet[FRAMES-1]);
    fputs("RIFF",stdout);
    little(36+sizeof samples,4);
    fputs("WAVEfmt ",stdout);
    little(16,4);
    little(1,2);
    little(1,2);
    little(44100,4);
    little(88200,4);
    little(2,2);
    little(16,2);
    fputs("data",stdout);
    little(sizeof samples,4);
    for (int i=0;i<2*FRAMES+GAP;++i) little((uint16_t)samples[i],2);
    return ferror(stdout);
}
