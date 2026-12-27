// Jetson-side conversion of a user's saved bank. Reuse the actual bank
// validator, song progression and MIDI sender. No physical media access.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "storage.h"
#include "midi.h"

int sd_ready(void) { return 0; }
int sd_read(uint32_t n,Sector *s) { (void)n; (void)s; return 0; }
int sd_write(uint32_t n,const Sector *s) { (void)n; (void)s; return 0; }

enum { STEP=441, PPQN=STEP*4 };
static Machine machine;
static Sector data[BANK_SECTORS];
static unsigned last;

static void be(FILE *out,unsigned n,unsigned bytes) {
    while (bytes) fputc((n>>(8*--bytes))&255,out);
}
static void delta(FILE *out,unsigned at) {
    unsigned n=at-last;
    last=at;
    for (unsigned i=21;i;i-=7) if (n>>i) fputc(128|((n>>i)&127),out);
    fputc(n&127,out);
}
static void drain(FILE *out,unsigned at) {
    MidiOut *q=&machine.tx;
    while (q->count) {
        unsigned word=q->packet[q->rd];
        q->rd=(q->rd+1)%EVENTS;
        --q->count;
        delta(out,at);
        fputc((word>>8)&255,out);
        fputc((word>>16)&127,out);
        if ((word&15)!=12) fputc(word>>24,out);
    }
}

static int write_smf(FILE *out,unsigned bars) {
    Machine *m=&machine;
    fwrite("MThd",1,4,out);
    be(out,6,4); be(out,0,2); be(out,1,2); be(out,PPQN,2);
    fwrite("MTrk",1,4,out); be(out,0,4);
    fwrite("\0\xff\x51\x03",1,4,out);
    be(out,(60000000u+m->bpm/2)/m->bpm,3);
    m->song.loop=m->routing.clock=0;
    m->ports=MIDI_TX;
    // One MIDI tick equals 1500 sequencer units. Run the silent transport
    // at ten exact frames per tick after writing the actual tempo above.
    // Drain strikes at the start, releases at the end of the interval.
    m->bpm=150;
    edit(m,1u<<V);
    for (unsigned i=0;i<bars*16*STEP;++i) {
        if (!m->playing) return 0;
        render(m,0,1);
        drain(out,i);
        render(m,0,9);
        drain(out,i+1);
    }
    delta(out,bars*16*STEP);
    fwrite("\xff\x2f\0",1,3,out);
    long end=ftell(out);
    if (end<22 || m->tx.overflow || fseek(out,18,SEEK_SET)) return 0;
    be(out,end-22,4);
    return !ferror(out);
}

int main(int argc,char **argv) {
    unsigned pattern_bars=0,external=0;
    for (int i=3;i<argc;++i) {
        if (!strcmp(argv[i],"--external-only") && !external) external=1;
        else if (!strcmp(argv[i],"--bars") && !pattern_bars && i+1<argc) {
            char *end;
            long n=strtol(argv[++i],&end,10);
            if (n<1 || n>1024 || *end) goto usage;
            pattern_bars=(unsigned)n;
        } else goto usage;
    }
    if (argc<3) {
usage:
        fprintf(stderr,"Usage: %s BINAR-Y.BIN output.mid [--external-only] [--bars 1..1024]\n",argv[0]);
        return 2;
    }
    FILE *in=fopen(argv[1],"rb");
    if (!in) { perror(argv[1]); return 1; }
    int valid=fread(data,sizeof data,1,in)==1 && fgetc(in)==EOF && !ferror(in);
    fclose(in);
    Machine *m=&machine;
    machine_init(m);
    if (!valid || bank_restore(m,data,data+BANK_SIDE)<0) {
        fputs("Invalid or unsupported BINAR-Y.BIN\n",stderr);
        return 1;
    }
    if (m->storage==SD_RECOVER) fputs("RECOVER: using the only valid copy\n",stderr);
    if (m->song.mode && pattern_bars) {
        fputs("--bars applies to PATTERN only\n",stderr);
        return 2;
    }
    unsigned bars=pattern_bars?pattern_bars:!m->song.mode;
    if (m->song.mode)
        for (unsigned i=0;i<m->song.length;++i) bars+=m->song.row[i].bars;
    if (!bars) { fputs("Empty song order\n",stderr); return 1; }
    // INT tracks export their local pitches and dynamics, with no external
    // patch numbers, controllers or transposition. BOTH is exported once.
    if (!external) for (unsigned t=0;t<TRACKS;++t) if (m->routing.route[t]==LOCAL) {
        m->routing.route[t]=EXTERNAL;
        for (unsigned i=0;i<SLOTS;++i) {
            Motion *v=&m->bank[t][i].motion;
            v->cc[0]=v->cc[1]=v->program=v->transpose=0;
        }
    }
    FILE *out=fopen(argv[2],"wbx");
    if (!out) { perror(argv[2]); return 1; }
    int ok=write_smf(out,bars);
    if (fclose(out) || !ok) {
        remove(argv[2]);
        fputs("MIDI export failed\n",stderr);
        return 1;
    }
    printf("%s: %u bars, %u BPM, SMF 0\n",argv[2],bars,m->bpm);
    return 0;
}
