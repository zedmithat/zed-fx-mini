#include "fx_engine.h"
#include "fx_pool.h"
#include "series_route.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int16_t input[BLOCK_WORDS],output[BLOCK_WORDS];
#ifdef TEST_SERIES_TAP
/* Observe the complete second processor before pair gain and wet handoff.
   The remaining tests exercise the actual final output in the same build. */
static int16_t raw_b[BLOCK_WORDS];
void observe_second_wet(const float *wet,unsigned n)
{
    grain_limit_block(wet,raw_b,2*n);
}
#endif

static FxSeriesControl start(unsigned mask)
{
    memset(&fx_pool,0xff,sizeof fx_pool);
    memset(&fx_pool_b,0xff,sizeof fx_pool_b);
    fx_engine_init();
    FxSeriesControl p=fx_series_controls();
    assert(!p.enabled[0] && !p.enabled[1]);
    p.bank[0].requested_fx=FX_SPIR;
    p.bank[1].requested_fx=FX_COMB;
    for (int i=0;i<2;++i) {
        p.enabled[i]=(mask>>i)&1;
        p.bank[i].x_norm=0;
        p.bank[i].inline_mode=true;
    }
    fx_series_publish(p);
    p=fx_series_controls();
    assert(!p.bank[0].inline_mode && !p.bank[1].inline_mode);
    return p;
}

static void impulse(unsigned mask)
{
    /* A adds 960 frames. B adds 1200 on L and 1218 on R. */
    FxSeriesControl p=start(mask);
    int first[2]={-1,-1};
    for (int n=0;n<128;++n) {
        memset(input,0,sizeof input);
        if (n==16) input[0]=input[1]=16000;
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        for (int j=0;j<BLOCK_WORDS;++j)
            if (output[j] && first[j%2]<0) first[j%2]=n*BLOCK_FRAMES+j/2;
    }
    for (int ch=0;ch<2;++ch) {
        int expected=1024+((mask&1)?960:0)+((mask&2)?1200+18*ch:0);
        assert(first[ch]==(mask?expected:-1));
    }
    p.enabled[0]=p.enabled[1]=false;
    fx_series_publish(p);
    memset(input,0x7f,sizeof input);
    for (int n=0;n<1500;++n) {
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        if (!mask || n>=1400) for (int j=0;j<BLOCK_WORDS;++j) assert(output[j]==0);
    }
}

static void focus_test(void)
{
    static int16_t reference[128][BLOCK_WORDS];
    for (int pass=0;pass<2;++pass) {
        FxSeriesControl p=start(3);
        for (int n=0;n<128;++n) {
            if (pass && n%5==0) { p.focus^=1; fx_series_publish(p); }
            for (int j=0;j<BLOCK_WORDS;++j) input[j]=(int16_t)(n*359+j*901);
            fx_engine_process_block(input,output,BLOCK_FRAMES);
            if (!pass) memcpy(reference[n],output,sizeof output);
            else assert(!memcmp(reference[n],output,sizeof output));
        }
    }
}

static void capture_test(unsigned bank)
{
    FxSeriesControl p=start(1u<<bank);
    p.bank[bank].requested_fx=bank?FX_FRZE:FX_ROLL;
    fx_series_publish(p);
    for (int n=0;n<500;++n) {
        for (int j=0;j<BLOCK_WORDS;++j) input[j]=(int16_t)(n*179+j*199);
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        for (int j=0;j<BLOCK_WORDS;++j) assert(output[j]==0);
    }
    memset(input,0,sizeof input);
    for (int n=0;n<600;++n) {
        p.bank[bank].touch_active=n==0;
        if (n==1) p.focus=1-bank;
        p.bank[bank].hold_active=n>=1 && n<500;
        fx_series_publish(p);
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        int peak=0;
        for (int j=0;j<BLOCK_WORDS;++j) if (abs(output[j])>peak) peak=abs(output[j]);
        if (n>20 && n<510) assert(peak>50);
        if (n>=514) assert(peak==0);
    }
}

static void early_capture(void)
{
    FxSeriesControl p=start(1);
    p.bank[0].requested_fx=FX_ROLL;
    p.bank[0].hold_active=true;
    fx_series_publish(p);
    /* 120 BPM, 1/4. The whole 24,000-frame history must be available. */
    for (int n=0;n<390;++n) {
        for (int j=0;j<BLOCK_WORDS;++j) input[j]=(int16_t)(n*107+j*331);
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        if (n<375) for (int j=0;j<BLOCK_WORDS;++j) assert(output[j]==0);
        if (n==385) assert(output[5]!=0);
    }
}

static void compare_pairs(bool deck_clock)
{
#ifndef CDJ_LINK_SYNC
    (void)deck_clock;
#endif
    static const FxId a[]={FX_TAPE,FX_SPIR,FX_ROLL,FX_PLAT,FX_REVR,FX_DD7,FX_BLKH,FX_SHIM,FX_COMB,FX_FRZE,
                           FX_FSHF,FX_TERA,FX_SPRG,FX_CRYS,FX_PONG,FX_MPTC,
                           FX_GATE,FX_DUCK,FX_PLUK,FX_PHAS,FX_RESO,FX_CHOR,FX_RING,FX_VORT};
    const FxId *b=a;
    enum { BLOCKS=1250 };
    static int16_t original[BLOCKS][BLOCK_WORDS],after_a[BLOCKS][BLOCK_WORDS],expected[BLOCKS][BLOCK_WORDS];
    unsigned rng=123;
    for (int n=20;n<BLOCKS;++n) for (int j=0;j<BLOCK_WORDS;++j) {
        rng=rng*1664525u+1013904223u;
        original[n][j]=(int16_t)(rng>>16);
    }
    for (int i=0;i<24;++i) for (int j=0;j<24;++j) {
        int nonzero=0;
        for (unsigned mask=1;mask<=3;++mask) {
            FxSeriesControl p=start(mask);
            p.bank[0].requested_fx=a[i];
            p.bank[1].requested_fx=b[j];
            p.bank[0].x_norm=0.21f; p.bank[1].x_norm=0.54f;
            p.bank[0].y_norm=0.55f; p.bank[1].y_norm=0.61f;
            for (int n=0;n<BLOCKS;++n) {
                /* Arm each looper only after its upstream audio has arrived. */
                if (n==450 && (a[i]==FX_ROLL || a[i]==FX_FRZE)) p.bank[0].hold_active=true;
                if (n==800 && (b[j]==FX_ROLL || b[j]==FX_FRZE)) p.bank[1].hold_active=true;
                /* Enable B once A has completed its attack, including ROLL. */
                p.enabled[1]=mask!=1 && n>=480;
                bool publish=n==0 || n==450 || n==480 || n==800;
#ifdef CDJ_LINK_SYNC
                /* 120 BPM, 375 blocks per quarter. Start on beat 3 and cross
                   bar 1 while B is already running. Keep the original PCM. */
                if (deck_clock && n%375==0) {
                    p.link_beat=(uint8_t)(1+(2+n/375)%4);
                    p.link_reacquire=n==0;
                    ++p.link_serial;
                    publish=true;
                }
#endif
                if (publish) fx_series_publish(p);
                const int16_t *source=mask==2?after_a[n]:original[n];
#ifdef XONE_DUB_TAPE_PAIR
                /* Reference cascade: drive a standalone TAPE from the calibrated
                   interstage tap. Keep the original A output for the pre-roll. */
                int16_t shaped[BLOCK_WORDS];
                if (mask==2 && a[i]==FX_DD7 && b[j]==FX_TAPE) {
                    for (int k=0;k<BLOCK_WORDS;++k) shaped[k]=dub_tape_send(source[k],1.0f);
                    source=shaped;
                }
#endif
                fx_engine_process_block(source,
                    mask==1?after_a[n]:mask==2?expected[n]:output,BLOCK_FRAMES);
                if (mask==3) {
                    /* The transition and armed FRZE intentionally pass A's wet output. */
                    int settled=b[j]==FX_FRZE || b[j]==FX_ROLL?809:489;
#ifdef XONE_DUB_TAPE_PAIR
                    if (a[i]==FX_DD7 && b[j]==FX_TAPE) {
                        /* At 120 BPM a quarter note is exactly 375 blocks. */
                        if (n<855) assert(!memcmp(after_a[n],output,sizeof output));
                        settled=864;
                    }
#endif
#ifdef TEST_SERIES_TAP
                    if (n>=settled) assert(!memcmp(expected[n],raw_b,sizeof raw_b));
#else
                    if (n>=settled) assert(!memcmp(expected[n],output,sizeof output));
#endif
                    for (int k=0;k<BLOCK_WORDS;++k) {
                        assert(abs(output[k])<=32112);
                        if (n>=850 && output[k]) ++nonzero;
                    }
                }
            }
        }
        assert(nonzero>0);
    }
}

static void spill_routes(void)
{
    /* A left impulse is already in flight when either bank closes.
       A later right impulse probes the newly restored path. */
    for (unsigned off=0;off<2;++off) {
        FxSeriesControl p=start(3);
        int first[2]={-1,-1};
        for (int n=0;n<96;++n) {
            memset(input,0,sizeof input);
            if (n==16) input[0]=15000;
            if (n==(off?32:17)) {
                p.enabled[off]=false;
                fx_series_publish(p);
            }
            if (n==48) input[1]=17000;
            fx_engine_process_block(input,output,BLOCK_FRAMES);
            if (n==49) {
#ifdef XONE_RETURN_TRIMS
                /* The pending SPIR -> COMB echo passes two -6 dB trims.
                   Keep the same arrival sample and test both spill directions. */
                assert(abs(output[96]-3683)<=3);
#else
                assert(output[96]>5000);
#endif
            }
            for (int j=0;j<BLOCK_WORDS;++j)
                if (output[j] && first[j%2]<0) first[j%2]=n*BLOCK_FRAMES+j/2;
        }
        /* On B bypass, A's second repeat reaches the return before B's first. */
        assert(first[0]==1024+960+(off?960:1200));
        assert(first[1]==3072+(off?960:1218));
    }
}

static void spill_reference(void)
{
    /* Compare OFF under a loud send to a continuously running processor
       with a manually tapered input and digital silence after 576 frames. */
    static int16_t reference[1100][BLOCK_WORDS];
    const FxId ids[]={FX_TAPE,FX_SPIR,FX_PLAT,FX_REVR,FX_DD7,FX_BLKH,FX_SHIM,FX_COMB,
                      FX_TERA,FX_CRYS,FX_PONG,FX_DUCK,FX_RESO,FX_VORT};
    for (unsigned k=0;k<sizeof ids/sizeof ids[0];++k) {
        unsigned bank=k>=4;
        for (int pass=0;pass<2;++pass) {
            FxSeriesControl p=start(1u<<bank);
            p.bank[bank].requested_fx=ids[k];
            p.bank[bank].x_norm=k>=8?1:ids[k]==FX_SPIR?0.85f:0.1f;
            p.bank[bank].y_norm=0.4f;
            fx_series_publish(p);
            unsigned rng=3,audible=0;
            for (int n=-80;n<1100;++n) {
                if (pass && n==0) {
                    p.enabled[bank]=false;
                    fx_series_publish(p);
                }
                if (pass && n==11) {
                    p.bank[bank].x_norm=1;
                    p.bank[bank].touch_active=true;
                    p.bank[bank].hold_active=true;
                    fx_series_publish(p);
                }
                for (int j=0;j<BLOCK_WORDS;++j) {
                    rng=1664525*rng+1013904223;
                    input[j]=(int16_t)(rng>>16);
                    int remaining=575-(n*BLOCK_FRAMES+j/2);
                    if (!pass && n>=0)
                        input[j]=remaining>0?(int16_t)(input[j]*(remaining*(1.0f/576))):0;
                }
                fx_engine_process_block(input,output,BLOCK_FRAMES);
                if (n<0) continue;
                if (!pass) memcpy(reference[n],output,sizeof output);
                else for (int j=0;j<BLOCK_WORDS;++j) {
                    assert(output[j]==reference[n][j] || (!output[j] && abs(reference[n][j])<6));
                    if (n>=9 && abs(output[j])>10) ++audible;
                }
            }
            if (pass) assert(audible>0);
        }
    }
}

static void quiet_timeout(void)
{
    FxSeriesControl p=start(1);
    memset(input,0,sizeof input);
    int position=0;
    for (int i=0;i<16;++i) {
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        position+=BLOCK_FRAMES;
    }
    p.enabled[0]=false;
    p.bank[0].touch_active=true;
    fx_series_publish(p);
    assert(!fx_series_controls().bank[0].touch_active);
    /* A silent 20 ms SPIR advances exactly through mute and 100 ms of quiet. */
    for (int i=0;i<9+75;++i) {
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        position+=BLOCK_FRAMES;
    }
    assert(fx_pool.spiral[position-1][0]==0);
    fx_pool.spiral[position][0]=0.75f;
    memset(input,0x7f,sizeof input);
    for (int i=0;i<800;++i) {
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        for (int j=0;j<BLOCK_WORDS;++j) assert(!output[j]);
    }
    assert(fx_pool.spiral[position][0]==0.75f);
}

static void release_test(unsigned bank)
{
    FxSeriesControl p=start(1u<<bank);
    p.bank[bank].requested_fx=bank?FX_FRZE:FX_ROLL;
    fx_series_publish(p);
    for (int n=0;n<440;++n) {
        if (n==400) { p.bank[bank].touch_active=true; fx_series_publish(p); }
        for (int j=0;j<BLOCK_WORDS;++j) input[j]=(int16_t)(n*7919+j*133);
        fx_engine_process_block(input,output,BLOCK_FRAMES);
    }
    p.bank[bank].touch_active=false;
    fx_series_publish(p);
    int last=-1;
    for (int n=0;n<32;++n) {
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        for (int j=0;j<BLOCK_WORDS;++j) if (output[j]) last=n*BLOCK_FRAMES+j/2;
    }
    assert(last>=850 && last<864);
}

int main(void)
{
    for (unsigned mask=0;mask<4;++mask) impulse(mask);
    focus_test();
    capture_test(0);
    capture_test(1);
    early_capture();
    compare_pairs(false);
#ifdef CDJ_LINK_SYNC
    compare_pairs(true);
    puts("PASS: 576 cascades repeated on a synthetic 120 BPM player clock");
#endif
    spill_routes();
    spill_reference();
    quiet_timeout();
    release_test(0);
    release_test(1);
    puts("PASS: four routes, 576 cascades, fourteen spill references, wet-only bypass, focus, capture and 18 ms release");
    return 0;
}
