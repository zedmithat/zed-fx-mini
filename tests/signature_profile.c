#include "signature_profile.h"
#include "signature_fx.h"
#include "dj_filter.h"
#include "beat_roll.h"
#include "stereo_reverb.h"

volatile unsigned signature_peak_cycles[8], signature_profile_done;
static int16_t burst[BLOCK_WORDS], quiet[BLOCK_WORDS];
static const int16_t silence[BLOCK_WORDS];
static unsigned input_block;
const int16_t *signature_profile_input(void)
{
    unsigned b=input_block++;
    if ((b/12000)%3==2) return silence;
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

void signature_profile_poll(unsigned blocks)
{
    static unsigned previous=~0u;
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
#ifdef XONE_CLUB_UI
        extern void club_profile_gesture(float x,float y,bool pressed);
        club_profile_gesture(x,y,(step/80)%4!=3);
#endif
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
