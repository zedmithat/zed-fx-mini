#include "dj_filter.h"
#include "fx_engine.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define PI 3.14159265358979323846
static InputWindow window;
static int16_t in[BLOCK_WORDS], out[BLOCK_WORDS];

static void run(void) { fx_engine_process_metered(in,out,&window); }

static void response(float x, float y, float hz)
{
    fx_engine_init();
    dj_filter_set_pad(x,y,true);
    double input_power=0, output_power=0;
    for (int b=0; b<750; ++b) {
        for (int i=0; i<BLOCK_FRAMES; ++i) {
            in[2*i]=(int16_t)lround(1000*sin(2*PI*hz*(b*BLOCK_FRAMES+i)/AUDIO_RATE));
            in[2*i+1]=0;
        }
        run();
        for (int i=0; i<BLOCK_FRAMES; ++i) {
            assert(out[2*i+1]==0);
            if (b>=375) {
                input_power+=(double)in[2*i]*in[2*i];
                output_power+=(double)out[2*i]*out[2*i];
            }
        }
    }
    double ratio=tan(PI*hz/AUDIO_RATE)/tan(PI*dj_filter_hz(x)/AUDIO_RATE);
    double q=0.70710678+3.29289322*y*y;
    double gain=(1+2*y)/hypot(1-ratio*ratio,ratio/q);
    assert(fabs(sqrt(output_power/input_power)-gain) < 0.004*(1+gain));
}

int main(void)
{
    assert(dj_filter_hz(0)==20 && fabsf(dj_filter_hz(1)-18000)<0.1f);
    assert(fabsf(dj_filter_hz(0.5f)-600)<0.01f);
    const float xs[]={0,0.5f,1};
    for (int i=0;i<3;++i) {
        response(xs[i],0,dj_filter_hz(xs[i]));
        response(xs[i],1,dj_filter_hz(xs[i]));
        response(xs[i],0.5f,2000);
    }
    fx_engine_init();
    for(int i=0;i<BLOCK_WORDS;++i) in[i]=12000;
    run();
    for(int i=0;i<BLOCK_WORDS;++i) assert(out[i]==0);
    dj_filter_set_pad(1,0,true);
    for(int b=0;b<80;++b) run();
    int before=out[BLOCK_WORDS-1];
    assert(abs(before-12000)<3);
    dj_filter_set_pad(1,0,false);
    run();
    assert(abs(out[0]-before)<55);
    for(int b=0;b<80;++b) run();
    assert(out[0]==0);
    fx_engine_set_inline(true);
    for(int b=0;b<80;++b) run();
    assert(out[0]==12000);

    fx_engine_init();
    fx_engine_select_filter(false);
    for(int i=0;i<BLOCK_WORDS;++i) in[i]=0;
    for(int b=0;b<64;++b) run();
    for(int b=0;b<752;++b) {
        in[0]=b==0?8000:0;
        run();
        for(int i=0;i<BLOCK_WORDS;++i)
            assert(out[i]==(b==375 && i==0?8000:0));
    }
    puts("PASS: stereo SVF response, cutoff endpoints, resonance, gate ramps, inline, Delay recall");
}
