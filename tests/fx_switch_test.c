#include "fx_engine.h"
#include "fx_pool.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int16_t input[2048],output[2048],expected[2048];

static void select_fx(FxId id,bool inline_mode)
{
    FxControlBus c=fx_engine_controls();
    c.requested_fx=id; c.x_norm=0.65f; c.y_norm=0.75f;
    c.touch_active=false; c.hold_active=false; c.inline_mode=inline_mode;
    fx_engine_publish(c);
}

static void transitions(void)
{
    fx_engine_init();
    for (unsigned i=0;i<2048;++i) input[i]=8000;
    select_fx(FX_DD7,true);
    fx_engine_process_block(input,output,1024);
    assert(output[2047]==8000);
    select_fx(FX_GATE,true);
    fx_engine_process_block(input,output,256);
    for (int i=0;i<256;++i)
        assert(output[2*i]==8000*(255-i)/256 && output[2*i+1]==output[2*i]);
    fx_engine_process_block(input,output,256);
    assert(output[511]==8000);
    for (int i=1;i<256;++i) assert(output[2*i]>=output[2*i-2]);
    select_fx(FX_TAPE,true);
    fx_engine_process_block(input,output,37);
    int last=output[73];
    select_fx(FX_GATE,true);
    fx_engine_process_block(input,output,1);
    assert(output[0]>last && output[0]-last<=32);
}

static void stale_pool(void)
{
    memset(input,0,sizeof input);
    for (unsigned id=0;id<FX_COUNT;++id) {
        fx_engine_init();
        select_fx(FX_GATE,false);
        fx_engine_process_block(input,output,1024);
        memset(&fx_pool,0x7f,sizeof fx_pool);
        memset(&fx_pool_b,0x7f,sizeof fx_pool_b);
        FxControlBus c=fx_engine_controls();
        c.requested_fx=(FxId)id; c.touch_active=true; c.y_norm=0;
        /* Zero drive eliminates the deliberate bias transient. */
        fx_engine_publish(c);
        for (unsigned b=0;b<125;++b) {
            fx_engine_process_block(input,output,1024);
            for (unsigned n=0;n<2048;++n) assert(output[n]==0);
        }
    }
}

static void partitioned(void)
{
    for (unsigned i=0;i<2048;++i) input[i]=(int16_t)(20000*sin(i*0.013));
    for (unsigned pass=0;pass<2;++pass) {
        fx_engine_init();
        select_fx(FX_GATE,true);
        if (!pass) fx_engine_process_block(input,expected,1024);
        else {
            memcpy(output,input,sizeof input);
            for (unsigned i=0;i<1024;) {
                unsigned n=(i%41)+1;
                if (n>1024-i) n=1024-i;
                fx_engine_process_block(output+2*i,output+2*i,n);
                i+=n;
            }
            for (unsigned n=0;n<2048;++n) {
                if (output[n]!=expected[n]) fprintf(stderr,"sample %u: %d vs %d\n",n,output[n],expected[n]);
                assert(output[n]==expected[n]);
            }
        }
    }
    FxControlBus c=fx_engine_controls(); c.x_norm=NAN; c.global_bpm=160;
    fx_engine_publish(c);
    assert(fx_engine_controls().global_bpm==120);
}

int main(void)
{
    transitions(); stale_pool(); partitioned();
    puts("PASS: 256-frame fades, reversed request, all stale-memory entries, fragmented in-place stereo and invalid controls");
}
