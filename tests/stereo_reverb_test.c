#include "fx_engine.h"
#include "stereo_reverb.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct { double early, late, difference, left, right; unsigned first; } Response;
static InputWindow meter;
static int16_t in[BLOCK_WORDS], out[BLOCK_WORDS];
static void run(void) { fx_engine_process_metered(in,out,&meter); }

static Response impulse(float x, float y, unsigned channel)
{
    Response r = {0};
    fx_engine_init();
    memset(in,0,sizeof in);
    stereo_reverb_set_pad(x,y,true);
    for (unsigned b=0; b<160; ++b) run();
    int previous=0;
    for (unsigned b=0; b<1100; ++b) {
        in[channel] = b==0 ? 24000 : 0;
        if (b==1) stereo_reverb_set_pad(x,y,false);
        run();
        for (unsigned i=0; i<BLOCK_FRAMES; ++i) {
            unsigned t=b*BLOCK_FRAMES+i;
            int left=out[2*i], right=out[2*i+1];
            if (!r.first && (left || right)) r.first=t;
            if (t<1500) assert(!left && !right);
            r.left += (double)left*left;
            r.right += (double)right*right;
            double energy=(double)left*left+(double)right*right;
            if (t<AUDIO_RATE/2) r.early+=energy;
            else r.late+=energy;
            if (t>AUDIO_RATE/5) {
                int diff=left-previous;
                r.difference+=(double)diff*diff;
            }
            previous=left;
        }
    }
    assert(r.left>1e6 && r.right>1e6 && r.late < r.early);
    return r;
}

int main(void)
{
    Response short_tail=impulse(0,0,0);
    Response bright=impulse(1,0,0);
    Response dark=impulse(1,1,0);
    Response right=impulse(1,0,1);
    assert(short_tail.first==1500 && right.first==2308);
    assert(bright.late > 30*(short_tail.late+1));
    assert(bright.difference > 4*dark.difference);
    /* The first tap for a left impulse sees the 150 Hz high-pass followed by
       two -0.6 direct all-pass gains. Check the first seven actual samples. */
    fx_engine_init();
    memset(in,0,sizeof in);
    stereo_reverb_set_pad(0.5f,0.5f,true);
    for (unsigned b=0; b<64; ++b) run();
    for (unsigned b=0; b<24; ++b) {
        in[0] = b==0 ? 24000 : 0;
        run();
        for (unsigned i=0; i<BLOCK_FRAMES; ++i) {
            int n=(int)(b*BLOCK_FRAMES+i)-1500;
            if (n<0 || n>6) continue;
            double pole=exp(-2*3.141592653589793*150/AUDIO_RATE);
            double h=(1+pole)*0.5*(n==0 ? 1 : -(1-pole)*pow(pole,n-1));
            double expected=24000*h*0.36*0.35*0.55;
            assert(fabs(out[2*i]-expected)<2 && fabs(out[2*i+1]+expected)<2);
        }
    }
    fx_engine_select_mode(FX_ROLL);
    for (unsigned b=0; b<4; ++b) run();
    stereo_reverb_set_pad(0.5f,0.5f,false);
    fx_engine_select_mode(FX_REVERB);
    for (unsigned b=0; b<200; ++b) {
        run();
        for (unsigned n=0; n<BLOCK_WORDS; ++n) assert(out[n]==0);
    }
    fx_engine_set_inline(true);
    for (unsigned n=0; n<BLOCK_WORDS; ++n) in[n]=1234;
    for (unsigned b=0; b<4; ++b) run();
    for (unsigned n=0; n<BLOCK_WORDS; ++n) assert(out[n]==1234);
    printf("PASS: first returns L/R %u/%u, long/short late energy %.1f, bright/dark difference energy %.1f; HP, release tail, mode reset and inline\n",
           bright.first,right.first,bright.late/(short_tail.late+1),bright.difference/dark.difference);
}
