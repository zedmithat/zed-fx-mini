#include "latency_probe.h"
#include "audio_block.h"
#include <string.h>

enum { TRIALS = 8, TRIAL_FRAMES = 1024, CHIPS = 63, AMPLITUDE = 4096 };
_Static_assert(TRIAL_FRAMES % BLOCK_FRAMES == 0, "Complete records at block boundaries");

/* SWD writes 1 to arm. State 2 is recording, 3 is complete. */
volatile uint32_t latency_state;
/* Actual transmitted pilot, received L and received R, aligned to the same
   production callback frame index. Keep data immutable after completion. */
#if defined(SIGNATURE_BOARD_PROFILE) && !defined(_MSC_VER)
__attribute__((section(".profile_capture"),aligned(32)))
#endif
volatile int16_t latency_capture[TRIALS][TRIAL_FRAMES][3];

void latency_probe(const int16_t *input, int16_t *output)
{
    static unsigned trial, offset, lfsr;
    static const unsigned phases[] = {0, 17, 37, 63};
    memset(output, 0, BLOCK_WORDS * sizeof(*output));
    if (latency_state == 1) {
        offset = trial = 0;
        latency_state = 2;
    }
    if (latency_state != 2) return;
    const unsigned start = 128 + phases[trial / 2];
    for (unsigned i = 0; i < BLOCK_FRAMES; ++i) {
        unsigned frame = offset + i;
        int16_t pilot = 0;
        if (frame == start) lfsr = 1;
        if (frame >= start && frame < start + 2 * CHIPS) {
            pilot = (lfsr & 1) ? AMPLITUDE : -AMPLITUDE;
            if ((frame - start) & 1)
                lfsr = (lfsr >> 1) | (((lfsr ^ (lfsr >> 1)) & 1) << 5);
        }
        output[2*i + trial % 2] = pilot;
        latency_capture[trial][frame][0] = pilot;
        latency_capture[trial][frame][1] = input[2*i];
        latency_capture[trial][frame][2] = input[2*i+1];
    }
    offset += BLOCK_FRAMES;
    if (offset == TRIAL_FRAMES) {
        offset = 0;
        if (++trial == TRIALS) latency_state = 3;
    }
}
