#pragma once
#include "fx_engine.h"
#include <math.h>

void grain_tables_init(void);
void grain_enter_a(void);
void grain_enter_b(void);
unsigned grain_tail_span(FxId id);
void grain_limit_block(const float *input,int16_t *output,unsigned words);
void grain_controls(const FxControlBus *c);
void spiral_block(const int16_t *in,float *out);
void shimmer_block(const int16_t *in,float *out);
float spiral_ms(float x);
void reverse_block(const int16_t *in,float *out);
void comb_block(const int16_t *in,float *out);
void freeze_block(const int16_t *in,float *out);
unsigned reverse_band(float x);
float comb_hz(float x);
float freeze_speed(float x);
float freeze_hz(float y);
extern float half_hann[257],tanh_curve[769];
/* Interpolate tanhf on [0,6]. No libm calls in the sample loop. */
static inline float fx_saturate(float x)
{
    float p=fminf(767.9999f,fabsf(x)*128);
    unsigned i=(unsigned)p;
    float y=tanh_curve[i]+(p-i)*(tanh_curve[i+1]-tanh_curve[i]);
    return x<0?-y:y;
}

static inline float hann_rise(float u)
{
    float p=u*256;
    unsigned i=(unsigned)p;
    if (i>=256) return 1;
    return half_hann[i]+(p-i)*(half_hann[i+1]-half_hann[i]);
}

static inline float fx_hann(float phase)
{
    return hann_rise(phase<=0.5f?phase*2:(1-phase)*2);
}
