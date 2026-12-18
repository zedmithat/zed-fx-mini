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
    uint32_t l=window->peak[0],r=window->peak[1];
    uint64_t el=window->energy[0],er=window->energy[1];
    for (unsigned i=0;i<BLOCK_WORDS;i+=2) {
        int32_t a=input[i],b=input[i+1];
        uint32_t ma=(uint32_t)(a<0?-a:a),mb=(uint32_t)(b<0?-b:b);
        if (ma>l) l=ma;
        if (mb>r) r=mb;
        el+=(uint32_t)(a*a);
        er+=(uint32_t)(b*b);
    }
    window->peak[0]=l; window->peak[1]=r;
    window->energy[0]=el; window->energy[1]=er;
    window->frames += BLOCK_FRAMES;
}

void audio_process_block(const int16_t *input, int16_t *output, InputWindow *window)
{
    audio_meter_block(input, window);
    for (unsigned i = 0; i < BLOCK_WORDS; ++i)
        output[i] = audio_limit_sample(input[i]);
}
