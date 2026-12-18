/* Production path, including the final limiter. No internal test tap. */
#include "fx_engine.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int16_t source[BLOCK_WORDS],output[BLOCK_WORDS];
static unsigned seed;

static void process(unsigned frames)
{
    for (unsigned i=0;i<2*frames;++i) {
        seed=1664525u*seed+1013904223u;
        source[i]=(int16_t)((int)(seed>>18)-8192);
    }
    fx_engine_process_block(source,output,frames);
    for (unsigned j=0;j<2*frames;++j) assert(abs(output[j])<=32112);
}

/* Bring up the other slot in either order and replace its processor twice.
   The first processor stays on throughout. Vary the callback length too. */
static void handoff(unsigned live,unsigned tempo)
{
    fx_engine_init();
    seed=21;
    FxSeriesControl p=fx_series_controls();
    unsigned added=1-live;
    p.bank[live].requested_fx=FX_COMB;
    p.bank[added].requested_fx=FX_REVR;
    for (unsigned i=0;i<2;++i) {
        p.bank[i].global_bpm=(float)tempo;
        p.bank[i].x_norm=0.5f;
        p.bank[i].y_norm=0.6f;
    }
    p.enabled[live]=true;
    fx_series_publish(p);
    unsigned zeros=0;
    for (unsigned k=0;k<5000;++k) {
        if (k==240) p.enabled[added]=true;
        if (k==2300) p.bank[added].requested_fx=FX_PLAT;
        if (k==2600) p.bank[added].requested_fx=FX_DD7;
        if (k==3620) p.enabled[added]=false;
        if (k==3700) p.enabled[added]=true;
        if (k==240 || k==2300 || k==2600 || k==3620 || k==3700) fx_series_publish(p);
        unsigned frames=k%5?64:23;
        process(frames);
        if (k<200) continue;
        for (unsigned j=0;j<2*frames;j+=2) {
            zeros=(output[j] || output[j+1])?0:zeros+1;
            assert(zeros<48);
        }
    }
}

static void empty_capture(FxId id)
{
    fx_engine_init();
    FxSeriesControl p=fx_series_controls();
    p.enabled[0]=p.enabled[1]=true;
    p.bank[0].requested_fx=FX_SPIR;
    p.bank[1].requested_fx=id;
    p.bank[1].touch_active=true;
    fx_series_publish(p);
    memset(source,0,sizeof source);
    for (unsigned i=0;i<1400;++i) {
        if (i<950) fx_engine_process_block(source,output,BLOCK_FRAMES);
        else process(BLOCK_FRAMES);
        for (unsigned j=0;j<BLOCK_WORDS;++j) assert(output[j]==0);
    }
}

int main(void)
{
    for (unsigned bank=0;bank<2;++bank)
        for (unsigned bpm=60;bpm<=180;bpm+=60) handoff(bank,bpm);
    empty_capture(FX_ROLL);
    empty_capture(FX_FRZE);
    puts("PASS: both activation orders, live replacements, fragmented input, empty captures");
    return 0;
}
