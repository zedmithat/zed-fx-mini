#pragma once
#include "series_trim.h"
#include <math.h>

/* One state for the link, not one per effect. No level detector is active
   during normal delay, modulation or reverb processing. */
typedef struct {
    float shelf1,shelf2,hp1,hp2;
} MeterLane;

typedef struct {
    FxId first,second;
    bool valid,locked;
    unsigned measured;
    float gain,target,step,correlation;
    unsigned left;
    float reference,reference_weight,loop,peak,x,y;
    MeterLane meter[2][2];
} SeriesMatch;

static SeriesMatch match;

/* Same 48 kHz weighting as the offline energy comparison. Use the unscaled
   direct-form II states only for the shelf, then high-pass in transposed form. */
static inline float match_weight(MeterLane *m,float sample)
{
    float s=sample+1.69065929f*m->shelf1-0.73248077f*m->shelf2;
    float h=1.53512486f*s-2.69169619f*m->shelf1+1.19839281f*m->shelf2;
    m->shelf2=m->shelf1;
    m->shelf1=s;
    float y=h+m->hp1;
    m->hp1=m->hp2-2*h+1.99004745f*y;
    m->hp2=h-0.99007225f*y;
    return y;
}

/* Match one captured passage, then stop measuring. No gain chasing on
   a held loop or when the source is muted. Never amplify an empty buffer. */
static inline void measure_capture(const int16_t *source,const float *wet,unsigned n,
                                   bool playing,const FxControlBus *c)
{
    if (match.locked) return;
    float ref=0,loop=0,peak=match.peak;
    for (unsigned j=0;j<2*n;++j) {
        float a=match_weight(&match.meter[0][j&1],source[j]);
        ref+=a*a;
        if (playing) {
            float b=match_weight(&match.meter[1][j&1],wet[j]);
            loop+=b*b;
            peak=fmaxf(peak,fabsf(wet[j]));
        }
    }
    /* Accumulate a finite reference even when the pad is armed for minutes. */
    float retain=1.0f-n*(1.0f/24000);
    match.reference=retain*match.reference+ref;
    match.reference_weight=retain*match.reference_weight+2*n;
    if (!playing) return;
    match.peak=peak;
    match.loop+=loop;
    match.measured+=n;
    if (match.measured<11520) return;
    match.locked=true;
    match.x=c->x_norm;
    match.y=c->y_norm;
    float ref_power=match.reference/match.reference_weight;
    float loop_power=match.loop/(2*match.measured);
    float target=1.0f;
    if (loop_power>=400 && ref_power>=400) {
        float ratio=sqrtf(ref_power/loop_power);
        /* Limit boosts to 14 dB and reserve peak room before the soft limiter. */
        float bound=fminf(5.0f,24576.0f/fmaxf(1,peak));
        target=fmaxf(0.5f,fminf(ratio,bound));
    }
    match.target=target;
    match.left=2400;
    match.step=(target-match.gain)*(1.0f/2400);
}

/* Smooth one stereo-linked correlation estimate during a live handoff.
   Bound the compensation to +3.01 dB even on opposite-polarity inputs.
   Never normalize silence or a tail whose input is already being muted. */
static inline void bridge_power(StageBlock *a,StageBlock *b,unsigned n)
{
    float aa=0,bb=0,ab=0;
    for (unsigned j=0;j<2*n;++j) {
        float x=a->wet[j],y=b->wet[j];
        aa+=x*x;
        bb+=y*y;
        ab+=x*y;
    }
    float corr=1;
    if (aa>2*n && bb>2*n)
        corr=fminf(1,fmaxf(0,ab/sqrtf(aa*bb)));
    for (unsigned i=0;i<n;++i) {
        float t=b->route[i];
        match.correlation+=0.02f*(corr-match.correlation);
        float v=2*t*(1-t)*(1-match.correlation);
        /* Polynomial approximation to 1/sqrt(1-v) on [0,0.5]. */
        float g=1+v*(0.5f+v*(0.375f+v*0.564f));
        a->wet[2*i]*=g;
        a->wet[2*i+1]*=g;
        b->wet[2*i]*=g;
        b->wet[2*i+1]*=g;
    }
}

/* Only B's return receives the pair trim. The bridge is applied after
   B has consumed its input and never changes either feedback loop. */
static inline void match_series(FxId first,const FxControlBus *second,
                                StageBlock *a,StageBlock *b,const int16_t *source,
                                unsigned n,bool playing,bool active,bool entering)
{
    FxId id=second->requested_fx;
    if (!active || flat(a->route,n,0)) {
        match.valid=false;
        return;
    }
    float fixed=pair_gain[panel_index[first]][panel_index[id]];
    if (!match.valid || first!=match.first || id!=match.second) {
        match=(SeriesMatch){.valid=true,.first=first,.second=id,.gain=fixed,.target=fixed,
                            .correlation=1};
    }
    if ((id==FX_ROLL || id==FX_FRZE) && flat(a->route,n,1)) {
        measure_capture(source,b->wet,n,playing,second);
        /* A new filter sweep or loop size invalidates the learned boost. */
        if (match.locked && match.target!=fixed &&
            (fabsf(match.x-second->x_norm)>0.06f || fabsf(match.y-second->y_norm)>0.06f)) {
            match.target=fixed;
            match.left=2400;
            match.step=(fixed-match.gain)*(1.0f/2400);
        }
    }
    if (!match.left && flat(a->route,n,1) && flat(b->route,n,1)) {
        if (match.gain!=1.0f)
            for (unsigned j=0;j<2*n;++j) b->wet[j]*=match.gain;
        return;
    }
    bool bridge=entering && flat(a->route,n,1) && !flat(b->route,n,0) && !flat(b->route,n,1);
    for (unsigned i=0;i<n;++i) {
        if (match.left) {
            match.gain+=match.step;
            if (!--match.left) match.gain=match.target;
        }
        /* Ease into the trim early, but hand off bypass tails at the
           calibrated solo level. Reversing direction uses the same curve. */
        float t=b->route[i];
        float gain=1+(match.gain-1)*a->route[i]*t*(2-t);
        b->wet[2*i]*=gain;
        b->wet[2*i+1]*=gain;
    }
    if (bridge) bridge_power(a,b,n);
}
