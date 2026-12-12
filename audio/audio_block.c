#include "audio_block.h"

/* Unity through -2.50 dBFS. Above the knee use a rational tanh approximation
   with unit slope at the join and symmetric positive/negative headroom. */
int16_t audio_limit_sample(int16_t sample)
{
    int32_t magnitude = sample < 0 ? -(int32_t)sample : sample;
    const int32_t knee = 24576;
    if (magnitude <= knee) return (int16_t)sample;
    float x = (float)(magnitude - knee) / 8192.0f;
    float x2 = x * x;
    float compressed = x * (27.0f + x2) / (27.0f + 9.0f * x2);
    int32_t level = knee + (int32_t)(8192.0f * compressed + 0.5f);
    return (int16_t)(sample < 0 ? -level : level);
}

void audio_meter_block(const int16_t *input, InputWindow *window)
{
    for (unsigned i = 0; i < BLOCK_WORDS; ++i) {
        unsigned channel = i % CHANNELS;
        int32_t sample = input[i];
        int32_t magnitude = sample < 0 ? -sample : sample;
        if ((uint32_t)magnitude > window->peak[channel])
            window->peak[channel] = (uint32_t)magnitude;
        window->energy[channel] += (uint32_t)(sample * sample);
    }
    window->frames += BLOCK_FRAMES;
}

void audio_process_block(const int16_t *input, int16_t *output, InputWindow *window)
{
    audio_meter_block(input, window);
    for (unsigned i = 0; i < BLOCK_WORDS; ++i)
        output[i] = audio_limit_sample(input[i]);
}
