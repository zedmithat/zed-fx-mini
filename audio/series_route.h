#pragma once
#include "grain_fx.h"
#include <string.h>

/* Private, inlined audio-thread operations. All buffers belong to the caller. */
typedef struct {
    float wet[BLOCK_WORDS],mix[BLOCK_FRAMES],route[BLOCK_FRAMES];
} StageBlock;

/* A's wet tail and the restored B input can add above full scale.
   Compress only the excess near the rails, without attenuating quiet sums. */
static inline int16_t sum_input(float dry,float wet)
{
    float sample=dry+wet;
    if (fabsf(sample)<=30000.0f) return (int16_t)sample;
    float knee=fmaxf(30000.0f,fmaxf(fabsf(dry),fabsf(wet)));
    float over=fabsf(sample)-knee;
    if (over>0) {
        float room=32767.0f-knee;
        if (room<=0) return (int16_t)dry;
        sample=copysignf(knee+over*room/(room+over),sample);
    }
    return (int16_t)sample;
}

static inline bool flat(const float *gain,unsigned n,float value)
{
    return gain[0]==value && gain[n-1]==value;
}

#if defined(XONE_DELAY_VOICE) && defined(XONE_RETURN_TRIMS) && !defined(XONE_REFERENCE_PAIR)
#define XONE_DUB_TAPE_PAIR
/* Restore most of the second wet trim on the DD-7 branch alone. Roll off
   above -2.5 dBFS before conversion to the second slot's integer input. */
static inline int16_t dub_tape_send(int16_t sample,float route)
{
    float v=sample*(1.0f+0.8302061f*route);
    float over=fabsf(v)-24576.0f;
    if (over>0) {
        float limited=24576.0f+over*7536.0f/(7536.0f+over);
        v=copysignf(fmaxf(fabsf((float)sample),limited),v);
    }
    return (int16_t)v;
}
#endif

/* The through signal is available only at the input to the second stage. */
static inline const int16_t *series_feed(const int16_t *input,const StageBlock *a_stage,
                                         int16_t *interstage,bool accept,unsigned n,bool dub_tape)
{
    bool silent_a=flat(a_stage->mix,n,0);
    if (!silent_a && accept) {
        grain_limit_block(a_stage->wet,interstage,2*n);
#ifdef XONE_DUB_TAPE_PAIR
        if (dub_tape) for (unsigned i=0;i<n;++i) {
            float route=a_stage->route[i];
            interstage[2*i]=dub_tape_send(interstage[2*i],route);
            interstage[2*i+1]=dub_tape_send(interstage[2*i+1],route);
        }
#else
        (void)dub_tape;
#endif
        if (!flat(a_stage->route,n,1)) for (unsigned j=0;j<2*n;++j) {
            unsigned i=j/2;
            float dry=(1-a_stage->route[i])*input[j];
            interstage[j]=sum_input(dry,a_stage->mix[i]*interstage[j]);
        }
        return interstage;
    }
    return input;
}

/* This interface deliberately has no raw input argument. */
static inline void series_return(const StageBlock *a_stage,StageBlock *b_stage,
                                 int16_t *output,unsigned n)
{
    bool silent_a=flat(a_stage->mix,n,0);
    /* The dry input can reach B's input only. No dry branch feeds the DAC. */
    bool silent_b=flat(b_stage->mix,n,0);
    if (silent_a && silent_b) memset(output,0,2*n*sizeof *output);
    else if (flat(b_stage->route,n,1) || (silent_a && flat(b_stage->mix,n,1)))
        grain_limit_block(b_stage->wet,output,2*n);
    else if (silent_b && flat(a_stage->mix,n,1)) grain_limit_block(a_stage->wet,output,2*n);
    else {
        for (unsigned i=0;i<n;++i) {
            float a=a_stage->mix[i]*(1-b_stage->route[i]),b=b_stage->mix[i];
            for (unsigned j=2*i;j<2*i+2;++j)
                b_stage->wet[j]=a*a_stage->wet[j]+b*b_stage->wet[j];
        }
        grain_limit_block(b_stage->wet,output,2*n);
    }
}
