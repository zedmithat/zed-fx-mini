#include "fx_engine.h"
#include "signature_fx.h"
#include "tempo_sync.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int16_t in[BLOCK_WORDS], out[BLOCK_WORDS];
static InputWindow meter;
static void run(void) { fx_engine_process_metered(in,out,&meter); }

static void setup(FxMode mode,float x,float y)
{
    fx_engine_init();
    fx_engine_select_mode(mode);
    signature_set_pad(mode,x,y,true,false);
    memset(in,0,sizeof in);
    for (unsigned b=0;b<128;++b) run();
}

static void delays(void)
{
    const float x[]={0,0.3f,0.5f,0.7f,0.9f,0,0.5f,1};
    /* The midpoint rounds to code 2048 on the 12-bit pad. */
    const unsigned at120[]={3000,6000,12000,18000,24000,960,19685,38400};
    for (unsigned bpm=60;bpm<=180;bpm+=60) {
        for (unsigned k=0;k<8;++k) {
            setup(FX_DD7_DUB,x[k],0);
            fx_engine_set_bpm((float)bpm);
            dub_set_free_time(k>=5);
            for (unsigned b=0;b<1400;++b) run();
            unsigned length=k>=5 ? at120[k] : at120[k]*120/bpm;
            unsigned first=~0u;
            for (unsigned pos=0;pos<length+64;pos+=64) {
                in[0]=in[1]=pos==0?16000:0;
                run();
                for (unsigned i=0;i<64;++i) {
                    if (out[2*i] && first==~0u) first=pos+i;
                    assert(out[2*i+1]==0);
                }
            }
            assert(first>=length-1 && first<=length+1);
        }
    }
    setup(FX_DD7_DUB,0,0.9f);
    unsigned second=0;
    for (unsigned pos=0;pos<6400;pos+=64) {
        in[0]=in[1]=pos==0?16000:0;
        run();
        for (unsigned i=0;i<64;++i) {
            if (pos+i<6000) assert(!out[2*i+1]);
            else if (abs(out[2*i+1])>500) ++second;
        }
    }
    assert(second);
}

static void freeze(float initial_x,unsigned bpm,unsigned period)
{
    setup(FX_DD7_DUB,initial_x,0.4f);
    fx_engine_set_bpm((float)bpm);
    for (unsigned b=0;b<2200;++b) {
        for (unsigned i=0;i<64;++i) {
            in[2*i]=(int16_t)(6000*sin(0.11*(64*b+i)));
            in[2*i+1]=(int16_t)(5000*cos(0.078*(64*b+i)));
        }
        run();
    }
    signature_set_pad(FX_DD7_DUB,initial_x,0.4f,false,true);
    static int16_t loop[48000][2];
    int peak[2]={0}, max_error=0;
    for (unsigned pos=0;pos<600*AUDIO_RATE;pos+=64) {
        for (unsigned i=0;i<BLOCK_WORDS;++i) in[i]=(pos&64)?20000:-20000;
        if (pos==5*AUDIO_RATE) {
            fx_engine_set_bpm(180);
            signature_set_pad(FX_DD7_DUB,0.7f,1,true,true);
        }
        run();
        for (unsigned i=0;i<64;++i) {
            unsigned t=pos+i;
            for (unsigned ch=0;ch<2;++ch) {
                int value=out[2*i+ch];
                if (t>=period*3 && t<period*4) {
                    loop[t%period][ch]=(int16_t)value;
                    if (abs(value)>peak[ch]) peak[ch]=abs(value);
                } else if (t>=period*4) {
                    int error=abs(value-loop[t%period][ch]);
                    if (error>max_error) max_error=error;
                    assert(error<=1);
                }
            }
        }
    }
    assert(peak[0]>1500 && peak[1]>1500);
    printf("Freeze: 600 s, %u frames per cycle, %u cycles, maximum stereo PCM difference %d\n",
           period,600*AUDIO_RATE/period,max_error);
    signature_set_pad(FX_DD7_DUB,0,0,false,false);
    memset(in,0,sizeof in);
    for (unsigned b=0;b<2200;++b) run();
    for (unsigned n=0;n<BLOCK_WORDS;++n) assert(!out[n]);
}

static double response(FxMode mode,float x,float y,unsigned hz)
{
    setup(mode,x,y);
    double energy=0;
    for (unsigned b=0;b<375;++b) {
        for (unsigned i=0;i<64;++i)
            in[2*i]=in[2*i+1]=(int16_t)(1000*sin(6.2831853*hz*(64*b+i)/AUDIO_RATE));
        run();
        if (b>187) for (unsigned i=0;i<64;++i) energy+=(double)out[2*i]*out[2*i];
    }
    return energy;
}

static double tail(float x,float y)
{
    setup(FX_BLACKHOLE,x,y);
    double late=0, mid=0, side=0;
    for (unsigned b=0;b<1500;++b) {
        in[0]=(b==0)?25000:0;
        if (b==1) signature_set_pad(FX_BLACKHOLE,x,y,false,false);
        run();
        for (unsigned i=0;i<64;++i) {
            if (b<30) assert(!out[2*i] && !out[2*i+1]);
            double l=out[2*i],r=out[2*i+1];
            mid+=(l+r)*(l+r); side+=(l-r)*(l-r);
            if (b>750) late+=l*l+r*r;
        }
    }
    assert(mid>1000 && side>1000);
    return late;
}

static void gater(void)
{
    const unsigned rates[]={1,2,3,4,8};
    for (unsigned k=0;k<5;++k) {
        setup(FX_GATER,(k+0.5f)/5,0.5f);
        TempoSync c;
        tempo_sync_init(&c);
        tempo_sync_tap(&c,1400);
        for (unsigned pos=0;pos<48000;pos+=64) {
            for (unsigned i=0;i<64;++i) in[2*i]=in[2*i+1]=((pos+i)&1)?6000:-6000;
            run();
            for (unsigned i=0;i<64;++i) {
                unsigned period=24000/rates[k], at=(pos+i)%period;
                if (at>155 && at<period/2-2) assert(abs(out[2*i])>4000);
                if (at>period/2+950 && at<period-2) assert(abs(out[2*i])<23);
                if (pos+i>=period && at>3 && at<125) assert(abs(out[2*i]) < 5900);
            }
        }
    }
    TempoSync c;
    tempo_sync_init(&c);
    tempo_phase_init();
    uint32_t step;
    tempo_sync_midi_byte(&c,0xFA,1000);
    for (unsigned n=0;n<=24;++n) {
        tempo_sync_midi_byte(&c,0xF8,1000+n*25000);
        assert(tempo_phase_block(10000,&step)==(uint32_t)(((uint64_t)(n%24)<<32)/24));
    }
    assert(c.bpm100==10000);
}

static void midi_gate(float y,unsigned open_frames)
{
    /* 93.75 BPM: one F8 interval is 1280 frames, exactly 20 DMA blocks. */
    setup(FX_GATER,1,y);
    fx_engine_set_bpm(93.75f);
    TempoSync clock;
    tempo_sync_init(&clock);
    tempo_sync_midi_byte(&clock,0xFA,0);
    double envelope=0;
    for (unsigned t=0;t<122880;t+=64) {
        if (t%1280==0)
            tempo_sync_midi_byte(&clock,0xF8,(uint32_t)((uint64_t)t*1000000/AUDIO_RATE));
        if (t==70144) signature_set_pad(FX_GATER,1,y,false,false);
        if (t==78080) signature_set_pad(FX_GATER,1,y,true,false);
        for (unsigned i=0;i<64;++i) in[2*i]=in[2*i+1]=(i&1)?6000:-6000;
        run();
        for (unsigned i=0;i<64;++i) {
            unsigned frame=t+i, p=frame%3840;
            if (frame>=78080 && frame<79360) p=frame-78080;
            bool on=(frame<70144 || frame>=78080) && p<open_frames;
            double alpha=1-exp(-1.0/(48000*(on?0.0015:0.0035)));
            envelope+=alpha*((on?1:0)-envelope);
            double expected=6000*(2*(1-0.013005)/(2-0.013005))*envelope;
            if (frame>30720) assert(fabs(abs(out[2*i])-expected)<100);
        }
    }
    assert(clock.bpm100==9375);
}

/* Measure one window per traversal; a centered burst alternates channels. */
static double repeat_ratio(unsigned hz,float y)
{
    setup(FX_DD7_DUB,1,y);
    double energy[2]={0};
    for (unsigned pos=0;pos<54000;pos+=64) {
        for (unsigned i=0;i<64;++i) {
            unsigned t=pos+i;
            double window=t<4096?sin(3.14159265*t/4096):0;
            in[2*i]=in[2*i+1]=(int16_t)(1200*window*window*sin(6.2831853*hz*t/48000));
        }
        run();
        for (unsigned i=0;i<64;++i) {
            unsigned t=pos+i;
            for (unsigned n=0;n<2;++n) {
                unsigned start=24000*(n+1);
                if (t>=start && t<start+5000) energy[n]+=(double)out[2*i+n]*out[2*i+n];
            }
        }
    }
    assert(energy[0]>1000);
    return sqrt(energy[1]/energy[0]);
}
static void sweep_pitch(void)
{
    setup(FX_DD7_DUB,0,0);
    dub_set_free_time(true);
    int previous=0; unsigned crossings=0;
    for (unsigned b=0;b<1200;++b) {
        if (b==600) signature_set_pad(FX_DD7_DUB,1,0,true,false);
        for (unsigned i=0;i<64;++i)
            in[2*i]=in[2*i+1]=(int16_t)(3000*sin(6.283185307*400*(64*b+i)/48000));
        run();
        for (unsigned i=0;i<64;++i) {
            int now=out[2*i];
            if (b>=610 && b<910) {
                assert(abs(now-previous)<100);
                if (previous<0 && now>=0) ++crossings;
            }
            previous=now;
        }
    }
    assert(crossings>=39 && crossings<=41);
}
static void drone(void)
{
    setup(FX_BLKH,0.8f,0.7f);
    unsigned noise=1; double energy=0;
    for (unsigned b=0;b<24000;++b) {
        if (b==1000) signature_set_pad(FX_BLKH,0.8f,0.7f,false,true);
        for (unsigned n=0;n<BLOCK_WORDS;++n) {
            noise=noise*1664525u+1013904223u;
            in[n]=b<1000?(int16_t)(noise>>18):0;
        }
        run();
        if (b>23000) for (unsigned n=0;n<BLOCK_WORDS;++n) energy+=(double)out[n]*out[n];
    }
    assert(energy>1000*BLOCK_WORDS*25);
    printf("Blackhole held tail RMS after 30 s: %.1f PCM counts\n",sqrt(energy/(999*BLOCK_WORDS)));
}
static void drive_harmonics(void)
{
    setup(FX_DRIV,0.5f,1);
    double dc=0,sine[4]={0},cosine[4]={0};
    int peak=0;
    for (unsigned b=0;b<480;++b) {
        for (unsigned i=0;i<64;++i)
            in[2*i]=in[2*i+1]=(int16_t)(13000*sin(6.283185307179586*(64*b+i)/48));
        run();
        if (b<240) continue;
        for (unsigned i=0;i<64;++i) {
            double phase=6.283185307179586*(64*b+i)/48;
            int v=out[2*i];
            dc+=v;
            if (abs(v)>peak) peak=abs(v);
            assert(v==out[2*i+1]);
            for (unsigned h=1;h<=3;++h) {
                sine[h]+=v*sin(h*phase); cosine[h]+=v*cos(h*phase);
            }
        }
    }
    double fundamental=hypot(sine[1],cosine[1]);
    assert(fabs(dc/(240*64))<1 && peak<8000);
    assert(hypot(sine[2],cosine[2])/fundamental>0.001);
    assert(hypot(sine[3],cosine[3])/fundamental>0.05);
}
int main(void)
{
    delays();
    double mid=repeat_ratio(1200,1), low=repeat_ratio(100,1), high=repeat_ratio(12000,1);
    printf("DD7 second/first repeat RMS: 100 Hz %.3f, 1.2 kHz %.3f, 12 kHz %.3f\n",low,mid,high);
    assert(low<mid*0.1 && high<mid*0.6 && mid>0.70);
    assert(repeat_ratio(300,1)<repeat_ratio(300,0)*4);
    sweep_pitch();
    drone();
    drive_harmonics();
    freeze(0,180,2000);
    freeze(1,60,48000);
    gater();
    midi_gate(0,576);
    midi_gate(1,3264);
    double short_tail=tail(0,0),long_tail=tail(1,0);
    assert(long_tail>30*(short_tail+1));
    assert(tail(1,1)>long_tail);
    assert(response(FX_DD7_DUB,0,0,40)<0.10*response(FX_DD7_DUB,0,0,1500));
    assert(response(FX_DRIVE_FILTER,0,0,35)>100*response(FX_DRIVE_FILTER,0,0,3000));
    assert(response(FX_DRIVE_FILTER,1,1,15000)>100*response(FX_DRIVE_FILTER,1,1,200));
    puts("PASS: 24 dub timings, stereo ping-pong, long freeze, low cut, diffuse decay, sculpt LP/HP, five gate divisions, MIDI phase and asymmetric edges at 15/85 percent duty");
}
