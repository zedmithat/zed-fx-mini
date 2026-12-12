#pragma once
#include <stdint.h>

enum { AUDIO_RATE = 48000, BLOCK_FRAMES = 64, CHANNELS = 2,
       BLOCK_WORDS = BLOCK_FRAMES * CHANNELS, RING_WORDS = 2 * BLOCK_WORDS,
       CLIP_WARNING = 32000 };

/* The full engine keeps headroom through the master limiter. Standalone
   bring-up images still render directly into the 16-bit codec buffer. */
#ifdef XONE_SIGNATURE
typedef float FxRenderSample;
#else
typedef int16_t FxRenderSample;
#endif

typedef struct {
    uint32_t peak[CHANNELS];
    uint64_t energy[CHANNELS];
    uint32_t frames;
} InputWindow;

void audio_process_block(const int16_t *input, int16_t *output, InputWindow *window);
void audio_meter_block(const int16_t *input, InputWindow *window);
int16_t audio_limit_sample(int16_t sample);
