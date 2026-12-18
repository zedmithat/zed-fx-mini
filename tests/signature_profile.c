#include "signature_profile.h"
#include "signature_fx.h"
#include "dj_filter.h"
#include "beat_roll.h"
#include "stereo_reverb.h"

volatile unsigned signature_peak_cycles[FX_COUNT], signature_profile_done;
static int16_t burst[BLOCK_WORDS], quiet[BLOCK_WORDS];
#ifndef XONE_CLUB_UI
static const int16_t silence[BLOCK_WORDS];
#endif
static unsigned input_block;
const int16_t *signature_profile_input(void)
{
    unsigned b=input_block++;
#ifndef XONE_CLUB_UI
    if ((b/12000)%3==2) return silence;
#endif
    return b%375<70 ? burst : quiet;
}

void signature_profile_init(void)
{
    uint32_t noise=1;
    for (unsigned n=0;n<BLOCK_WORDS;++n) {
        noise=1664525u*noise+1013904223u;
        burst[n]=(int16_t)(noise>>16);
        quiet[n]=(int16_t)(burst[n]/64);
    }
}

#ifdef XONE_CLUB_UI
volatile unsigned pair_index=PROFILE_CASES,pair_peaks[PROFILE_CASES],pair_blocks[PROFILE_CASES],pair_cpu[PROFILE_CASES];
extern volatile float dsp_cpu_avg_pct;
extern void club_profile_gesture(float x,float y,bool pressed);
void signature_profile_poll(unsigned blocks)
{
    static const FxId a[]={FX_TAPE,FX_SPIR,FX_ROLL,FX_PLAT,FX_REVR};
    static const FxId b[]={FX_DD7,FX_BLKH,FX_SHIM,FX_COMB,FX_FRZE};
    static unsigned last=~0u;
    enum { WARM=2048, WINDOW=2048 };
    if (blocks<WARM || signature_profile_done) return;
    unsigned elapsed=blocks-WARM,step=elapsed/16;
    if (step==last) return;
    last=step;
    unsigned pass=elapsed/WINDOW,k=elapsed%WINDOW;
    if (pass>=PROFILE_CASES) { pair_index=PROFILE_CASES; signature_profile_done=1; return; }
    static const FxId extra[][2]={
        {FX_FSHF,FX_DD7},{FX_TERA,FX_DD7},{FX_SPRG,FX_DD7},{FX_CRYS,FX_DD7},
        {FX_PONG,FX_DD7},{FX_MPTC,FX_DD7},{FX_TERA,FX_SHIM},{FX_CRYS,FX_BLKH},
        {FX_FSHF,FX_SPRG},{FX_FSHF,FX_BLKH},{FX_SPRG,FX_BLKH},{FX_SHIM,FX_SHIM},
        {FX_BLKH,FX_BLKH},
        /* Keep the 38 historical cases in order before the four-page sweep. */
        {FX_VORT,FX_GATE},{FX_PONG,FX_GATE},{FX_BLKH,FX_GATE},{FX_GATE,FX_GATE},
        {FX_DUCK,FX_BLKH},{FX_FRZE,FX_PLUK},{FX_PLUK,FX_RESO},{FX_PHAS,FX_CHOR},
        {FX_RING,FX_DUCK},{FX_RESO,FX_BLKH},{FX_VORT,FX_BLKH},{FX_CHOR,FX_CHOR},
        {FX_PHAS,FX_PHAS},{FX_VORT,FX_VORT}
    };
    _Static_assert(sizeof extra/sizeof extra[0]+25==PROFILE_CASES,"Profile count");
    unsigned index=pass;
    FxSeriesControl p=fx_series_controls();
    if (pass<12 || pass>=37) {
        unsigned e=pass<12?pass:pass-25;
        p.bank[0].requested_fx=extra[e][0];
        p.bank[1].requested_fx=extra[e][1];
    } else {
        unsigned n=pass-12,row=n/5,col=(n+row)%5;
        index=12+row*5+col;
        p.bank[0].requested_fx=a[row]; p.bank[1].requested_fx=b[col];
    }
    for (unsigned i=0;i<2;++i) {
        /* Keep the original sweep, then spill A, B and both together. */
        p.enabled[i]=k<1536 || (i==1 && k<1648) || (i==0 && k>=1648 && k<1760)
                      || (k>=1760 && k<1872);
        if (pass<6 && i==1) p.enabled[i]=false;
        FxControlBus *c=&p.bank[i];
        c->x_norm=k<640?0.5f:((step*(i?37:17))%101)*0.01f;
        c->y_norm=k<640?1.0f:((step*(i?13:31))%101)*0.01f;
        c->global_bpm=k<1024?180:60;
        c->hold_active=(k>=768 && k<1120) || (k>=1808 && k<1872);
        c->touch_active=k>=256 && k<1920;
        c->free_time=false;
    }
    pair_index=k<32?PROFILE_CASES:index;
    fx_series_publish(p);
    if (k>=256) {
        unsigned cpu=(unsigned)(dsp_cpu_avg_pct+0.5f);
        if (cpu>pair_cpu[index]) pair_cpu[index]=cpu;
    }
    club_profile_gesture((step*47%101)*0.01f,(step*31%101)*0.01f,true);
}
#else
void signature_profile_poll(unsigned blocks)
{
    static unsigned previous=~0u;
    /* Allow the panel to boot, then exercise live feedback, grain changes,
       capture, release and latch before running the original stress suite. */
    enum { START=2048, WINDOW=3072, END=START+5*WINDOW };
    if (blocks<START) return;
    if (blocks<END) {
        unsigned n=blocks-START,step=n/16;
        if (previous==step+131072) return;
        previous=step+131072;
        unsigned k=n%WINDOW;
        FxControlBus c=fx_engine_controls();
        c.requested_fx=(FxId)(FX_SPIR+n/WINDOW);
        c.x_norm=k<1536?1.0f:((step*17)%101)*0.01f;
        c.y_norm=k<1536?1.0f:((step*23)%101)*0.01f;
        c.touch_active=k>=128 && k%768<640;
        c.hold_active=k>=1800 && k<2300;
        c.global_bpm=k<1536?60:180;
        fx_engine_publish(c);
        return;
    }
    blocks-=END;
    if (blocks>=6144 && blocks<30144) {
        unsigned step=(blocks-6144)/16;
        if (previous==step+32768) return;
        previous=step+32768;
        bool hold=(step%190)>=110;
        float x=(float)((step*37)%251)/250, y=(float)((step*19)%251)/250;
        FxControlBus c=fx_engine_controls();
        c.requested_fx=FX_DD7; c.x_norm=x; c.y_norm=y;
        c.touch_active=step%7!=0; c.hold_active=hold;
        c.global_bpm=(step/31)%2?180:60; c.free_time=(step/67)%2!=0;
        fx_engine_publish(c);
        return;
    }
    if (blocks>=30144 && blocks<190144) {
        unsigned step=blocks/8;
        if (previous==step+65536) return;
        previous=step+65536;
        fx_engine_select_mode(FX_BLACKHOLE);
        float x=(float)((step*17)%251)/250, y=(float)((step*31)%251)/250;
        signature_set_pad(FX_BLACKHOLE,x,y,(step/80)%4!=3,false);
        return;
    }
    unsigned segment=blocks/96;
    if (segment==previous || signature_profile_done) return;
    previous=segment;
    /* All eight modes; eight gestures per mode, including Freeze and
       control extremes. Keep the output ring silent throughout the test. */
    if (segment>=64) { signature_profile_done=1; return; }
    FxMode mode=(FxMode)(segment/8);
    unsigned gesture=segment%8;
    float x=(gesture%5)*0.25f,y=(gesture%3)*0.5f;
    FxControlBus c=fx_engine_controls();
    c.requested_fx=mode; c.global_bpm=gesture<4?180:60;
    c.inline_mode=(gesture&1)!=0;
    c.x_norm=x; c.y_norm=y; c.touch_active=gesture!=7; c.hold_active=gesture==5;
    fx_engine_publish(c);
}
#endif
