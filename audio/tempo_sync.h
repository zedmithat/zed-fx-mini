#pragma once
#include "audio_block.h"
#include <stdbool.h>

/* Foreground-owned clock. A future UART receiver can enqueue timestamped
   clock bytes and deliver them here from the same foreground context. */
typedef struct {
    uint32_t bpm100, last_tap_ms, last_tick_us, beat_start_us;
    unsigned intervals[4], count, cursor, ticks;
    bool have_tap, have_tick;
} TempoSync;

void tempo_sync_init(TempoSync *clock);
/* Measure only. The Club UI publishes phase and tempo together. */
bool tempo_measure_tap(TempoSync *clock, uint32_t now_ms);
bool tempo_sync_tap(TempoSync *clock, uint32_t now_ms);
bool tempo_sync_midi_byte(TempoSync *clock, uint8_t byte, uint32_t now_us);
#ifdef XONE_SIGNATURE
/* Audio-owned, unsigned Q0.32 quarter-note phase. Advance on every block. */
void tempo_phase_init(void);
void tempo_phase_reset_audio(void);
unsigned tempo_phase_revision(void);
uint32_t tempo_phase_frames(unsigned bpm100,uint32_t *step,unsigned frames);
uint32_t tempo_phase_block(unsigned bpm100, uint32_t *step);
#ifdef CDJ_LINK_SYNC
/* Audio thread only. Cycle length is a power of two from 1 to 16 beats. */
void tempo_link_audio(uint32_t serial,unsigned beat,bool reacquire);
bool tempo_link_active(void);
uint32_t tempo_link_cycle(unsigned beats);
#endif
#endif

/* Numerator in sixteenth notes, 1..16. bpm100 is in [6000,18000]. */
static inline unsigned tempo_frames(unsigned bpm100, unsigned sixteenths)
{
    return (AUDIO_RATE * 1500u * sixteenths + bpm100/2) / bpm100;
}

static inline unsigned tempo_delay_band(float x)
{
    if (x <= 0) return 0;
    if (x >= 1) return 4;
    return (unsigned)(x*5);
}

static inline unsigned tempo_delay_sixteenths(unsigned band)
{
    static const unsigned notes[5] = {2,3,4,8,16};
    return notes[band];
}
