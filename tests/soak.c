// Accelerated, deterministic refill test. The ARM tests cover device setup.
// Exercise the production dma_service loop against a synthetic completion clock.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "board.h"

static uint32_t test_clock, regs[0x20000/4];
#undef REG
#define REG(a) regs[((a)-0x80024000u)/4]
#define us() test_clock
#define dma_publish() ((void)0)
// The host model uses its native stack instead of the ARM OCRAM trampoline.
#define render_dma render
#include "../src/dma.c"

int main(void) {
    const unsigned periods=7200u*44100u/DMA_FRAMES;
    Machine m={.bpm=120,.playing=1};
    machine_init(&m);
    running=1;
    uint64_t time_us=0;
    for (unsigned i=0;i<periods;++i) {
        unsigned slot=i%DMA_DEPTH;
        assert(finished==slot);
        // Mark both halves. Only the just-released one should become silence.
        pcm[slot][0]=pcm[slot][127]=1;
        pcm[slot^1][0]=pcm[slot^1][127]=2;
        REG(SEMA)=DMA_DEPTH<<16;
        assert(dma_service(&m) && REG(SEMA)==(DMA_DEPTH<<16));
        time_us=(uint64_t)(i+1)*DMA_FRAMES*1000000/44100;
        test_clock=(uint32_t)time_us;
        REG(SEMA)=1u<<16;
        assert(dma_service(&m) && REG(SEMA)==1);
        assert(!pcm[slot][0] && !pcm[slot][127]);
        assert(pcm[slot^1][0]==2 && pcm[slot^1][127]==2);
    }
    assert(!tx_stats.fault && tx_stats.periods==periods && time_us==7200000000ULL);
    assert(!m.tick && !m.step && tx_stats.longest_gap_us==2903);
    printf("2 simulated hours: %u blocks, %u silent frames, timer wrap OK\n",
           periods,periods*DMA_FRAMES);
    // Place the bar boundary 37 samples inside a DMA half. Render the
    // remaining 91 samples from the new slot and compare to the same voice.
    m.step=15;
    m.odd=m.previous=m.held=0;
    m.tick=661500-37*m.bpm+7;
    m.bank[0][1].note[0]=1;
    m.bank[0][1].locks=1;
    m.bank[0][1].stored[0]=(Patch){FOLD,1,9,3,0,0,0,0};
    edit(&m,1<<RIGHT);
    unsigned idx=finished;
    REG(SEMA)=1u<<16;
    assert(dma_service(&m));
    assert(m.step==0 && m.tracks[0].slot==1 && m.tick==7u+91*m.bpm);
    Machine ref={.playing=1,.bpm=120,.tick=7};
    machine_init(&ref);
    ref.gain[0]=64;
    ref.bank[0][0]=m.bank[0][1];
    voice_reset(&ref.voice[0]);
    ref.previous=ref.held=ref.odd=0;
    int active=0;
    for (int i=0;i<128;++i) {
        uint32_t expected=i<37?0:frame(&ref);
        assert(pcm[idx][i]==expected);
        active|=expected!=0;
    }
    assert(active);
    m.song=(Song){.mode=1,.length=2,.row={{.bars=1},{.bars=1,.part={{0,255}}}}};
    m.step=15;
    m.odd=m.previous=m.held=0;
    m.tick=661500-37*m.bpm+7;
    m.tracks[0].slot=m.tracks[0].next=0;
    idx=finished;
    REG(SEMA)=1u<<16;
    assert(dma_service(&m));
    assert(m.tracks[0].slot==1 && m.song.pos==1 && m.tick==7u+91*m.bpm);
    for (int i=0;i<128;++i) assert(pcm[idx][i]==pcm[(idx+DMA_DEPTH-1)%DMA_DEPTH][i]);
    m.step=15;
    m.odd=m.previous=m.held=0;
    m.tick=661500-37*m.bpm+7;
    idx=finished;
    REG(SEMA)=1u<<16;
    assert(dma_service(&m) && !m.playing && m.song.ended);
    for (int i=0;i<128;++i) assert(!pcm[idx][i]);
    // A single live flip on a repeated row must land at exactly sample 37.
    m.song=(Song){.mode=1,.length=1,.row={{.bars=3}}};
    m.tracks[0].slot=m.tracks[0].next=0;
    m.playing=1;
    m.step=15;
    m.odd=m.previous=m.held=0;
    m.tick=661500-37*m.bpm+7;
    edit(&m,1u<<FLIP);
    idx=finished;
    REG(SEMA)=1u<<16;
    assert(dma_service(&m));
    assert(m.tracks[0].slot==1 && m.song.pass==1 && !m.tracks[0].reverse_next && song_next(&m,0)==0);
    ref.step=0;
    ref.tick=7;
    voice_reset(&ref.voice[0]);
    ref.previous=ref.held=ref.odd=0;
    for (int i=0;i<128;++i) assert(pcm[idx][i]==(i<37?0:frame(&ref)));
    // Launch 8 slots together and reverse the mute mask exactly 37 frames in.
    m=(Machine){.playing=1,.muted=0xfe,.model=5,.step=15};
    machine_init(&m);
    m.tick=661500-37*m.bpm+7;
    m.scenes.used=1;
    m.scenes.bank[0].muted=0x7f;
    for (unsigned t=0;t<TRACKS;++t) {
        m.scenes.bank[0].slot[t]=t;
        m.bank[t][t]=ref.bank[0][0];
    }
    stage_input(&m,1ull<<Z);
    idx=finished;
    REG(SEMA)=1u<<16;
    assert(dma_service(&m) && m.muted==0x7f && m.tick==7+91u*m.bpm);
    for (unsigned t=0;t<TRACKS;++t) assert(m.tracks[t].slot==t);
    for (int i=0;i<128;++i) assert(pcm[idx][i]==pcm[(idx+DMA_DEPTH-1)%DMA_DEPTH][i]);
    m.song=(Song){.mode=1,.length=1,.row={{.bars=3,.silent=255}}};
    m.step=15;
    m.tick=661500-37*m.bpm+7;
    m.odd=m.previous=m.held=0;
    m.scenes.current=0;
    m.muted=0;
    stage_input(&m,1ull<<Z);
    idx=finished;
    REG(SEMA)=1u<<16;
    assert(dma_service(&m) && !row_cuts(&m));
    for (int i=0;i<128;++i) assert(pcm[idx][i]==pcm[(idx+DMA_DEPTH-1)%DMA_DEPTH][i]);
    m.step=15;
    m.tick=661500-37*m.bpm+7;
    idx=finished;
    REG(SEMA)=1u<<16;
    assert(dma_service(&m) && row_cuts(&m)==255 && !m.muted);
    for (int i=37;i<128;++i) assert(!pcm[idx][i]);
    // Re-use the same reference when the source is the automatic order.
    m.song=(Song){.mode=1,.length=2,.row={{.bars=2,.scene=2},{.bars=1,.scene=1}}};
    m.scenes.used=3;
    m.scenes.bank[1].muted=255;
    m.scenes.bank[0].fx=(Effects){2,7,6,5,0,128,{1,2,3,4,5,6,7,8}};
    m.playing=0;
    edit(&m,1u<<V);
    assert(m.muted==255);
    for (unsigned bar=0;bar<2;++bar) {
        m.step=15;
        m.tick=661500-37*m.bpm+7;
        m.odd=m.previous=m.held=0;
        idx=finished;
        REG(SEMA)=1u<<16;
        assert(dma_service(&m));
        assert(m.song.pos==bar && m.tick==7+91u*m.bpm);
        if (!bar) {
            for (int i=0;i<128;++i) assert(!pcm[idx][i]);
        }
    }
    assert(m.muted==0x7f && !memcmp(&m.fx,&m.scenes.bank[0].fx,sizeof m.fx));
    ref.playing=0;
    edit(&ref,1u<<V); // Start dry with the same bypass ramp as the DMA machine.
    ref.fx=m.fx;
    ref.fx.enabled=1;
    ref.fx.send[0]=8;
    ref.tick=7;
    ref.odd=ref.previous=ref.held=0;
    voice_reset(&ref.voice[0]);
    for (int i=0;i<128;++i) assert(pcm[idx][i]==(i<37?0:frame(&ref)));
    assert(m.bus.left && m.bus.distance==5513);
    puts("Linked scenes: automatic pattern, mute and FX change at DMA frame 37 OK");
    puts("Scene overrides SONG row cuts for exactly one bar OK");
    puts("8-track scene launch at frame 37 inside DMA half, new mask and exact PCM OK");
    puts("Song transition inside DMA half and silence after automatic stop OK");
    puts("DMA block split at frame 37 with phase reset, locked patch and tick carry OK");
}
