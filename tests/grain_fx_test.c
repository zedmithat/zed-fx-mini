#include "grain_fx.h"
#include "fx_pool.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int16_t in[BLOCK_WORDS];
static float out[BLOCK_WORDS];
static FxControlBus c;

static void start(FxId id,float x,float y)
{
    memset(&fx_pool,0xff,sizeof fx_pool);
    memset(&fx_pool_b,0xff,sizeof fx_pool_b);
    memset(in,0,sizeof in);
    c=(FxControlBus){.requested_fx=id,.touch_active=true,.global_bpm=120,.x_norm=x,.y_norm=y};
    fx_render_frames=BLOCK_FRAMES;
    fx_table[id].init();
    grain_controls(&c);
}

static void render(void)
{
    fx_table[c.requested_fx].process(in,out);
    for (int i=0;i<BLOCK_WORDS;++i) assert(isfinite(out[i]));
}

static void impulse(FxId id,float x,int left,int right)
{
    start(id,x,0);
    int peak[2]={0};
    for (int t=0;t<right+64;t+=64) {
        in[0]=in[1]=t==256?16000:0;
        render();
        for (int i=0;i<64;++i) for (int ch=0;ch<2;++ch) {
            if (t+i<(ch?right:left)) assert(out[2*i+ch]==0);
            if (out[2*i+ch]>12000) peak[ch]=t+i;
        }
    }
    assert(peak[0]==left && peak[1]==right);
}

static void reverse(void)
{
    /* Two consecutive impulses must emerge in reverse order. */
    for (int band=0;band<3;++band) {
        start(FX_REVR,band*0.5f,0);
        int length=12000<<band;
        for (int t=0;t<length;t+=64) {
            in[0]=t==1024?16000:0;
            in[2]=t==1024?-8000:0;
            render();
            for (int i=0;i<64;++i) {
                int n=t+i;
                if (n==length-1026) assert(out[2*i]<-7000);
                else if (n==length-1025) assert(out[2*i]>14000);
                else assert(out[2*i]==0);
                assert(out[2*i+1]==0);
            }
        }
    }
    /* A change halfway into a hop cannot move the active head. */
    start(FX_REVR,0,0);
    for (int t=0;t<12000;t+=64) {
        in[0]=t==1024?12000:0;
        if (t==9024) { c.x_norm=1; grain_controls(&c); }
        render();
        if (t==10944) assert(out[2*(10975-10944)]>11000);
    }
}

static void freeze(void)
{
    for (int rate=0;rate<3;++rate) {
        start(FX_FRZE,0.5f*rate,1);
        c.touch_active=false; grain_controls(&c);
        for (int t=0;t<FREEZE_CAP;t+=64) {
            for (int i=0;i<64;++i) in[2*i]=(int16_t)(10000*sin((t+i)*6.283185307/96));
            render();
            for (int i=0;i<128;++i) assert(out[i]==0);
        }
        memset(in,0,sizeof in);
        c.touch_active=true; grain_controls(&c);
        int edges=0;
        float last=0;
        for (int t=0;t<48000;t+=64) {
            if (t==640) { c.touch_active=false; c.hold_active=true; grain_controls(&c); }
            render();
            for (int i=0;i<64;++i) {
                if (last<=0 && out[2*i]>0) ++edges;
                last=out[2*i];
                assert(out[2*i+1]==0);
            }
        }
        assert(abs(edges-(250<<rate))<=1);
        c.hold_active=false; grain_controls(&c);
        float peak=0;
        for (int t=0;t<1024;t+=64) {
            render();
            for (int i=0;i<64;++i) {
                if (t+i>=863) assert(out[2*i]==0);
                else if (t+i>760) peak=fmaxf(peak,fabsf(out[2*i]));
            }
        }
        assert(peak>300);
    }
}

static double octave(float mix)
{
    start(FX_SHIM,mix,0.7f);
    double re=0,im=0;
    for (int t=0;t<96000;t+=64) {
        for (int i=0;i<64;++i) in[2*i]=(int16_t)(900*sin(6.283185307*(t+i)/128));
        render();
        if (t>=48000) for (int i=0;i<64;++i) {
            double phase=6.283185307*(t+i)/64;
            re+=out[2*i]*cos(phase);
            im+=out[2*i]*sin(phase);
        }
    }
    return hypot(re,im)/24000;
}

static void sweep(void)
{
    /* Three complete reverse-ring wraps, with continuous control changes.
       The public dispatcher must keep every output under the master ceiling. */
    const FxId ids[]={FX_SPIR,FX_SHIM,FX_COMB,FX_REVR,FX_FRZE};
    int16_t pcm[BLOCK_WORDS];
    unsigned rng=23;
    fx_engine_init();
    for (int k=0;k<5;++k) {
        FxControlBus control=fx_engine_controls();
        control.requested_fx=ids[k];
        control.inline_mode=true;
        int peak=0;
        for (int j=0;j<9200;++j) {
            if (!(j%32)) {
                control.touch_active=j>=128 && j%800<640;
                control.hold_active=j%1600>1400;
                control.global_bpm=j%512<256?60:180;
                control.x_norm=j<3200?1.0f:(j%480)/480.0f;
                control.y_norm=j<3200?1.0f:(j%352)/352.0f;
                FxSeriesControl pair=fx_series_controls();
                unsigned bank=(control.requested_fx==FX_SPIR || control.requested_fx==FX_REVR)?FX_BANK_A:FX_BANK_B;
                pair.focus=bank;
                pair.bank[bank]=control;
                pair.enabled[bank]=true;
                pair.enabled[1-bank]=false;
                fx_series_publish(pair);
                assert(!fx_engine_controls().inline_mode);
            }
            for (int n=0;n<BLOCK_WORDS;++n) {
                rng=rng*1664525u+1013904223u;
                in[n]=(int16_t)(rng>>16);
            }
            fx_engine_process_block(in,pcm,64);
            for (int n=0;n<BLOCK_WORDS;++n) {
                int v=abs(pcm[n]);
                assert(v<=32112);
                if (j>1000 && v>peak) peak=v;
            }
        }
        assert(peak>500);
    }
}

int main(void)
{
    fx_engine_init();
    assert(sizeof fx_pool==1536008 && sizeof fx_pool_b==1536008);
    impulse(FX_SPIR,0,1216,1216);
    impulse(FX_SPIR,1,38656,38656);
    impulse(FX_COMB,0,1456,1474);
    reverse();
    freeze();
    double plain=octave(0),shifted=octave(1);
    assert(shifted>10 && shifted>5*plain);
    sweep();
    printf("PASS: stereo offset, delay limits, reverse order and hop, freeze speeds and release, 750 Hz shimmer %.2f -> %.2f\n",plain,shifted);
    return 0;
}
