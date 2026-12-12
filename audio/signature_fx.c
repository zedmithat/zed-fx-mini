#include "signature_fx.h"
#include "tempo_sync.h"
#include <math.h>
#include <stdatomic.h>
#include <string.h>

#ifdef STM32F746xx
#define FX_MEMORY __attribute__((section(".sdram_bss.signature"),aligned(32)))
#else
#define FX_MEMORY
#endif
enum { DUB_CAP=65536, TANK_CAP=8192, AP_CAP=512, PRESS=1u<<24, HOLD=1u<<25 };
#include "fx_pool.h"
#define dub_ring fx_pool.dub.ring
#define dub_anchor fx_pool.dub.anchor
#define dark_tank fx_pool.dark.tank
#define dark_diffuser fx_pool.dark.diffuser

static atomic_uint controls[4];
static float touch_gain, dry_gain;
static unsigned previous_word;
static const unsigned distances[4]={1973,2833,3793,4943};
static float dark_lp_table[65];
typedef struct { float band, low; } Svf;
typedef struct { float lp, bp, hp; } Response;

/* Trapezoidal SVF used by the original DJ Filter, with all three outputs. */
static inline Response svf(Svf *s,float in,float g,float k,float inv)
{
    float v=(s->band+g*(in-s->low))*inv;
    float low=s->low+g*v;
    s->band=2*v-s->band;
    s->low=2*low-s->low;
    return (Response){low,v,in-low-k*v};
}

static inline float saturate(float v)
{
    v=fmaxf(-3,fminf(3,v));
    float sq=v*v;
    return v*(27+sq)/(27+9*sq);
}

static inline float hp1(float v,float pole,float *state)
{
    *state+=pole*(v-*state);
    return v-*state;
}

static inline float ramp(float from,float to)
{
    float delta=1.0f/SIGNATURE_RAMP;
    return from<to ? fminf(from+delta,to) : fmaxf(from-delta,to);
}

unsigned signature_band(float x)
{
    return (unsigned)fminf(4,fmaxf(0,x*5));
}
unsigned dub_frames(float x,unsigned bpm100)
{
    static const unsigned thirty_seconds[]={1,2,4,6,8};
    return (AUDIO_RATE*750u*thirty_seconds[signature_band(x)]+bpm100/2)/bpm100;
}
unsigned dub_free_frames(float x) { return (unsigned)lroundf(960+37440*x); }
void dub_set_free_time(bool enabled) {
    FxControlBus c=fx_engine_controls(); c.free_time=enabled; fx_engine_publish(c);
}
float dub_feedback(float y) { return 0.10f+0.85f*y; }
float dub_highpass_hz(float y) { return 250+y*(280+120*y); }
float blackhole_feedback(float x) { return 0.78f+0.205f*x; }
float blackhole_tone(float y) { return 700*powf(6500.0f/700,y); }
float sculpt_hz(float x) {
    if (x<0.45f) return 180*powf(16000.0f/180,x/0.45f);
    if (x>0.55f) return 40*powf(112.5f,(x-0.55f)/0.45f);
    return 0;
}
static struct {
    unsigned head, age, pos, bridge;
    int delay_q14;
    bool frozen, seeding;
    float feedback, filter_g, target_g, pre_lp[2], loop_lp[2], last[2], offset[2];
    Svf filter[2];
} dub;

static struct {
    unsigned head, age;
    float gain, target_gain, damper[4], damping, cutoff, hp[4], lfo[4], depth;
    Svf pre[2];
    unsigned seed_head,seed_valid,seed_pos;
    bool held;
    float target_damping, target_cutoff;
} dark;

static struct {
    float g,k,drive,morph,target_g,target_k,target_drive,target_morph,dc[2],post[2];
    Svf filter[2];
} sculpt;
static float gate_env, duty, gater_hp[2];
static uint32_t gate_origin, gate_clock_event;
static bool gate_down;
static atomic_uint gate_meter;
unsigned gater_level(void) { return atomic_load_explicit(&gate_meter,memory_order_relaxed); }

void signature_enter(FxMode mode)
{
    previous_word=~0u;
    touch_gain=dry_gain=0;
    if (mode==FX_DD7_DUB) memset(&dub,0,sizeof dub);
    if (mode==FX_BLACKHOLE) {
        memset(&dark,0,sizeof dark);
        for (unsigned i=0;i<4;++i) dark.lfo[i]=0.19f*i;
    }
    if (mode==FX_DRIVE_FILTER) {
        memset(&sculpt,0,sizeof sculpt);
        sculpt.k=1; sculpt.drive=1;
    }
    if (mode==FX_GATER) {
        gate_env=0; duty=0.5f; gate_down=false; gate_origin=0;
        gater_hp[0]=gater_hp[1]=0;
    }
}
void signature_apply_pad(FxMode mode,float x,float y,bool pressed,bool hold)
{
    if (mode<FX_DD7_DUB || mode>FX_DRIVE_FILTER || !isfinite(x) || !isfinite(y)) return;
    unsigned px=(unsigned)lroundf(4095*fminf(1,fmaxf(0,x)));
    unsigned py=(unsigned)lroundf(4095*fminf(1,fmaxf(0,y)));
    atomic_store_explicit(&controls[mode-FX_DD7_DUB],
        px|(py<<12)|(pressed?PRESS:0)|(hold?HOLD:0),memory_order_relaxed);
}
void signature_set_pad(FxMode mode,float x,float y,bool pressed,bool hold)
{ fx_engine_set_pad(mode,x,y,pressed,hold); }
void signature_set_xy(FxMode mode,float x,float y)
{
    unsigned word=atomic_load_explicit(&controls[mode-FX_DD7_DUB],memory_order_relaxed);
    signature_set_pad(mode,x,y,(word&PRESS)!=0,(word&HOLD)!=0);
}
void signature_init(void)
{

    for (unsigned i=0;i<=64;++i) {
        float hz=blackhole_tone(i/64.0f);
        float z=1-cosf(6.2831853f*hz/AUDIO_RATE);
        dark_lp_table[i]=sqrtf(z*z+2*z)-z;
    }
    for (unsigned m=FX_DD7_DUB;m<=FX_DRIVE_FILTER;++m)
        signature_apply_pad((FxMode)m,0.5f,m==FX_DD7_DUB?0.5f:0,false,false);
}

static inline float echo(unsigned frames,unsigned ch)
{
    return dub.age>=frames ? dub_ring[(dub.head-frames)&(DUB_CAP-1)][ch] : 0;
}

/* Q14 keeps the one-pole moving to the exact sample at long delays.
   Limit large sweeps to 0.75 sample/frame to keep the read head moving forward. */
enum { DUB_UNIT=1<<14 };
static void dub_sample(const float in[2],float wet[2],int target,bool hold,float feedback)
{
    if (!dub.delay_q14) dub.delay_q14=target;
    bool freeze=hold && touch_gain==0;
    if (freeze!=dub.frozen) {
        dub.frozen=freeze;
        dub.bridge=SIGNATURE_RAMP;
        if (freeze) {
            dub.delay_q14=((dub.delay_q14+DUB_UNIT/2)/DUB_UNIT)*DUB_UNIT;
            dub.pos=0;
            dub.seeding=true;
        } else {
            memset(dub.filter,0,sizeof dub.filter);
            memset(dub.loop_lp,0,sizeof dub.loop_lp);
        }
    }
    if (!hold) {
        int delta=target-dub.delay_q14;
        int magnitude=delta<0?-delta:delta;
        int step=(magnitude+1023)/1024;
        if (step>3*DUB_UNIT/4) step=3*DUB_UNIT/4;
        dub.delay_q14+=delta<0?-step:step;
    }
    unsigned frames=(unsigned)dub.delay_q14/DUB_UNIT;
    float frac=(dub.delay_q14&(DUB_UNIT-1))*(1.0f/DUB_UNIT);
    float *write=dub_ring[dub.head&(DUB_CAP-1)];
    float delayed[2];
    for (unsigned ch=0;ch<2;++ch) {
        float v=echo(frames,ch);
        if (frac) v+=frac*(echo(frames+1,ch)-v);
        delayed[ch]=v;
        if (dub.bridge==SIGNATURE_RAMP) dub.offset[ch]=dub.last[ch]-v;
        wet[ch]=v+(float)dub.bridge*(1.0f/SIGNATURE_RAMP)*dub.offset[ch];
        dub.last[ch]=wet[ch];
    }
    if (dub.bridge) --dub.bridge;
    if (freeze) {
        /* Pure 0.998 feedback eventually decays. Restore its missing 0.002
           from the captured cycle, bypassing the color stages and live input. */
        for (unsigned ch=0;ch<2;++ch) {
            if (dub.seeding) dub_anchor[dub.pos][ch]=delayed[ch];
            float anchor=dub_anchor[dub.pos][ch];
            write[ch]=anchor+0.998f*(delayed[ch]-anchor);
        }
        if (++dub.pos==frames) {
            dub.pos=0;
            dub.seeding=false;
            dub.bridge=SIGNATURE_RAMP;
        }
    } else {
        dub.feedback+=0.0069f*(feedback-dub.feedback);
        dub.filter_g+=0.0069f*(dub.target_g-dub.filter_g);
        float g=dub.filter_g,k=1.41421356f,inv=1/(1+g*(g+k));
        float left=hp1(in[0],0.0194434f,&dub.pre_lp[0]);
        float right=hp1(in[1],0.0194434f,&dub.pre_lp[1]);
        float send[2]={0.5f*(left+right),0.5f*(left-right)};
        for (unsigned ch=0;ch<2;++ch) {
            float hp=svf(&dub.filter[ch],delayed[ch],g,k,inv).hp;
            /* Exact digital -3 dB point at 5.5 kHz for this one-pole LPF. */
            dub.loop_lp[ch]+=0.4988f*(hp-dub.loop_lp[ch]);
            unsigned dest=1-ch;
            write[dest]=touch_gain*send[dest]+saturate(1.4f*dub.feedback*dub.loop_lp[ch])/1.4f;
        }
    }
    ++dub.head;
    if (dub.age<DUB_CAP) ++dub.age;
}

/* Every diffuser and tank delay exceeds one block. Stage one lane at a time
   to avoid four-way cache conflicts with LTDC/DMA2D on the SDRAM bus. */
static void write_block(float *ring,unsigned size,const float *samples)
{
    unsigned at=dark.head&(size-1);
    unsigned first=size-at;
    if (first>FX_FRAMES) first=FX_FRAMES;
    memcpy(ring+at,samples,first*sizeof(float));
    if (first<FX_FRAMES) memcpy(ring,samples+first,(FX_FRAMES-first)*sizeof(float));
}

static void read_history(const float *ring,unsigned size,unsigned delay,float *samples,unsigned count)
{
    unsigned missing=dark.age>=delay ? 0 : delay-dark.age;
    if (missing>count) missing=count;
    if (missing) memset(samples,0,missing*sizeof(float));
    unsigned n=count-missing;
    unsigned at=(dark.head-delay+missing)&(size-1);
    unsigned first=size-at;
    if (first>n) first=n;
    if (first) memcpy(samples+missing,ring+at,first*sizeof(float));
    if (first<n) memcpy(samples+missing+first,ring,(n-first)*sizeof(float));
}

static void diffuse_block(unsigned lane,float *source)
{
    static const unsigned lengths[4]={211,293,373,499};
    float line[BLOCK_FRAMES];
    read_history(dark_diffuser[lane],AP_CAP,lengths[lane],line,FX_FRAMES);
    for (unsigned i=0;i<FX_FRAMES;++i) {
        float in=source[i], out=line[i]-0.65f*in;
        line[i]=in+0.65f*out;
        source[i]=out;
    }
    write_block(dark_diffuser[lane],AP_CAP,line);
}

static void read_modulated(unsigned lane,float *tap)
{
    static const float rate[]={0.25f,0.37f,0.29f,0.33f};
    float begin=dark.lfo[lane];
    float end=begin+FX_FRAMES*rate[lane]/AUDIO_RATE;
    if (end>=1) end-=1;
    dark.lfo[lane]=end;
    float d=dark.depth*sinf(6.2831853f*begin);
    float delta=(dark.depth*sinf(6.2831853f*end)-d)/FX_FRAMES;
    /* The excursion changes by less than one sample per block. Keep a guard
       on either side so interpolation stays continuous across integer taps. */
    unsigned base=(unsigned)(distances[lane]+d);
    float frac=distances[lane]+d-base;
    float history_block[BLOCK_FRAMES+3];
    read_history(dark_tank[lane],TANK_CAP,base+2,history_block,FX_FRAMES+3);
    for (unsigned i=0;i<FX_FRAMES;++i) {
        frac+=delta;
        unsigned at=i+2;
        float f=frac;
        if (f<0) { ++at; f+=1; }
        if (f>=1) { --at; f-=1; }
        tap[i]=history_block[at]+f*(history_block[at-1]-history_block[at]);
    }
}

static void dark_block(const int16_t *input,float *output,bool pressed,bool hold,bool inline_mode,float x)
{
    float source[2][BLOCK_FRAMES], lines[4][BLOCK_FRAMES];
    if (hold && !dark.held) dark.seed_pos=0;
    dark.held=hold;
    dark.depth+=(1-expf(-(float)FX_FRAMES/1200.0f))*(8+12*x-dark.depth);
    float target=pressed && !hold ? 1.0f:0;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        touch_gain+=fminf(1/240.0f,fmaxf(-1/240.0f,target-touch_gain));
        for (unsigned ch=0;ch<2;++ch) {
            float v=input[2*i+ch]/32768.0f;
            source[ch][i]=touch_gain*svf(&dark.pre[ch],v,0.0130907f,1.4142f,0.981656f).hp;
        }
    }
    for (unsigned k=0;k<4;++k) {
        diffuse_block(k,source[k&1]);
        read_modulated(k,lines[k]);
    }
    for (unsigned i=0;i<FX_FRAMES;++i) {
        dry_gain=ramp(dry_gain,inline_mode?1.0f:0);
        dark.damping+=0.005f*((hold?0.82f:dark.target_damping)-dark.damping);
        dark.cutoff+=0.005f*((hold?0.0026f:0.015585f)-dark.cutoff);
        dark.gain+=0.005f*((hold?0.999f:dark.target_gain)-dark.gain);
        float wet[2]={0.65f*(lines[0][i]+lines[2][i]),0.65f*(lines[1][i]+lines[3][i])};
        float inject[2]={source[0][i],source[1][i]};
        for (unsigned ch=0;ch<2;++ch) {
            output[2*i+ch]=32768.0f*(wet[ch]*(1-0.5f*dry_gain)+dry_gain*input[2*i+ch]/32768.0f);
            if (!hold) fx_pool.dark.seed[dark.seed_head][ch]=wet[ch]+0.3f*inject[ch];
            else if (dark.seed_valid) {
                /* Crossfade the captured excitation at its seam. The seed
                   replenishes interpolation and damping losses during HOLD. */
                unsigned n=dark.seed_valid, pos=dark.seed_pos;
                unsigned start=dark.seed_head-n;
                float seed=fx_pool.dark.seed[(start+pos)&8191][ch];
                unsigned fade=n>256?128:0;
                if (fade && pos>=n-fade) {
                    unsigned j=pos-(n-fade);
                    seed+=(float)j/fade*(fx_pool.dark.seed[(start+j)&8191][ch]-seed);
                }
                inject[ch]+=0.18f*seed;
            }
        }
        if (!hold) {
            dark.seed_head=(dark.seed_head+1)&8191;
            if (dark.seed_valid<8192) ++dark.seed_valid;
        } else if (dark.seed_valid && ++dark.seed_pos>=dark.seed_valid)
            dark.seed_pos=dark.seed_valid>256?128:0;
        for (unsigned k=0;k<4;++k) {
            dark.damper[k]+=dark.damping*(lines[k][i]-dark.damper[k]);
            lines[k][i]=hp1(dark.damper[k],dark.cutoff,&dark.hp[k]);
        }
        float a=lines[0][i]+lines[1][i], b=lines[0][i]-lines[1][i];
        float c=lines[2][i]+lines[3][i], d=lines[2][i]-lines[3][i];
        float l=0.25f*inject[0],r=0.25f*inject[1],gain=0.5f*dark.gain;
        lines[0][i]=l+saturate(gain*(a+c));
        lines[1][i]=r+saturate(gain*(b+d));
        lines[2][i]=r+saturate(gain*(a-c));
        lines[3][i]=-l+saturate(gain*(b-d));
    }
    for (unsigned k=0;k<4;++k) write_block(dark_tank[k],TANK_CAP,lines[k]);
    dark.head+=FX_FRAMES;
    if (dark.age<TANK_CAP) dark.age+=FX_FRAMES;
}

static void sculpt_sample(const float in[2],float wet[2])
{
    sculpt.g+=0.005f*(sculpt.target_g-sculpt.g);
    sculpt.k+=0.005f*(sculpt.target_k-sculpt.k);
    sculpt.drive+=0.005f*(sculpt.target_drive-sculpt.drive);
    sculpt.morph+=0.005f*(sculpt.target_morph-sculpt.morph);
    float g=sculpt.g,k=sculpt.k,inv=1/(1+g*(g+k));
    float bias=0.05f*(sculpt.drive-1)/11;
    float gain=1/(1+0.35f*(sculpt.drive-1));
    for (unsigned ch=0;ch<2;++ch) {
        Response f=svf(&sculpt.filter[ch],in[ch],g,k,inv);
        float m=sculpt.morph;
        float filtered=in[ch]+fabsf(m)*((m<0?f.lp:f.hp)-in[ch]);
        float driven=saturate(filtered*sculpt.drive+bias);
        float ac=hp1(driven,0.0026146f,&sculpt.dc[ch]);
        sculpt.post[ch]+=0.710f*(ac-sculpt.post[ch]);
        wet[ch]=touch_gain*gain*sculpt.post[ch];
    }
}

void signature_process(FxMode mode,unsigned bpm100,uint32_t phase,uint32_t step,
                       bool inline_mode,const int16_t *input,float *output)
{
    unsigned word=atomic_load_explicit(&controls[mode-FX_DD7_DUB],memory_order_relaxed);
    unsigned xy=word&0xffffffu;
    float x=(xy&4095)/4095.0f,y=(xy>>12)/4095.0f;
    if (xy!=previous_word) {
        if (mode==FX_DD7_DUB) dub.target_g=tanf(3.14159265f*dub_highpass_hz(y)/AUDIO_RATE);
        if (mode==FX_BLACKHOLE) {
            unsigned iy=(unsigned)(y*64), ny=iy<64?iy+1:iy;
            dark.target_gain=blackhole_feedback(x);
            dark.target_damping=dark_lp_table[iy]+(y*64-iy)*(dark_lp_table[ny]-dark_lp_table[iy]);
        }
        if (mode==FX_DRIVE_FILTER) {
            sculpt.target_g=tanf(3.14159265f*fmaxf(40,sculpt_hz(x))/AUDIO_RATE);
            sculpt.target_k=1/(1.4f+0.8f*y);
            sculpt.target_drive=1+11*y*y;
            sculpt.target_morph=x<0.45f?-1:(x>0.55f?1:0);
        }
        previous_word=xy;
    }
    if (mode==FX_BLACKHOLE) {
        dark_block(input,output,(word&PRESS)!=0,(word&HOLD)!=0,inline_mode,x);
        return;
    }
    if (mode==FX_DD7_DUB) {
        bool hold=(word&HOLD)!=0;
        bool free_time=fx_engine_controls().free_time;
        int target=(int)(free_time?dub_free_frames(x):dub_frames(x,bpm100))*DUB_UNIT;
        float feedback=dub_feedback(y);
        for (unsigned i=0;i<FX_FRAMES;++i) {
            touch_gain=ramp(touch_gain,(word&PRESS) && !hold ? 1.0f : 0);
            dry_gain=ramp(dry_gain,inline_mode?1.0f:0);
            float in[2]={input[2*i]/32768.0f,input[2*i+1]/32768.0f},wet[2];
            dub_sample(in,wet,target,hold,feedback);
            for (unsigned ch=0;ch<2;++ch)
                output[2*i+ch]=32768.0f*(wet[ch]*(1-0.5f*dry_gain)+in[ch]*dry_gain);
        }
        return;
    }
    static const unsigned rates[5]={1,2,3,4,8};
    unsigned rate=rates[signature_band(x)];
    bool down=(word&(PRESS|HOLD))!=0;
    if (mode==FX_GATER) {
        unsigned event=tempo_phase_revision();
        if (event!=gate_clock_event) gate_origin=0;
        if (down && !gate_down) gate_origin=phase;
        gate_clock_event=event;
        gate_down=down;
    }
    for (unsigned i=0;i<FX_FRAMES;++i,phase+=step) {
        touch_gain=ramp(touch_gain,down?1.0f:0);
        dry_gain=ramp(dry_gain,inline_mode?1.0f:0);
        float in[2]={input[2*i]/32768.0f,input[2*i+1]/32768.0f},wet[2];
        switch (mode) {
        case FX_DRIVE_FILTER: sculpt_sample(in,wet); break;
        default:
            duty+=0.0069f*(0.15f+0.7f*y-duty);
            float target=down && (float)((phase-gate_origin)*rate)*(1.0f/4294967296.0f)<duty ? 1:0;
            gate_env+=(target>gate_env?0.013793f:0.005935f)*(target-gate_env);
            for (unsigned ch=0;ch<2;++ch)
                wet[ch]=hp1(in[ch],0.013005f,&gater_hp[ch])*gate_env;
            break;
        }
        for (unsigned ch=0;ch<2;++ch) {
            float mix=wet[ch]*(1-0.5f*dry_gain)+in[ch]*dry_gain;
            output[2*i+ch]=mix*32768;
        }
    }
    if (mode==FX_GATER) atomic_store_explicit(&gate_meter,(unsigned)(255*gate_env),memory_order_relaxed);
}
