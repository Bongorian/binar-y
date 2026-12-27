// BINAR-Y.BIN: two generations, four checksummed sectors per track. Never create,
// resize or allocate a file on the device. FAT and directory are read-only.
#include "storage.h"
#include <stddef.h>

static uint16_t get16(const uint8_t *p) { return p[0]|(p[1]<<8); }
static uint32_t get32(const uint8_t *p) { return get16(p)|((uint32_t)get16(p+2)<<16); }
static void put16(uint8_t *p,unsigned v) { p[0]=v; p[1]=v>>8; }
static void put32(uint8_t *p,unsigned v) { put16(p,v); put16(p+2,v>>16); }
static int same(const void *a,const void *b,unsigned n) {
    const uint8_t *x=a,*y=b;
    while (n--) if (*x++!=*y++) return 0;
    return 1;
}

static uint32_t crc_update(uint32_t crc,const uint8_t *p,unsigned n) {
    for (unsigned i=0;i<n;++i) {
        crc^=p[i];
        for (unsigned k=0;k<8;++k) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return crc;
}

static uint32_t crc32(const uint8_t *p,unsigned n) {
    return ~crc_update(0xffffffffu,p,n);
}

static uint32_t checksum(const uint8_t *p) { return crc32(p,508); }

static int title_valid(const uint8_t *s) {
    for (int i=0;i<8;i++) {
        int c=s[i];
        if (c && c!=' ' && c!='-' && (c<'A'||c>'Z') && (c<'0'||c>'9')) return 0;
    }
    return 1;
}

static Patch unpack(unsigned bits) {
    if ((bits&0x18003)==0x18003) {
        unsigned idx=(bits>>2)&15;
        // idx 15 is invalid: report octave 3 so valid() rejects the page.
        if (idx>14) return (Patch){MODELS,3,0,0,0,0,0};
        return (Patch){EXTRA+idx/3,idx%3,(bits>>6)&15,(bits>>10)&3,(bits>>12)&7,0,0};
    }
    if ((bits&3)==3)
        return (Patch){TONES+((bits>>12)&7),bits>>15,(bits>>2)&15,(bits>>6)&7,(bits>>9)&7,0,0};
    return (Patch){bits>>13,bits&3,(bits>>2)&15,(bits>>6)&15,(bits>>10)&7,0,0};
}

enum { FORMAT=16, UNLOCKED=0x1ffff, PAGES=BANK_SECTORS, HEADER=16, STRIDE=44, ORDER=HEADER+STRIDE*SLOTS };
enum { SCENE=ORDER+2+2*SONG_ROWS };
_Static_assert(SCENE+10==508 && SCENES==TRACKS,"one scene per sector");
_Static_assert(SCENES==8 && SLOTS==8,"one nibble per scene and track");

// Store bit 16 separately and reserve the invalid all-ones code for
// unlocked steps. Every track including its entire song still fits a sector.
_Static_assert(TONES==16,"four model bits");
static unsigned main_code(const uint8_t *b,unsigned i) {
    return get16(b+HEADER+STRIDE*i)|(((b[3]>>i)&1u)<<16);
}

static unsigned step_code(const uint8_t *r,unsigned j) {
    return get16(r+12+2*j)|(((get16(r+2)>>j)&1u)<<16);
}

static unsigned read_note(const uint8_t *r,unsigned j) {
    return (r[4+j/2]>>((j&1)*4))&15;
}
// Two bytes per shared bus. The track send switch is independent of
// the remembered amount (1..8), so every nibble is a valid setting.
static void pack_bus(uint8_t *p,const Effects *fx) {
    p[0]=fx->steps|(fx->feedback<<3)|(fx->bypass<<7);
    p[1]=fx->drive|(fx->comp<<4);
}
static int valid_bus(const uint8_t *p) {
    return (p[0]&7)>=1 && (p[0]&7)<=4 && !(p[0]&64) &&
           (p[1]&15)<=8 && (p[1]>>4)<=8;
}
static void unpack_bus(Effects *fx,const uint8_t *p) {
    fx->steps=p[0]&7;
    fx->feedback=(p[0]>>3)&7;
    fx->bypass=p[0]>>7;
    fx->drive=p[1]&15;
    fx->comp=p[1]>>4;
}
static unsigned send_code(const Effects *fx,unsigned t) {
    return (fx->send[t]-1)|(((fx->enabled>>t)&1)<<3);
}
static void read_send(Effects *fx,unsigned t,unsigned code) {
    fx->send[t]=1+(code&7);
    fx->enabled=(fx->enabled&~(1u<<t))|(((code>>3)&1)<<t);
}

enum { AUTOMATION=offsetof(Motion,rhythm) };
_Static_assert(AUTOMATION==122 && HEADER+4*AUTOMATION<=508,"motion page");
_Static_assert(sizeof(Rhythm)==51 && HEADER+SLOTS*sizeof(Rhythm)<=508,"rhythm page");
static int valid_rhythm(const uint8_t *b) {
    for (unsigned i=0;i<SLOTS;++i) {
        Rhythm r;
        __builtin_memcpy(&r,b+HEADER+i*sizeof r,sizeof r);
        if (r.length>15 || r.pulses>15 || r.seed>99) return 0;
        for (unsigned j=0;j<16;++j)
            if ((r.step[j].skip&127)>100 || (r.step[j].condition&63)>=CONDITIONS ||
                ((r.step[j].extra>>3)&15)>9) return 0;
    }
    if (b[500]>1 || b[501]>1) return 0;
    for (unsigned j=0;j<6;++j) if (get16(b+488+2*j)>4095) return 0;
    return 1;
}

// Two motion sectors have twelve free bytes each, covered by the same CRC.
_Static_assert(sizeof(SampleCut)==24,"sample record");
static void cut_half(uint8_t *dst,const uint8_t *b) {
    __builtin_memcpy(dst,b+2,6);
    __builtin_memcpy(dst+6,b+10,2);
    __builtin_memcpy(dst+8,b+504,4);
}
static int valid_motion(const uint8_t *b) {
    if ((b[9]%BANK_SIDE)<2*TRACKS) {
        SampleCut cut={0};
        cut_half((uint8_t *)&cut,b);
        if (cut.start>=PCM_POINTS || cut.end>PCM_POINTS ||
            (cut.end && cut.end<=cut.start) || cut.flags>15 ||
            cut.gain>200 || cut.attack>127 || cut.release>127) return 0;
    }
    for (unsigned i=0;i<4;++i) {
        Motion v;
        __builtin_memcpy(&v,b+HEADER+i*AUTOMATION,AUTOMATION);
        if (v.program>128 || v.cc[0]>120 || v.cc[1]>120 ||
            v.transpose< -24 || v.transpose>24 || v.filter>3 || v.wave>3 ||
            v.rate>6 || v.heat>15 || v.swing>MAX_SWING || v.glide>7) return 0;
        for (unsigned j=0;j<16;++j)
            if (v.lane[0][j]>127 || v.lane[1][j]>128 || v.lane[2][j]>128 ||
                v.mod[0][j]>128 || v.mod[1][j]>128 || v.mod[2][j]>128 ||
                nudge(v.time[j])< -MAX_SHIFT || nudge(v.time[j])>MAX_SHIFT ||
                step_link(&v,j)>SLIDE || (!j && (step_link(&v,j) || nudge(v.time[j])<0))) return 0;
    }
    return 1;
}

// FORMAT 15 extension page: one byte per pattern x step (live + 16 stored
// = 136 bytes per track). High nibble DECAY, low nibble COLOR; 0 keeps the
// FORMAT 14 sound. The rest of the sector stays zero.
static uint8_t ext_byte(Patch p) { return (p.decay<<4)|p.color; }
static int valid_ext(const uint8_t *b) {
    for (unsigned i=HEADER+SLOTS*17;i<508;++i) if (b[i]) return 0;
    return 1;
}

// FORMAT 16 wave page: the 8x32 user wavetable bank, identical in every
// track's page of the side (decode reads track 0's copy). Rest stays zero.
static int valid_wave(const uint8_t *b) {
    for (unsigned i=HEADER+WAVES*WAVE_POINTS;i<508;++i) if (b[i]) return 0;
    return 1;
}

static void encode(const Machine *m,Sector *s,unsigned page,uint32_t seq) {
    unsigned t=page%TRACKS;
    uint8_t *b=s->data;
    for (unsigned i=0;i<512;++i) b[i]=0;
    b[0]='B'; b[1]='Y';
    b[8]=FORMAT; b[9]=page;
    put32(b+12,seq);
    if (page%BANK_SIDE>=5*TRACKS) {
        __builtin_memcpy(b+HEADER,m->waves,WAVES*WAVE_POINTS);
        put32(b+508,checksum(b));
        return;
    }
    if (page%BANK_SIDE>=4*TRACKS) {
        for (unsigned i=0;i<SLOTS;++i) {
            const Pattern *p=&m->bank[t][i];
            b[HEADER+i*17]=ext_byte(p->live);
            for (unsigned j=0;j<16;++j)
                b[HEADER+i*17+1+j]=(p->locks&(1u<<j))?ext_byte(p->stored[j]):0;
        }
        put32(b+508,checksum(b));
        return;
    }
    if (page%BANK_SIDE>=3*TRACKS) {
        // The unused trigger bits hold a send override and one signed
        // semitone nibble per bar (8 tracks x 8 slots = 64 order rows).
        for (unsigned i=0;i<SLOTS;++i) {
            const Motion *a=&m->bank[t][i].motion;
            Rhythm r=a->rhythm;
            unsigned row=t*SLOTS+i;
            for (unsigned j=0;j<16;j++) {
                unsigned d=row<m->song.length?m->song.row[row].shift[j]&15:0;
                r.step[j].skip|=(d&1)<<7;
                r.step[j].condition|=(d&6)<<5;
                r.step[j].extra|=(d&8)<<4 | (a->send[j]<<3);
            }
            __builtin_memcpy(b+HEADER+i*sizeof r,&r,sizeof r);
        }
        for (unsigned i=0;i<SLOTS;++i) {
            const uint8_t *d=m->bank[t][i].motion.dual;
            for (unsigned j=0;j<16;j+=2) b[424+i*8+j/2]=d[j]|(d[j+1]<<4);
        }
        if (!t) {
            for (unsigned j=0;j<6;++j) put16(b+488+2*j,m->device.xy[j]);
            b[500]=m->device.unit;
            b[501]=m->device.calibrated;
        }
        put32(b+508,checksum(b));
        return;
    }
    if (page%BANK_SIDE>=TRACKS) {
        unsigned first=page%BANK_SIDE>=2*TRACKS?4:0;
        const uint8_t *cut=(const uint8_t *)&m->cuts[t]+(first?12:0);
        __builtin_memcpy(b+2,cut,6);
        __builtin_memcpy(b+10,cut+6,2);
        __builtin_memcpy(b+504,cut+8,4);
        for (unsigned i=0;i<4;++i)
            __builtin_memcpy(b+HEADER+i*AUTOMATION,&m->bank[t][first+i].motion,AUTOMATION);
        put32(b+508,checksum(b));
        return;
    }
    b[2]=m->scenes.used;
    pack_bus(b+4,&m->fx);
    b[6]=send_code(&m->fx,t)|(m->routing.channel[t]<<4);
    b[7]=m->track|(m->song.loop<<3)|(m->song.mode<<4)|(m->routing.route[t]<<5)|(m->routing.clock<<7);
    b[10]=m->bpm; b[11]=m->tracks[t].slot;
    if (b[2]&(1u<<t)) {
        const Scene *scene=&m->scenes.bank[t];
        pack_bus(b+SCENE,&scene->fx);
        for (unsigned i=0;i<TRACKS;++i) {
            unsigned code=scene->slot[i]|(((scene->muted>>i)&1)<<3);
            b[SCENE+2+i]=code|(send_code(&scene->fx,i)<<4);
        }
    }
    if (m->song.mode && m->song.length)
        b[11]=row_slot(m,&m->song.row[m->song.pos],t,0);
    b[11]|=m->tracks[t].level<<3;
    for (unsigned i=0;i<SLOTS;++i) {
        uint8_t *r=b+HEADER+STRIDE*i;
        const Pattern *p=&m->bank[t][i];
        unsigned live=patch_code(p->live),banks=0;
        put16(r,live);
        b[3]|=(live>>16)<<i;
        for (unsigned j=0;j<16;++j) {
            r[4+j/2]|=p->note[j]<<((j&1)*4);
            unsigned code=(p->locks&(1u<<j))?patch_code(p->stored[j]):UNLOCKED;
            put16(r+12+2*j,code);
            banks|=(code>>16)<<j;
        }
        put16(r+2,banks);
    }
    const Song *song=&m->song;
    b[ORDER]=song->length;
    b[ORDER+1]=song->pos;
    for (unsigned i=0;i<song->length;++i) {
        Entry e=song->row[i];
        unsigned kind=e.scene?128u:(unsigned)e.part[t].pair|(((e.silent>>t)&1)<<6);
        b[ORDER+2+2*i]=kind|((e.bars-1u)<<2);
        b[ORDER+3+2*i]=e.scene?e.scene:e.part[t].sides;
    }
    put32(b+508,checksum(b));
}

// Validate every field before touching the running bank.
static int valid(const Sector *s,unsigned side) {
    const uint8_t *b=s->data;
    if (!same(b,"BY",2) || b[8]!=FORMAT || b[9]!=side || checksum(b)!=get32(b+508)) return 0;
    if (side%BANK_SIDE>=5*TRACKS) return valid_wave(b);
    if (side%BANK_SIDE>=4*TRACKS) return valid_ext(b);
    if (side%BANK_SIDE>=3*TRACKS) return valid_rhythm(b);
    if (side%BANK_SIDE>=TRACKS) return valid_motion(b);
    if (!valid_bus(b+4) || (b[7]&96)==96 || b[10]<50 || b[10]>200 ||
        (b[11]>>3)>16) return 0;
    if (b[2]&(1u<<(side%TRACKS))) {
        if (!valid_bus(b+SCENE)) return 0;
    } else for (unsigned i=SCENE;i<508;++i) if (b[i]) return 0;
    for (unsigned i=0;i<SLOTS;++i) {
        const uint8_t *r=b+HEADER+STRIDE*i;
        if (unpack(main_code(b,i)).octave>2) return 0;
        for (unsigned j=0;j<16;++j) {
            unsigned note=read_note(r,j);
            unsigned code=step_code(r,j);
            if (note>12 || (code!=UNLOCKED && (!note || unpack(code).octave>2))) return 0;
        }
    }
    unsigned n=b[ORDER],pos=b[ORDER+1];
    if (n>SONG_ROWS || (n ? pos>=n : pos!=0)) return 0;
    for (unsigned i=0;i<n;++i) {
        unsigned flags=b[ORDER+2+2*i],value=b[ORDER+3+2*i];
        if ((flags&128) && ((flags&67) || !value || value>SCENES ||
            !(b[2]&(1u<<(value-1))))) return 0;
    }
    return 1;
}

// A torn generation cannot splice two different songs together.
static int complete(const Sector *base,unsigned side) {
    const uint8_t *first=base->data;
    for (unsigned t=0;t<TRACKS;++t) {
        const uint8_t *b=base[t].data;
        for (unsigned j=TRACKS+t;j<BANK_SIDE;j+=TRACKS)
            if (!valid(base+j,side*BANK_SIDE+j) ||
                get32(base[j].data+12)!=get32(first+12)) return 0;
        if (!valid(base+t,side*BANK_SIDE+t) || !same(b+4,first+4,2) || b[10]!=first[10] ||
            ((b[7]^first[7])&0x9f) || b[2]!=first[2] || get32(b+12)!=get32(first+12) ||
            !same(b+ORDER,first+ORDER,2)) return 0;
        for (unsigned i=0;i<b[ORDER];++i) {
            unsigned j=ORDER+2+2*i;
            if ((b[7]&16) && i==b[ORDER+1]) {
                unsigned slot=b[j]&128?base[b[j+1]-1].data[SCENE+2+t]&7:
                    2*(b[j]&3)+(b[j+1]&1);
                if (slot!=(b[11]&7)) return 0;
            }
            if (((b[j]^first[j])&(128|60)) ||
                ((b[j]&128) && b[j+1]!=first[j+1])) return 0;
        }
    }
    return 1;
}

static void decode(Machine *m,const Sector *s,unsigned t) {
    const uint8_t *b=s->data;
    Song *song=&m->song;
    cut_half((uint8_t *)&m->cuts[t],s[TRACKS].data);
    cut_half((uint8_t *)&m->cuts[t]+12,s[2*TRACKS].data);
    const uint8_t *extra=s[3*TRACKS].data;
    if (!t) {
        for (unsigned j=0;j<6;++j) m->device.xy[j]=get16(extra+488+2*j);
        m->device.unit=extra[500];
        m->device.calibrated=extra[501];
        __builtin_memcpy(m->waves,s[5*TRACKS].data+HEADER,WAVES*WAVE_POINTS);
    }
    song->length=b[ORDER];
    song->loop=(b[7]>>3)&1;
    song->mode=(b[7]>>4)&1;
    m->routing.channel[t]=b[6]>>4;
    m->routing.route[t]=(b[7]>>5)&3;
    m->routing.clock=b[7]>>7;
    song->pos=b[ORDER+1];
    for (unsigned i=0;i<song->length;++i) {
        Entry *e=&song->row[i];
        unsigned a=b[ORDER+2+2*i];
        e->scene=(a&128)?b[ORDER+3+2*i]:0;
        e->part[t]=(Part){a&3,e->scene?0:b[ORDER+3+2*i]};
        e->bars=1+((a>>2)&15);
        e->silent=(e->silent&~(1u<<t))|(((a>>6)&1)<<t);
    }
    unpack_bus(&m->fx,b+4);
    read_send(&m->fx,t,b[6]);
    m->bpm=b[10];
    m->track=b[7]&7;
    m->scenes.used=b[2];
    if (b[2]&(1u<<t)) {
        Scene *scene=&m->scenes.bank[t];
        unpack_bus(&scene->fx,b+SCENE);
        scene->muted=0;
        for (unsigned i=0;i<TRACKS;++i) {
            unsigned v=b[SCENE+2+i];
            scene->slot[i]=v&7;
            scene->muted|=((v>>3)&1)<<i;
            read_send(&scene->fx,i,v>>4);
        }
    }
    m->tracks[t]=(Track){b[11]&7,b[11]&7,b[11]>>3,0};
    for (unsigned i=0;i<SLOTS;++i) {
        const uint8_t *r=b+HEADER+STRIDE*i;
        Pattern *p=&m->bank[t][i];
        __builtin_memcpy(&p->motion,s[TRACKS*(1+i/4)].data+HEADER+(i%4)*AUTOMATION,AUTOMATION);
        __builtin_memcpy(&p->motion.rhythm,s[3*TRACKS].data+HEADER+i*sizeof(Rhythm),sizeof(Rhythm));
        for (unsigned j=0;j<16;++j)
            p->motion.dual[j]=(extra[424+i*8+j/2]>>(4*(j&1)))&15;
        for (unsigned j=0;j<16;++j) {
            Trigger *tr=&p->motion.rhythm.step[j];
            unsigned d=(tr->skip>>7)|((tr->condition>>5)&6)|((tr->extra>>4)&8);
            song->row[t*SLOTS+i].shift[j]=(int)(d^8)-8;
            p->motion.send[j]=(tr->extra>>3)&15;
            tr->skip&=127; tr->condition&=63; tr->extra&=7;
        }
        p->live=unpack(main_code(b,i));
        p->locks=0;
        for (unsigned j=0;j<16;++j) {
            p->note[j]=read_note(r,j);
            unsigned code=step_code(r,j);
            if (code!=UNLOCKED) p->locks|=1u<<j;
            p->stored[j]=code==UNLOCKED?(Patch){0}:unpack(code);
        }
        const uint8_t *x=s[4*TRACKS].data+HEADER+i*17;
        p->live.decay=x[0]>>4; p->live.color=x[0]&15;
        for (unsigned j=0;j<16;++j)
            if (p->locks&(1u<<j)) {
                p->stored[j].decay=x[1+j]>>4;
                p->stored[j].color=x[1+j]&15;
            }
    }
}

typedef struct {
    uint32_t fat, length, data, count, spc;
    Sector buf, primary, mirror;
    uint32_t cached;
} Fat;

static int cluster(const Fat *f,uint32_t c) { return c>=2 && c-2<f->count; }
static uint32_t sector(const Fat *f,uint32_t c) { return f->data+(c-2)*f->spc; }

// Check both FATs for every link used. A zero return is never a valid link.
static uint32_t link_at(Fat *f,uint32_t c) {
    unsigned lba=f->fat+c/128, n=(c%128)*4;
    // Cache only within this lookup. Still check each referenced entry.
    if (lba!=f->cached) {
        if (!sd_read(lba,&f->primary) || !sd_read(lba+f->length,&f->mirror)) return 0;
        f->cached=lba;
    }
    uint32_t entry=get32(f->primary.data+n);
    if (entry!=get32(f->mirror.data+n)) return 0;
    return entry&0x0fffffff;
}

// 1 = found, 0 = not provisioned, -1 = malformed or I/O error.
// Only MBR partition 1, FAT32 with mirrored tables and 512-byte sectors.
static int locate(const char name[11],unsigned pages,uint32_t *loc) {
    Fat f;
    f.cached=0; // FAT starts after the MBR and reserved sectors
    const uint8_t *b=f.buf.data;
    if (!sd_read(0,&f.buf)) return -1;
    if (get16(b+510)!=0xaa55 || (b[450]!=11 && b[450]!=12)) return 0;
    uint32_t start=get32(b+454), size=get32(b+458);
    if (!start || !size || size>UINT32_MAX-start || !sd_read(start,&f.buf)) return -1;
    uint32_t total=get32(b+32),reserved=get16(b+14),root=get32(b+44);
    f.spc=b[13]; f.length=get32(b+36);
    if (get16(b+510)!=0xaa55 || get16(b+11)!=512 || !f.spc ||
        f.spc>128 || (f.spc&(f.spc-1)) || !reserved || b[16]!=2 ||
        get16(b+17) || get16(b+19) || get16(b+22) || get16(b+40)&128 ||
        get16(b+42) || total>size || reserved>=total ||
        !f.length || f.length>(total-reserved)/2) return -1;
    f.fat=start+reserved;
    f.data=f.fat+2*f.length;
    f.count=(total-reserved-2*f.length)/f.spc;
    if (f.count<65525 || f.count>0x0fffffee || (f.count+1)/128>=f.length) return -1;
    unsigned remaining=128,first_root=root;
    while (cluster(&f,root) && remaining) {
        for (unsigned k=0;k<f.spc && remaining;++k,--remaining) {
            if (!sd_read(sector(&f,root)+k,&f.buf)) return -1;
            for (unsigned i=0;i<512;i+=32) {
                const uint8_t *e=b+i;
                if (!*e) return 0;
                if (!same(e,name,11)) continue;
                if ((e[11]&~0x20) || get32(e+28)!=pages*512) return -1;
                uint32_t c=get16(e+26)|((uint32_t)get16(e+20)<<16);
                unsigned used=0;
                uint32_t largest=0;
                while (used<pages) {
                    if (!cluster(&f,c) || c==root || c==first_root) return -1;
                    uint32_t start_block=sector(&f,c);
                    if (start_block<=largest) {
                        for (unsigned a=0;a<used;++a) if (loc[a]==start_block) return -1;
                    } else largest=start_block;
                    for (unsigned a=0;a<f.spc && used<pages;++a)
                        loc[used++]=start_block+a;
                    c=link_at(&f,c);
                }
                return c>=0x0ffffff8?1:-1;
            }
        }
        root=link_at(&f,root);
        if (root>=0x0ffffff8) return 0;
    }
    return -1;
}

// Optional read-only kit. Its cluster list is temporary and is never used
// by the save path. Publish the lengths only after all CRCs have passed.
static int read_kit(void) {
    enum { PER_SLOT=PCM_POINTS/256, KIT_PAGES=1+PCM_COUNT*PER_SLOT };
    uint32_t sectors[KIT_PAGES];
    for (unsigned i=0;i<PCM_COUNT;++i) pcm_length[i]=0;
    kit_factory=0;
    int found=locate("KIT     BIN",KIT_PAGES,sectors);
    if (!found) { factory_kit(); return 1; }
    Sector header,chunk;
    const uint8_t *b=header.data;
    if (found<0 || !sd_read(sectors[0],&header) || !same(b,"BYKIT01!",8) ||
        checksum(b)!=get32(b+508)) return 0;
    for (unsigned i=0;i<PCM_COUNT;++i) {
        unsigned n=get32(b+8+i*8);
        if (n>PCM_POINTS) return 0;
        for (unsigned j=0;j*256<n;++j) {
            if (!sd_read(sectors[1+i*PER_SLOT+j],&chunk)) return 0;
            __builtin_memcpy(pcm_data[i]+256*j,chunk.data,512);
        }
        if (crc32((const uint8_t *)pcm_data[i],2*n)!=get32(b+12+i*8)) return 0;
    }
    for (unsigned i=0;i<PCM_COUNT;++i) pcm_length[i]=get32(b+8+i*8);
    return 1;
}

// Raw microphone PCM is independent of the song's edit recipe. Each
// slot has two fixed banks. Publish the header only after a full readback.
enum { MIC_DATA=PCM_POINTS/256, MIC_SIDE=1+MIC_DATA, MIC_PAGES=PCM_COUNT*2*MIC_SIDE,
       TAKE_PAGES=TAKE_SLOTS*2*MIC_SIDE, RECORDING_NAME=24 };
static uint32_t mic_lba[MIC_PAGES],take_lba[TAKE_PAGES],recording_check[TAKE_PAGES];
typedef struct {
    const char *file,*tag;
    uint32_t *lba;
    unsigned slots;
    int open;
} RecordingFile;
static RecordingFile mic_file={"MIC     BIN","BYMIC01!",mic_lba,PCM_COUNT,0};
static RecordingFile take_file={"TAKES   BIN","BYTAKE1!",take_lba,TAKE_SLOTS,0};

static unsigned mic_offset(unsigned slot,unsigned side) {
    return (slot*2+side)*MIC_SIDE;
}

static int mic_header(const RecordingFile *file,unsigned slot,unsigned side,Sector *s) {
    return sd_read(file->lba[mic_offset(slot,side)],s) && same(s->data,file->tag,8) &&
        s->data[8]==slot && s->data[9]==side && checksum(s->data)==get32(s->data+508) &&
        title_valid(s->data+RECORDING_NAME) &&
        (get32(s->data+16)==0 || get32(s->data+16)==PCM_POINTS);
}

static int mic_payload(const RecordingFile *file,unsigned slot,unsigned side,const Sector *header,int16_t *dst) {
    if (!get32(header->data+16)) return 1;
    Sector part;
    uint32_t crc=0xffffffffu;
    unsigned base=mic_offset(slot,side)+1;
    for (unsigned j=0;j<MIC_DATA;++j) {
        if (!sd_read(file->lba[base+j],&part)) return 0;
        crc=crc_update(crc,part.data,512);
        if (dst) __builtin_memcpy(dst+256*j,part.data,512);
    }
    return ~crc==get32(header->data+20);
}

static int mic_best(const RecordingFile *file,unsigned slot,Sector headers[2],int16_t *dst,int verify) {
    int a=mic_header(file,slot,0,&headers[0]),b=mic_header(file,slot,1,&headers[1]);
    uint32_t delta=a && b?get32(headers[1].data+12)-get32(headers[0].data+12):0;
    unsigned side=!a || (b && delta && delta<0x80000000u);
    for (unsigned attempt=0;attempt<2;++attempt,side^=1)
        if ((side?b:a) && (!verify || mic_payload(file,slot,side,&headers[side],dst))) return side;
    return -1;
}

static void read_mics(void) {
    mic_file.open=locate(mic_file.file,MIC_PAGES,mic_lba);
    if (mic_file.open!=1) return;
    for (unsigned slot=0;slot<PCM_COUNT;++slot) {
        Sector h[2];
        int active=mic_best(&mic_file,slot,h,mic_pcm[slot],1);
        if (active>=0 && get32(h[active].data+16)) {
            mic_slots|=1u<<slot;
            __builtin_memcpy(mic_name[slot],h[active].data+RECORDING_NAME,8);
        }
    }
}

static int recording_write(const RecordingFile *file,unsigned slot,const char *name,const int16_t *pcm) {
    if (slot>=file->slots || !sd_ready() || file->open<0) return -1;
    if (!file->open) return 0;
    unsigned pages=file->slots*2*MIC_SIDE;
    if (locate(file->file,pages,recording_check)!=1 || !same(file->lba,recording_check,pages*4)) return -1;
    Sector h[2],part,verify;
    int active=mic_best(file,slot,h,NULL,1);
    if (active<0) return -1;
    unsigned side=active^1,base=mic_offset(slot,side);
    for (unsigned j=0;j<MIC_DATA;++j) {
        __builtin_memcpy(part.data,pcm+256*j,512);
        unsigned lba=file->lba[base+1+j];
        if (!sd_write(lba,&part) || !sd_read(lba,&verify) || !same(&part,&verify,512)) return -1;
    }
    part=(Sector){0};
    __builtin_memcpy(part.data,file->tag,8);
    if (name) __builtin_memcpy(part.data+RECORDING_NAME,name,8);
    part.data[8]=slot;
    part.data[9]=side;
    put32(part.data+12,get32(h[active].data+12)+1);
    put32(part.data+16,PCM_POINTS);
    put32(part.data+20,crc32((const uint8_t *)pcm,2*PCM_POINTS));
    put32(part.data+508,checksum(part.data));
    return sd_write(file->lba[base],&part) && sd_read(file->lba[base],&verify) &&
        same(&part,&verify,512)?1:-1;
}

int storage_mic(unsigned slot,const int16_t *pcm) {
    return recording_write(&mic_file,slot,NULL,pcm);
}

static void index_take(unsigned slot) {
    Sector h[2];
    int side=mic_best(&take_file,slot,h,NULL,0);
    NamedTake *entry=&named_takes[slot];
    *entry=(NamedTake){0};
    if (side>=0) {
        entry->ready=1;
        if (get32(h[side].data+16)) __builtin_memcpy(entry->name,h[side].data+RECORDING_NAME,8);
    }
}

int storage_list_takes(void) {
    __builtin_memset(named_takes,0,sizeof named_takes);
    take_file.open=sd_ready()?locate(take_file.file,TAKE_PAGES,take_lba):-1;
    if (take_file.open==1)
        for (unsigned i=0;i<TAKE_SLOTS;++i) index_take(i);
    return take_file.open;
}

int storage_save_take(unsigned entry,const char name[9],const int16_t *pcm) {
    if (!name[0] || !title_valid((const uint8_t *)name)) return -1;
    int saved=recording_write(&take_file,entry,name,pcm);
    if (saved==1) index_take(entry);
    return saved;
}

int storage_use_take(unsigned entry,unsigned slot) {
    if (entry>=TAKE_SLOTS || slot>=PCM_COUNT || take_file.open!=1 ||
        locate(take_file.file,TAKE_PAGES,recording_check)!=1 ||
        !same(take_lba,recording_check,sizeof take_lba)) return -1;
    Sector h[2];
    int active=mic_best(&take_file,entry,h,take_pcm,1);
    if (active<0 || !get32(h[active].data+16)) return -1;
    const char *name=(const char *)h[active].data+RECORDING_NAME;
    int saved=recording_write(&mic_file,slot,name,take_pcm);
    if (saved==1) {
        __builtin_memcpy(mic_pcm[slot],take_pcm,sizeof take_pcm);
        __builtin_memcpy(mic_name[slot],name,8);
        mic_slots|=1u<<slot;
    }
    return saved;
}

static Sector original[2][BANK_SIDE] __attribute__((section(".samples")));
static uint32_t address[PAGES];
static unsigned latest;

static int pinned;
static void probe_log(void);
void storage_load(Machine *m) {
    pinned=0;
    mic_file.open=take_file.open=0;
    if (!sd_ready()) return;
    kit_error=!read_kit();
    source_init();
    read_mics();
    int result=locate("BINAR-Y BIN",PAGES,address);
    if (!result) return;
    m->storage=SD_FAILED;
    if (result<0) return;
    for (unsigned i=0;i<PAGES;++i)
        if (!sd_read(address[i],&original[i/BANK_SIDE][i%BANK_SIDE])) return;
    int choice=bank_restore(m,original[0],original[1]);
    if (choice>=0) {
        for (unsigned i=0;i<PCM_COUNT;i++) sample_render(i,&m->cuts[i],0);
        latest=choice; probe_log();
    }
}

// Shared with the read-only desktop MIDI exporter.
int bank_restore(Machine *m,const Sector *first,const Sector *second) {
    int a=complete(first,0),b=complete(second,1);
    if (!a && !b) return -1;
    uint32_t delta=get32(second[0].data+12)-get32(first[0].data+12);
    int choice=!a || (b && delta && delta<0x80000000u);
    const Sector *selected=choice?second:first;
    for (unsigned t=0;t<TRACKS;++t) decode(m,selected+t,t);
    m->storage=a && b?SD_OK:SD_RECOVER;
    return choice;
}

int request_save(Machine *m,int muted) {
    m->notice=NORMAL;
    if (m->playing) m->notice=STOP_FIRST;
    else if (!muted) m->notice=MUTE_FIRST;
    else if (m->storage==SD_OK || m->storage==SD_RECOVER || m->storage==SD_SAVED) {
        m->storage=SD_BUSY;
        return 1;
    }
    return 0;
}

void storage_save(Machine *m) {
    if (m->playing || m->storage!=SD_BUSY) return;
    m->storage=SD_FAILED;
    // Reject moved files, swapped contents and newer format versions.
    uint32_t loc[PAGES];
    Sector fresh,check;
    if (!sd_ready() || locate("BINAR-Y BIN",PAGES,loc)!=1) return;
    for (unsigned i=0;i<PAGES;++i) {
        if (loc[i]!=address[i] || !sd_read(loc[i],&check) ||
            !same(&check,&original[i/BANK_SIDE][i%BANK_SIDE],512) ||
            !same(check.data,"BY",2) || check.data[8]!=FORMAT ||
            check.data[9]!=i) return;
    }
    if (m->song.length>SONG_ROWS || (m->song.length && m->song.pos>=m->song.length)) return;
    for (unsigned i=0;i<m->song.length;++i) {
        unsigned id=m->song.row[i].scene;
        if (id && (id>SCENES || !(m->scenes.used&(1u<<(id-1))))) return;
    }
    unsigned target=1-latest;
    uint32_t seq=get32(original[latest][0].data+12)+1;
    // Write track 1 last. Until then, differing generations fail complete().
    for (unsigned t=BANK_SIDE;t--;) {
        unsigned i=target*BANK_SIDE+t;
        encode(m,&fresh,i,seq);
        if (!valid(&fresh,i) || !sd_write(loc[i],&fresh) ||
            !sd_read(loc[i],&check) || !same(&check,&fresh,512)) return;
        original[target][t]=fresh;
    }
    latest=target;
    m->changed=0;
    m->storage=SD_SAVED;
}

// Two independent generations. A torn write can only invalidate the inactive
// side. The FAT mappings and both commit sectors are pinned at boot.
enum { LOG_PAGES=PERF_SIDE*2 };
static uint32_t log_loc[LOG_PAGES];
static Sector commits[2];


static void probe_log(void) {
    pinned=0;
    if (locate("PERF    BIN",LOG_PAGES,log_loc)!=1) return;
    for (unsigned i=0;i<LOG_PAGES;++i)
        for (unsigned j=0;j<PAGES;++j) if (log_loc[i]==address[j]) return;
    for (unsigned i=0;i<2;++i)
        if (!sd_read(log_loc[PERF_SIDE*i],&commits[i])) return;
    pinned=1;
}

void perf_header(Sector *s,const Payload *p,unsigned slot,uint32_t generation) {
    *s=(Sector){0};
    __builtin_memcpy(s->data,"BYPERF13",8);
    put32(s->data+8,slot);
    put32(s->data+12,generation);
    put32(s->data+16,crc32(p->bytes,PERF_BYTES));
    put32(s->data+508,checksum(s->data));
}

static int log_valid(unsigned slot) {
    const uint8_t *b=commits[slot].data;
    if (!same(b,"BYPERF13",8) || get32(b+8)!=slot || checksum(b)!=get32(b+508)) return 0;
    uint32_t crc=0xffffffffu;
    Sector s;
    for (unsigned i=1;i<PERF_SIDE;++i) {
        if (!sd_read(log_loc[slot*PERF_SIDE+i],&s)) return -1;
        crc=crc_update(crc,s.data,512);
    }
    return ~crc==get32(b+16);
}

int storage_perf(const Payload *p) {
    uint32_t loc[LOG_PAGES],song[PAGES];
    Sector s,check;
    if (!pinned || p->data.state<DONE || !sd_ready() ||
        locate("PERF    BIN",LOG_PAGES,loc)!=1 || !same(loc,log_loc,sizeof loc) ||
        locate("BINAR-Y BIN",PAGES,song)!=1 || !same(song,address,sizeof song)) return 0;
    for (unsigned i=0;i<2;++i)
        if (!sd_read(loc[PERF_SIDE*i],&check) || !same(&check,&commits[i],512)) return 0;
    int a=log_valid(0),b=log_valid(1);
    if (a<0 || b<0 || (!a && !b)) return 0;
    uint32_t x=get32(commits[0].data+12),y=get32(commits[1].data+12);
    unsigned prev=!a || (b && y!=x && y-x<0x80000000u);
    unsigned slot=1-prev;
    for (unsigned i=PERF_SIDE;i--;) {
        if (i) __builtin_memcpy(s.data,p->bytes+(i-1)*512,512);
        else perf_header(&s,p,slot,(prev?y:x)+1);
        unsigned block=loc[slot*PERF_SIDE+i];
        if (!sd_write(block,&s) || !sd_read(block,&check) || !same(&s,&check,512)) return 0;
    }
    commits[slot]=s;
    return 1;
}

// One independent CRC-protected sector per checkpoint. Never overwrite a
// sector that did not identify itself as part of this ring at boot.
enum { TRACE_SLOTS=32 };
static uint32_t trace_loc[TRACE_SLOTS],trace_seq,trace_crc[TRACE_SLOTS];
static unsigned trace_next,trace_ok;
static Sector trace_cache[TRACE_SLOTS];
const Sector *trace_sector(unsigned slot) {
    return trace_ok && slot<TRACE_SLOTS ? &trace_cache[slot] : 0;
}
static int trace_valid(const Sector *s,unsigned i) {
    return same(s->data,"BYTRACE1",8) && s->words[2]==i &&
        checksum(s->data)==s->words[127];
}
int trace_open(void) {
    Sector s;
    unsigned newest=0,armed=0;
    trace_ok=trace_seq=0;
    if (!pinned || locate("TRACE   BIN",TRACE_SLOTS,trace_loc)!=1) return 0;
    for (unsigned i=0;i<TRACE_SLOTS;++i) {
        unsigned lba=trace_loc[i];
        for (unsigned j=0;j<PAGES;++j) if (lba==address[j]) return 0;
        for (unsigned j=0;j<LOG_PAGES;++j) if (lba==log_loc[j]) return 0;
        if (!sd_read(lba,&s) || !trace_valid(&s,i)) return 0;
        trace_cache[i]=s;
        trace_crc[i]=s.words[127];
        if (s.words[3]>trace_seq) {
            trace_seq=s.words[3];
            newest=i;
            armed=s.words[4]==1;
        }
    }
    trace_next=trace_seq?(newest+1)%TRACE_SLOTS:0;
    trace_ok=1;
    return armed?2:1;
}
int trace_write(unsigned event,const uint32_t *values,unsigned count) {
    Sector s={0},verify;
    uint32_t loc[TRACE_SLOTS];
    unsigned i=trace_next;
    if (!trace_ok || count>121 || trace_seq==UINT32_MAX) return 0;
    trace_ok=0;
    if (!sd_ready() || locate("TRACE   BIN",TRACE_SLOTS,loc)!=1 ||
        !same(loc,trace_loc,sizeof loc) || !sd_read(loc[i],&verify) ||
        !trace_valid(&verify,i) || verify.words[127]!=trace_crc[i]) return 0;
    __builtin_memcpy(s.data,"BYTRACE1",8);
    s.words[2]=i;
    s.words[3]=++trace_seq;
    s.words[4]=event;
    s.words[5]=count;
    for (unsigned j=0;j<count;++j) s.words[6+j]=values[j];
    s.words[127]=checksum(s.data);
    if (!sd_write(loc[i],&s) || !sd_read(loc[i],&verify) || !same(&s,&verify,512)) return 0;
    trace_crc[i]=s.words[127];
    trace_cache[i]=s;
    trace_next=(i+1)%TRACE_SLOTS;
    trace_ok=1;
    return 1;
}

#ifdef RAM_TRIAL
uint32_t trial_crc(const uint8_t *data,unsigned bytes) { return crc32(data,bytes); }
#endif
#include "library_sd.inc"

#if defined(RAM_TRIAL) || !defined(__arm__)
int stage_work(const Machine *m,WorkTransfer *w) {
    for(unsigned j=0;j<BANK_SIDE;j++) encode(m,w->bank+j,j,HANDOFF_TAG);
    if (!complete(w->bank,0)) return 0;
    w->cursor=m->cursor;
    w->mic=mic_slots;
    for(unsigned i=0;i<PCM_COUNT;i++) if (mic_slots&(1u<<i))
        __builtin_memcpy(w->pcm[i],mic_pcm[i],sizeof w->pcm[i]);
    return 1;
}
int resume_work(Machine *m,const WorkTransfer *w) {
    if (w->bank[0].words[3]!=HANDOFF_TAG || !complete(w->bank,0) ||
        w->cursor>=16 || w->mic>=1u<<PCM_COUNT) return 0;
    unsigned model=m->model,state=m->storage;
    __builtin_memset(m,0,sizeof *m);
    machine_init(m);
    m->model=model; m->storage=state;
    for(unsigned i=0;i<TRACKS;i++) decode(m,w->bank+i,i);
    mic_slots|=w->mic;
    for(unsigned i=0;i<PCM_COUNT;i++) {
        if (w->mic&(1u<<i)) {
            if (!same(mic_pcm[i],w->pcm[i],sizeof w->pcm[i])) mic_name[i][0]=0;
            __builtin_memcpy(mic_pcm[i],w->pcm[i],sizeof w->pcm[i]);
        }
        sample_render(i,&m->cuts[i],0);
    }
    m->cursor=w->cursor;
    m->changed=1;
    return 1;
}
#endif
