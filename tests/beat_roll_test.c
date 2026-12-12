#include "beat_roll.h"
#include "fx_engine.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int16_t input[BLOCK_WORDS], output[BLOCK_WORDS];
static InputWindow meter;
static unsigned clock_frame;

static int16_t pattern(unsigned t, unsigned ch)
{
    return (int16_t)((int)((t * (ch ? 29u : 17u) + (t >> 9)) % 12001u) - 6000);
}

static void block(void)
{
    for (unsigned i = 0; i < BLOCK_FRAMES; ++i)
        for (unsigned ch = 0; ch < CHANNELS; ++ch)
            input[i * CHANNELS + ch] = pattern(clock_frame + i, ch);
    fx_engine_process_metered(input, output, &meter);
    clock_frame += BLOCK_FRAMES;
}

typedef struct { double band,low,last,bridge; } RefFilter;
static RefFilter ref[2];
static unsigned ref_phase,ref_period;
static void check_loop(float x,unsigned period,unsigned anchor,unsigned capture,unsigned blocks,bool first,unsigned settle)
{
    beat_roll_set_pad(x,0,true);
    unsigned fade=0;
    if (first) {
        ref_phase=0;
        for (unsigned ch=0;ch<2;++ch) ref[ch]=(RefFilter){0};
    } else if (period!=ref_period) {
        ref_phase%=period; fade=128;
        for (unsigned ch=0;ch<2;++ch) ref[ch].bridge=ref[ch].last;
    }
    ref_period=period;
    double g=tan(3.14159265359*60/48000);
    for (unsigned b=0;b<blocks;++b) {
        block();
        for (unsigned i=0;i<64;++i) {
            unsigned remaining=period-ref_phase;
            for (unsigned ch=0;ch<2;++ch) {
                unsigned time=anchor+ref_phase;
                while (time>=capture) time-=96000;
                double v=pattern(time,ch);
                if (remaining<128) v+=(1-remaining/128.0)*(pattern(anchor-remaining,ch)-v);
                RefFilter *f=&ref[ch];
                double bp=(f->band+g*(v-f->low))/(1+g*(g+1.2)), lp=f->low+g*bp;
                f->band=2*bp-f->band; f->low=2*lp-f->low;
                double wet=v-lp-1.2*bp;
                if (fade) wet+=(f->bridge-wet)*fade/128.0;
                f->last=wet;
                double env=first ? fmin(1,(b*64+i+1)/96.0):1;
                if (b>=settle) assert(fabs(output[2*i+ch]-wet*env)<4);
            }
            if (fade) --fade;
            if (++ref_phase==period) ref_phase=0;
        }
    }
}

static void release(float x)
{
    beat_roll_set_pad(x, 0, false);
    block();
    block();
    block();
    for (unsigned i = 0; i < BLOCK_WORDS; ++i) assert(output[i] == 0);
}

static double hp_power(float y)
{
    fx_engine_init();
    fx_engine_select_mode(FX_ROLL);
    double energy = 0;
    for (unsigned b = 0; b < 1200; ++b) {
        if (b == 600) beat_roll_set_pad(1, y, true);
        for (unsigned i = 0; i < BLOCK_FRAMES; ++i) {
            input[2*i] = (int16_t)(8000*sin(6.283185307179586*80*(64*b+i)/48000));
            input[2*i+1] = 0;
        }
        fx_engine_process_metered(input, output, &meter);
        if (b >= 800)
            for (unsigned i = 0; i < BLOCK_FRAMES; ++i) {
                energy += (double)output[2*i] * output[2*i];
                assert(output[2*i+1] == 0);
            }
    }
    return energy;
}

int main(void)
{
    const unsigned tempos[] = {60, 120, 180};
    for (unsigned speed = 0; speed < 3; ++speed) {
        unsigned bpm = tempos[speed];
        fx_engine_init();
        fx_engine_set_bpm((float)bpm);
        fx_engine_select_mode(FX_ROLL);
        for (unsigned i=0;i<1600;++i) block();
        unsigned capture=clock_frame,anchor=capture-2880000u/bpm;
        for (unsigned band=0;band<5;++band) {
            unsigned period=2880000u/(bpm*(1u<<band));
            check_loop((float)band/5,period,anchor,capture,1504,band==0,0);
        }
        check_loop(0.21f,2880000u/(bpm*2),anchor,capture,900,false,0);
        release(1);
        for (unsigned i=0;i<1600;++i) block();

        unsigned next_period=2880000u/(bpm*16);
        /* Let the physical filter settle before comparing the new capture. */
        check_loop(1,next_period,clock_frame-next_period,clock_frame,420,true,64);
        release(1);
        fx_engine_set_inline(true);
        block(); block(); block();
        for (unsigned i = 0; i < BLOCK_WORDS; ++i) assert(input[i] == output[i]);
    }
    fx_engine_init();
    fx_engine_select_mode(FX_ROLL);
    beat_roll_set_pad(0, 0, true);
    for (unsigned b = 0; b < 1700; ++b) {
        block();
        for (unsigned i = 0; i < BLOCK_WORDS; ++i) assert(output[i] == 0);
    }
    assert(hp_power(1) < 0.005 * hp_power(0));
    puts("PASS: stereo capture, 15 tempo/division combinations, wrap, retrigger, empty history, HP, release and inline");
}
