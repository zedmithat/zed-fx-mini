#include "club_fx.h"
#include "fx_pool.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RATE=48000 };
static int16_t input[BLOCK_WORDS],output[BLOCK_WORDS],recording[RATE*2];
static const double omega=6.283185307179586/RATE;

static FxSeriesControl select_fx(FxId id,float x,float y,float bpm)
{
    fx_engine_init();
    memset(short_pool,0xff,sizeof short_pool);
    memset(&fx_pool,0xff,sizeof fx_pool);
    FxSeriesControl p=fx_series_controls();
    p.enabled[0]=true;
    p.bank[0].requested_fx=id;
    p.bank[0].x_norm=x;
    p.bank[0].y_norm=y;
    p.bank[p.focus].global_bpm=bpm;
    fx_series_publish(p);
    return p;
}

static double level(int ch,double hz,int start,int end)
{
    double re=0,im=0;
    for (int n=start;n<end;++n) {
        double v=recording[2*n+ch];
        re+=v*cos(omega*n*hz);
        im+=v*sin(omega*n*hz);
    }
    return 2*hypot(re,im)/(end-start);
}

static void tone(FxId id,float x,float y,int hz)
{
    select_fx(id,x,y,120);
    for (int n=0;n<RATE;n+=BLOCK_FRAMES) {
        for (int j=0;j<BLOCK_FRAMES;++j) {
            int16_t s=n+j<9600 && id==FX_CRYS?0:(int16_t)(2500*sin(omega*(n+j)*hz));
            if (id==FX_CRYS && n+j>=19200) s=0;
            input[2*j]=input[2*j+1]=s;
        }
        fx_engine_process_block(input,recording+2*n,BLOCK_FRAMES);
    }
}

static void spectrum(void)
{
    for (int sign=-1;sign<=1;sign+=2) {
        tone(FX_FSHF,sign<0?0:1,0,1000);
        for (int ch=0;ch<2;++ch) {
            double wanted=level(ch,1000+50*sign,9600,RATE);
            double image=level(ch,1000-50*sign,9600,RATE);
            assert(wanted>1800 && image<wanted*0.01);
        }
    }
    assert(shift_hz(0.49f)==0 && shift_hz(0.51f)==0);
    tone(FX_MPTC,1,0,1000);
    double ratio=exp2(18.0/1200);
    for (int ch=0;ch<2;++ch) {
        double wanted=level(ch,ch?1000*ratio:1000/ratio,9600,RATE);
        assert(wanted>1800 && level(ch,1000,9600,RATE)<wanted*0.1);
    }
    tone(FX_CRYS,0,0.8f,600);
    assert(level(0,600,22500,30900)>1800);
    assert(level(0,1200,35500,42700)>800);
}

/* At 60 BPM a half-note echo must survive a two-second silent gap.
   Bypass during the first flight, then check both the echo and feedback. */
static void tail(FxId id,int period)
{
    FxSeriesControl p=select_fx(id,1,0.55f,60);
    int first=0,second=0,right=0;
    int echo=id==FX_PONG?72000+96000:period*2;
    for (int n=-1024;n<period*3;n+=BLOCK_FRAMES) {
        memset(input,0,sizeof input);
        if (!n) input[0]=input[1]=16000;
        if (n==BLOCK_FRAMES) { p.enabled[0]=false; fx_series_publish(p); }
        fx_engine_process_block(input,output,BLOCK_FRAMES);
        for (int k=0;k<BLOCK_WORDS;++k) {
            int t=n+k/2,v=abs(output[k]);
            if (t<period) assert(!v);
            if (t>=period && t<period+4800 && v>first) first=v;
            if (t==96000 && k%2) right=v;
            if (t>=echo && t<echo+4800 && v>second) second=v;
        }
    }
    printf("FX %d first %d feedback %d\n",id,first,second);
    if (id==FX_PONG) assert(right>100);
    assert(first>100 && second>50);
}

int main(void)
{
    spectrum();
    tail(FX_TERA,21600);
    tail(FX_CRYS,96000);
    tail(FX_PONG,72000);
    puts("PASS: SSB shift, stereo cents, octave, 60 BPM sparse echoes after bypass");
}
