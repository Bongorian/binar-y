#pragma once
// Low byte is the mute row. High byte is the next-bar A/B row.
static const uint8_t pad_id[16]={Q,W,E,R,KEY_T,Y,T_OR_U,I,A,KEY_S,D,KEY_F,G,H,J,F_OR_K};
static const uint8_t scene_id[8]={SH5_SCENES};
static inline unsigned scene_mask(uint64_t bits) {
    unsigned mask=0;
    for (unsigned i=0;i<8;i++) if (bits&(1ull<<scene_id[i])) mask|=1u<<i;
    return mask;
}
typedef struct {
    unsigned last, previous, held, blocked, total, chords, largest, ambiguous;
    unsigned max_us, first[16], hits[16], sampled[16], last_edge, last_us;
} PadScan;

// Fast LIVE edges are invisible to the editor debounce state. Require
// two consecutive releases before the editor can claim the same switch.
typedef struct { uint64_t mask,previous; } StageHold;
static inline uint64_t editor_keys(StageHold *h,uint64_t raw_keys) {
    h->mask&=raw_keys|h->previous;
    h->previous=raw_keys;
    return raw_keys&~h->mask;
}

static uint64_t pad_bits(unsigned mask) {
    uint64_t bits=0;
    for (int i=0; i<16; ++i) if (mask&(1u<<i)) bits|=1ull<<pad_id[i];
    return bits;
}
static unsigned pad_mask(uint64_t bits) {
    unsigned mask=0;
    for (int i=0; i<16; ++i) if (bits&(1ull<<pad_id[i])) mask|=1u<<i;
    return mask;
}
// A floating fourth corner cannot be distinguished from a real press.
// Block only the rectangle until release, not unrelated pads.
static uint64_t rectangles(const uint8_t *r) {
    uint8_t bad[7]={0};
    unsigned stuck=r[0]&r[1]&r[2]&r[3]&r[4]&r[6];
    for (int i=0;i<7;i++) for (int j=0;j<i;j++) {
        unsigned shared=r[i]&r[j]&0xdf&~stuck;
        if (shared&(shared-1)) { bad[i]|=shared; bad[j]|=shared; }
    }
    return keys(5,bad);
}
static unsigned pad_sample(PadScan *s,unsigned mask,unsigned bad,unsigned now) {
    if (bad) ++s->ambiguous;
    s->blocked=(s->blocked|bad)&mask;
    unsigned rising=mask & ~s->previous;
    unsigned down=mask & s->previous & ~s->held & ~s->blocked;
    // A single noisy release cannot re-arm a held key.
    s->held=(s->held&(mask|s->previous))|down;
    s->previous=mask;
    if (rising|down) for (int i=0;i<16;i++) {
        if (rising&(1u<<i)) { s->first[i]=now; ++s->sampled[i]; }
        if (down&(1u<<i)) {
            unsigned delay=now-s->first[i];
            if (delay>s->max_us) s->max_us=delay;
            ++s->hits[i];
            ++s->total;
        }
    }
    if (down) {
        unsigned n=0;
        for (unsigned v=s->held&mask;v;v&=v-1) ++n;
        if (n>1) ++s->chords;
        if (n>s->largest) s->largest=n;
        s->last_edge=down;
        s->last_us=now;
    }
    return down;
}

// Keep complete debounced transitions (including releases) during LCD work.
// The sequencer handles live chords immediately. Never dispatch page changes
// recursively from a draw callback.
typedef struct {
    uint64_t sample, accepted, keys[16];
    unsigned head, length, drops, events;
} PaintKeys;
static inline void paint_sample(PaintKeys *p,uint64_t k) {
    if (p->sample!=k) { p->sample=k; return; }
    if (p->accepted==k) return;
    if (p->length==16) { ++p->drops; return; }
    p->accepted=k;
    p->keys[(p->head+p->length++)&15]=k;
    ++p->events;
}
static inline uint64_t paint_pop(PaintKeys *p) {
    uint64_t k=p->keys[p->head];
    p->head=(p->head+1)&15;
    --p->length;
    return k;
}
