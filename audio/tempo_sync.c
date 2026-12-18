#include "tempo_sync.h"
#ifdef XONE_SIGNATURE
#include <stdatomic.h>
#include "fx_engine.h"
static atomic_uint phase_event;
static unsigned seen_event, quarter_phase, phase_revision;
#ifdef CDJ_LINK_SYNC
static struct {
    uint32_t serial, beat_index, block_quarter, block_index;
    int32_t error;
    bool active;
} link_clock;

bool tempo_link_active(void) { return link_clock.active; }

uint32_t tempo_link_cycle(unsigned beats)
{
    /* The low two beat bits come from the player. Longer cycles count local bars. */
    uint32_t phase=link_clock.block_quarter;
    if (beats==1) return phase;
    unsigned shift=beats==2?1:beats==4?2:beats==8?3:4;
    return (link_clock.block_index<<(32-shift)) | (phase>>shift);
}

void tempo_link_audio(uint32_t serial,unsigned beat,bool reacquire)
{
    if (!beat || beat>4) {
        link_clock.active=false;
        link_clock.error=0;
        return;
    }
    if (link_clock.active && serial==link_clock.serial) return;
    link_clock.serial=serial;
    /* A packet may be just before or after the local phase wrap. Avoid
       restarting the gate for small arrival jitter. Correct over one beat. */
    uint32_t nearest=link_clock.beat_index+(quarter_phase>=0x80000000u);
    bool aligned=(nearest&3u)==beat-1;
    if (!link_clock.active || reacquire || !aligned ||
        (quarter_phase>0x08000000u && quarter_phase<0xf8000000u)) {
        quarter_phase=0;
        link_clock.beat_index=beat-1;
        link_clock.error=0;
        ++phase_revision;
    } else {
        link_clock.error=(int32_t)(0u-quarter_phase);
    }
    seen_event=atomic_load_explicit(&phase_event,memory_order_relaxed);
    link_clock.active=true;
}
#endif
static void align_tick(unsigned tick)
{
    unsigned seq = atomic_load_explicit(&phase_event,memory_order_relaxed);
    atomic_store_explicit(&phase_event,((seq+32u)&~31u)|tick,memory_order_relaxed);
}
void tempo_phase_init(void)
{
    atomic_store_explicit(&phase_event,0,memory_order_relaxed);
    seen_event=quarter_phase=phase_revision=0;
#ifdef CDJ_LINK_SYNC
    link_clock.active=false;
    link_clock.serial=link_clock.beat_index=link_clock.error=0;
#endif
}
void tempo_phase_reset_audio(void) { quarter_phase=0; ++phase_revision; }
unsigned tempo_phase_revision(void) { return phase_revision; }
uint32_t tempo_phase_frames(unsigned bpm100, uint32_t *step,unsigned frames)
{
    unsigned event=atomic_load_explicit(&phase_event,memory_order_relaxed);
    if (event!=seen_event) {
        quarter_phase=(uint32_t)(((uint64_t)(event&31u)<<32)/24);
        seen_event=event;
        ++phase_revision;
    }
    *step=(uint32_t)(((uint64_t)bpm100*4294967296ull+144000000)/288000000);
    uint32_t start=quarter_phase;
#ifdef CDJ_LINK_SYNC
    if (link_clock.active) {
        link_clock.block_index=link_clock.beat_index;
        link_clock.block_quarter=start;
        /* Exponential phase correction with a half-beat time constant. The
           correction vanishes on its own even if the next packet is lost. */
        int32_t delta=(int32_t)(((int64_t)link_clock.error * *step) / 2147483648LL);
        *step=(uint32_t)((int32_t)*step+delta);
        link_clock.error-=delta*(int32_t)frames;
    }
#endif
    quarter_phase+=*step*frames;
#ifdef CDJ_LINK_SYNC
    if (link_clock.active && quarter_phase<start) ++link_clock.beat_index;
#endif
    return start;
}
uint32_t tempo_phase_block(unsigned bpm100,uint32_t *step) { return tempo_phase_frames(bpm100,step,BLOCK_FRAMES); }
#endif

void tempo_sync_init(TempoSync *clock)
{
    *clock = (TempoSync){.bpm100 = 12000};
}

static bool publish(TempoSync *clock, unsigned value)
{
    if (value < 6000) value = 6000;
    if (value > 18000) value = 18000;
    bool changed = value != clock->bpm100;
    clock->bpm100 = value;
    return changed;
}

bool tempo_measure_tap(TempoSync *clock, uint32_t now_ms)
{
    unsigned interval = now_ms - clock->last_tap_ms;
    if (clock->have_tap && interval < 200) return false;
    clock->last_tap_ms = now_ms;
    clock->have_tick = false;
    if (!clock->have_tap || interval > 1500) {
        clock->have_tap = true;
        clock->count = clock->cursor = 0;
        return false;
    }
    clock->intervals[clock->cursor] = interval;
    clock->cursor = (clock->cursor+1)%4;
    if (clock->count < 4) ++clock->count;
    unsigned sum = 0;
    for (unsigned i=0; i<clock->count; ++i) sum += clock->intervals[i];
    return publish(clock,(6000000u*clock->count + sum/2)/sum);
}

bool tempo_sync_tap(TempoSync *clock, uint32_t now_ms)
{
#ifdef XONE_SIGNATURE
    if (clock->have_tap && now_ms-clock->last_tap_ms<200) return false;
    align_tick(0);
    fx_engine_tap();
#endif
    return tempo_measure_tap(clock,now_ms);
}

bool tempo_sync_midi_byte(TempoSync *clock, uint8_t byte, uint32_t now_us)
{
#ifdef XONE_SIGNATURE
    if (byte==0xFA) {
        clock->have_tick=false;
        align_tick(0);
    }
#endif
    if (byte != 0xF8) return false;
    unsigned gap = now_us - clock->last_tick_us;
    clock->last_tick_us = now_us;
    if (!clock->have_tick || gap < 10000 || gap > 50000) {
        clock->have_tick = true;
        clock->beat_start_us = now_us;
        clock->ticks = 0;
#ifdef XONE_SIGNATURE
        align_tick(0);
#endif
        return false;
    }
#ifdef XONE_SIGNATURE
    align_tick((clock->ticks+1)%24);
#endif
    if (++clock->ticks < 24) return false;
    unsigned beat = now_us - clock->beat_start_us;
    clock->beat_start_us = now_us;
    clock->ticks = 0;
    clock->have_tap = false;
    return publish(clock,(unsigned)((6000000000ull + beat/2)/beat));
}
