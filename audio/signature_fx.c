#include "signature_fx.h"
#include "tempo_sync.h"
#include <math.h>
#include <stdatomic.h>
#include <string.h>

enum { DUB_CAP=65536, TANK_CAP=8192, AP_CAP=512, PRESS=1u<<24, HOLD=1u<<25 };
#include "fx_pool.h"
#define dub_ring FX_MEMORY->dub.ring
#define dub_anchor FX_MEMORY->dub.anchor
#define dark_tank FX_MEMORY->dark.tank
#define dark_diffuser FX_SHORT.diffuser

static struct {
    atomic_uint controls[4];
    float touch_gain,dry_gain;
    unsigned previous_word;
} color_state[2];
#define color color_state[FX_SLOT]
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
#ifdef XONE_DELAY_VOICE
    int velocity_q14;
#endif
    bool frozen, seeding;
    float feedback, filter_g, target_g, pre_lp[2], loop_lp[2], last[2], offset[2];
    Svf filter[2];
} dub_state[2];

static struct {
    unsigned head, age;
    float gain, target_gain, damper[4], damping, cutoff, hp[4], lfo[4], last_sin[4], depth;
    Svf pre[2];
    unsigned seed_head,seed_valid,seed_pos;
    bool held;
    float target_damping, target_cutoff;
} dark_state[2];

static struct {
    float g,k,drive,morph,target_g,target_k,target_drive,target_morph,dc[2],post[2];
    Svf filter[2];
} sculpt;
typedef struct {
    float env, duty, hp[2];
    uint32_t origin, event;
    bool down;
} GateState;
static GateState gates[2];
static atomic_uint gate_meter;
unsigned gater_level(void) { return atomic_load_explicit(&gate_meter,memory_order_relaxed); }

void signature_enter(FxMode mode)
{
    color.previous_word=~0u;
    color.touch_gain=color.dry_gain=0;
    if (mode==FX_DD7_DUB) memset(&dub_state[FX_SLOT],0,sizeof dub_state[FX_SLOT]);
    if (mode==FX_BLACKHOLE) {
        memset(&dark_state[FX_SLOT],0,sizeof dark_state[FX_SLOT]);
        for (unsigned i=0;i<4;++i) dark_state[FX_SLOT].lfo[i]=0.19f*i;
    }
    if (mode==FX_DRIVE_FILTER) {
        memset(&sculpt,0,sizeof sculpt);
        sculpt.k=1; sculpt.drive=1;
    }
    if (mode==FX_GATER) {
        gates[FX_SLOT]=(GateState){.duty=0.5f};
    }
}
void signature_apply_pad(FxMode mode,float x,float y,bool pressed,bool hold)
{
    if (mode<FX_DD7_DUB || mode>FX_DRIVE_FILTER || !isfinite(x) || !isfinite(y)) return;
    unsigned px=(unsigned)lroundf(4095*fminf(1,fmaxf(0,x)));
    unsigned py=(unsigned)lroundf(4095*fminf(1,fmaxf(0,y)));
    atomic_store_explicit(&color.controls[mode-FX_DD7_DUB],
        px|(py<<12)|(pressed?PRESS:0)|(hold?HOLD:0),memory_order_relaxed);
}
void signature_set_pad(FxMode mode,float x,float y,bool pressed,bool hold)
{ fx_engine_set_pad(mode,x,y,pressed,hold); }
void signature_set_xy(FxMode mode,float x,float y)
{
    unsigned word=atomic_load_explicit(&color.controls[mode-FX_DD7_DUB],memory_order_relaxed);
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
    return dub_state[FX_SLOT].age>=frames ? dub_ring[(dub_state[FX_SLOT].head-frames)&(DUB_CAP-1)][ch] : 0;
}

/* Q14 keeps the one-pole moving to the exact sample at long delays.
   Limit large sweeps to 0.75 sample/frame to keep the read head moving forward. */
enum { DUB_UNIT=1<<14 };
unsigned dub_tail_span(void)
{
    return (unsigned)(dub_state[FX_SLOT].delay_q14+DUB_UNIT-1)/DUB_UNIT;
}
static void dub_sample(const float in[2],float wet[2],int target,bool hold,float feedback)
{
    if (!dub_state[FX_SLOT].delay_q14) dub_state[FX_SLOT].delay_q14=target;
    bool freeze=hold && color.touch_gain==0;
    if (freeze!=dub_state[FX_SLOT].frozen) {
        dub_state[FX_SLOT].frozen=freeze;
        dub_state[FX_SLOT].bridge=SIGNATURE_RAMP;
        if (freeze) {
            dub_state[FX_SLOT].delay_q14=((dub_state[FX_SLOT].delay_q14+DUB_UNIT/2)/DUB_UNIT)*DUB_UNIT;
            dub_state[FX_SLOT].pos=0;
            dub_state[FX_SLOT].seeding=true;
        } else {
            memset(dub_state[FX_SLOT].filter,0,sizeof dub_state[FX_SLOT].filter);
            memset(dub_state[FX_SLOT].loop_lp,0,sizeof dub_state[FX_SLOT].loop_lp);
        }
    }
#ifdef XONE_DELAY_VOICE
    /* Stop the transport immediately on latch, including the input ramp. */
    if (hold) dub_state[FX_SLOT].velocity_q14=0;
#endif
    if (!hold) {
        int delta=target-dub_state[FX_SLOT].delay_q14;
        int magnitude=delta<0?-delta:delta;
        int step=(magnitude+1023)/1024;
        if (step>3*DUB_UNIT/4) step=3*DUB_UNIT/4;
#ifdef XONE_DELAY_VOICE
        /* Slew read speed as well as time. Full travel takes at least 16 ms. */
        int speed=dub_state[FX_SLOT].velocity_q14;
        int accel=(delta<0?-step:step)-speed;
        speed+=accel>16?16:(accel<-16?-16:accel);
        dub_state[FX_SLOT].velocity_q14=speed;
        dub_state[FX_SLOT].delay_q14+=speed;
#else
        dub_state[FX_SLOT].delay_q14+=delta<0?-step:step;
#endif
    }
    unsigned frames=(unsigned)dub_state[FX_SLOT].delay_q14/DUB_UNIT;
    float frac=(dub_state[FX_SLOT].delay_q14&(DUB_UNIT-1))*(1.0f/DUB_UNIT);
    float *write=dub_ring[dub_state[FX_SLOT].head&(DUB_CAP-1)];
    float delayed[2];
#ifdef XONE_DELAY_VOICE
    _Static_assert(sizeof FX_SHORT.dub_preroll / sizeof FX_SHORT.dub_preroll[0] == SIGNATURE_RAMP,
                   "Freeze splice must fit the per-slot scratch area");
    /* Save one pre-roll sample per frame, never copy a whole loop in the IRQ.
       End the audible cycle at the sample just before the locked attack. */
    unsigned pos=dub_state[FX_SLOT].pos;
    if (freeze && dub_state[FX_SLOT].seeding && pos<SIGNATURE_RAMP) {
        FX_SHORT.dub_preroll[pos][0]=echo(frames+SIGNATURE_RAMP,0);
        FX_SHORT.dub_preroll[pos][1]=echo(frames+SIGNATURE_RAMP,1);
    }
    unsigned splice=pos+SIGNATURE_RAMP-frames;
    float blend=0;
    if (freeze && splice<SIGNATURE_RAMP) {
        float u=(splice+1)*(1.0f/SIGNATURE_RAMP);
        blend=u*u*(3-2*u);
    }
#endif
    for (unsigned ch=0;ch<2;++ch) {
        float v=echo(frames,ch);
        if (frac) v+=frac*(echo(frames+1,ch)-v);
        delayed[ch]=v;
#ifdef XONE_DELAY_VOICE
        /* Output-only splice: no progressive fading of the stored cycle. */
        if (blend>0) v+=blend*(FX_SHORT.dub_preroll[splice][ch]-v);
#endif
        if (dub_state[FX_SLOT].bridge==SIGNATURE_RAMP) dub_state[FX_SLOT].offset[ch]=dub_state[FX_SLOT].last[ch]-v;
        wet[ch]=v+(float)dub_state[FX_SLOT].bridge*(1.0f/SIGNATURE_RAMP)*dub_state[FX_SLOT].offset[ch];
        dub_state[FX_SLOT].last[ch]=wet[ch];
    }
    if (dub_state[FX_SLOT].bridge) --dub_state[FX_SLOT].bridge;
    if (freeze) {
        /* Pure 0.998 feedback eventually decays. Restore its missing 0.002
           from the captured cycle, bypassing the color stages and live input. */
        for (unsigned ch=0;ch<2;++ch) {
            if (dub_state[FX_SLOT].seeding) dub_anchor[dub_state[FX_SLOT].pos][ch]=delayed[ch];
            float anchor=dub_anchor[dub_state[FX_SLOT].pos][ch];
            write[ch]=anchor+0.998f*(delayed[ch]-anchor);
        }
        if (++dub_state[FX_SLOT].pos==frames) {
            dub_state[FX_SLOT].pos=0;
            dub_state[FX_SLOT].seeding=false;
#ifndef XONE_DELAY_VOICE
            dub_state[FX_SLOT].bridge=SIGNATURE_RAMP;
#endif
        }
    } else {
        dub_state[FX_SLOT].feedback+=0.0069f*(feedback-dub_state[FX_SLOT].feedback);
        dub_state[FX_SLOT].filter_g+=0.0069f*(dub_state[FX_SLOT].target_g-dub_state[FX_SLOT].filter_g);
        float g=dub_state[FX_SLOT].filter_g,k=1.41421356f,inv=1/(1+g*(g+k));
        float left=hp1(in[0],0.0194434f,&dub_state[FX_SLOT].pre_lp[0]);
        float right=hp1(in[1],0.0194434f,&dub_state[FX_SLOT].pre_lp[1]);
        float send[2]={0.5f*(left+right),0.5f*(left-right)};
#ifdef XONE_DELAY_VOICE
        /* Close the feedback bandwidth and soften loud peaks as regeneration rises. */
        float regen=dub_state[FX_SLOT].feedback;
        float pole=0.4988f-0.085f*regen*regen;
        float drive=1.25f+regen*regen;
        float compensate=1.0f/drive;
#endif
        for (unsigned ch=0;ch<2;++ch) {
            float hp=svf(&dub_state[FX_SLOT].filter[ch],delayed[ch],g,k,inv).hp;
#ifdef XONE_DELAY_VOICE
            dub_state[FX_SLOT].loop_lp[ch]+=pole*(hp-dub_state[FX_SLOT].loop_lp[ch]);
            float loop=saturate(drive*regen*dub_state[FX_SLOT].loop_lp[ch])*compensate;
            write[1-ch]=color.touch_gain*send[1-ch]+loop;
#else
            /* Exact digital -3 dB point at 5.5 kHz for this one-pole LPF. */
            dub_state[FX_SLOT].loop_lp[ch]+=0.4988f*(hp-dub_state[FX_SLOT].loop_lp[ch]);
            unsigned dest=1-ch;
            write[dest]=color.touch_gain*send[dest]+saturate(1.4f*dub_state[FX_SLOT].feedback*dub_state[FX_SLOT].loop_lp[ch])/1.4f;
#endif
        }
    }
    ++dub_state[FX_SLOT].head;
    if (dub_state[FX_SLOT].age<DUB_CAP) ++dub_state[FX_SLOT].age;
}

/* Every diffuser and tank delay exceeds one block. Stage one lane at a time
   to avoid four-way cache conflicts with LTDC/DMA2D on the SDRAM bus. */
static void write_block(float *ring,unsigned size,const float *samples)
{
    unsigned at=dark_state[FX_SLOT].head&(size-1);
    unsigned first=size-at;
    if (first>FX_FRAMES) first=FX_FRAMES;
    memcpy(ring+at,samples,first*sizeof(float));
    if (first<FX_FRAMES) memcpy(ring,samples+first,(FX_FRAMES-first)*sizeof(float));
}

static void read_history(const float *ring,unsigned size,unsigned delay,float *samples,unsigned count)
{
    unsigned missing=dark_state[FX_SLOT].age>=delay ? 0 : delay-dark_state[FX_SLOT].age;
    if (missing>count) missing=count;
    if (missing) memset(samples,0,missing*sizeof(float));
    unsigned n=count-missing;
    unsigned at=(dark_state[FX_SLOT].head-delay+missing)&(size-1);
    unsigned first=size-at;
    if (first>n) first=n;
    if (first) memcpy(samples+missing,ring+at,first*sizeof(float));
    if (first<n) memcpy(samples+missing+first,ring,(n-first)*sizeof(float));
}

static void diffuse_block(unsigned lane,float *source)
{
    static const unsigned lengths[4]={211,293,373,499};
    /* The short all-pass histories are private to this slot in DTCM. */
    float *line=dark_diffuser[lane];
    unsigned head=dark_state[FX_SLOT].head,delay=lengths[lane],age=dark_state[FX_SLOT].age;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        float tap=age+i<delay?0:line[(head+i-delay)&(AP_CAP-1)];
        float in=source[i],out=tap-0.65f*in;
        line[(head+i)&(AP_CAP-1)]=in+0.65f*out;
        source[i]=out;
    }
}

static void read_modulated(unsigned lane,float *tap)
{
    static const float rate[]={0.25f,0.37f,0.29f,0.33f};
    float begin=dark_state[FX_SLOT].lfo[lane];
    float end=begin+FX_FRAMES*rate[lane]/AUDIO_RATE;
    if (end>=1) end-=1;
    dark_state[FX_SLOT].lfo[lane]=end;
    float start_sin=dark_state[FX_SLOT].age ? dark_state[FX_SLOT].last_sin[lane] : sinf(6.2831853f*begin);
    float end_sin=sinf(6.2831853f*end);
    dark_state[FX_SLOT].last_sin[lane]=end_sin;
    float d=dark_state[FX_SLOT].depth*start_sin;
    float delta=(dark_state[FX_SLOT].depth*end_sin-d)/FX_FRAMES;
    /* The excursion changes by less than one sample per block. Keep a guard
       on either side so interpolation stays continuous across integer taps. */
    unsigned base=(unsigned)(distances[lane]+d);
    float frac=distances[lane]+d-base;
    float history_block[BLOCK_FRAMES+3];
    read_history(dark_tank[lane],TANK_CAP,base+2,history_block,FX_FRAMES+3);
    /* Test the whole block once when no tap can cross an integer boundary. */
    float span=fabsf(delta)*FX_FRAMES+0.0001f;
    if (frac>span && frac<1-span) {
        for (unsigned i=0;i<FX_FRAMES;++i) {
            frac+=delta;
            tap[i]=history_block[i+2]+frac*(history_block[i+1]-history_block[i+2]);
        }
        return;
    }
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
#ifdef XONE_CLUB_UI
    (void)inline_mode;
#endif
    float source[2][BLOCK_FRAMES], lines[4][BLOCK_FRAMES];
    if (hold && !dark_state[FX_SLOT].held) dark_state[FX_SLOT].seed_pos=0;
    dark_state[FX_SLOT].held=hold;
    dark_state[FX_SLOT].depth+=(1-expf(-(float)FX_FRAMES/1200.0f))*(8+12*x-dark_state[FX_SLOT].depth);
    float target=pressed && !hold ? 1.0f:0;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        color.touch_gain+=fminf(1/240.0f,fmaxf(-1/240.0f,target-color.touch_gain));
        for (unsigned ch=0;ch<2;++ch) {
            float v=input[2*i+ch]/32768.0f;
            source[ch][i]=color.touch_gain*svf(&dark_state[FX_SLOT].pre[ch],v,0.0130907f,1.4142f,0.981656f).hp;
        }
    }
    for (unsigned k=0;k<4;++k) {
        diffuse_block(k,source[k&1]);
        read_modulated(k,lines[k]);
    }
    for (unsigned i=0;i<FX_FRAMES;++i) {
#ifndef XONE_CLUB_UI
        color.dry_gain=ramp(color.dry_gain,inline_mode?1.0f:0);
#endif
        dark_state[FX_SLOT].damping+=0.005f*((hold?0.82f:dark_state[FX_SLOT].target_damping)-dark_state[FX_SLOT].damping);
        dark_state[FX_SLOT].cutoff+=0.005f*((hold?0.0026f:0.015585f)-dark_state[FX_SLOT].cutoff);
        dark_state[FX_SLOT].gain+=0.005f*((hold?0.999f:dark_state[FX_SLOT].target_gain)-dark_state[FX_SLOT].gain);
        float wet[2]={0.65f*(lines[0][i]+lines[2][i]),0.65f*(lines[1][i]+lines[3][i])};
        float inject[2]={source[0][i],source[1][i]};
        for (unsigned ch=0;ch<2;++ch) {
#ifdef XONE_CLUB_UI
            output[2*i+ch]=32768.0f*wet[ch];
#else
            output[2*i+ch]=32768.0f*(wet[ch]*(1-0.5f*color.dry_gain)+color.dry_gain*input[2*i+ch]/32768.0f);
#endif
            if (!hold) FX_MEMORY->dark.seed[dark_state[FX_SLOT].seed_head][ch]=wet[ch]+0.3f*inject[ch];
            else if (dark_state[FX_SLOT].seed_valid) {
                /* Crossfade the captured excitation at its seam. The seed
                   replenishes interpolation and damping losses during HOLD. */
                unsigned n=dark_state[FX_SLOT].seed_valid, pos=dark_state[FX_SLOT].seed_pos;
                unsigned start=dark_state[FX_SLOT].seed_head-n;
                float seed=FX_MEMORY->dark.seed[(start+pos)&8191][ch];
                unsigned fade=n>256?128:0;
                if (fade && pos>=n-fade) {
                    unsigned j=pos-(n-fade);
                    seed+=(float)j/fade*(FX_MEMORY->dark.seed[(start+j)&8191][ch]-seed);
                }
                inject[ch]+=0.18f*seed;
            }
        }
        if (!hold) {
            dark_state[FX_SLOT].seed_head=(dark_state[FX_SLOT].seed_head+1)&8191;
            if (dark_state[FX_SLOT].seed_valid<8192) ++dark_state[FX_SLOT].seed_valid;
        } else if (dark_state[FX_SLOT].seed_valid && ++dark_state[FX_SLOT].seed_pos>=dark_state[FX_SLOT].seed_valid)
            dark_state[FX_SLOT].seed_pos=dark_state[FX_SLOT].seed_valid>256?128:0;
        for (unsigned k=0;k<4;++k) {
            dark_state[FX_SLOT].damper[k]+=dark_state[FX_SLOT].damping*(lines[k][i]-dark_state[FX_SLOT].damper[k]);
            lines[k][i]=hp1(dark_state[FX_SLOT].damper[k],dark_state[FX_SLOT].cutoff,&dark_state[FX_SLOT].hp[k]);
        }
        float a=lines[0][i]+lines[1][i], b=lines[0][i]-lines[1][i];
        float c=lines[2][i]+lines[3][i], d=lines[2][i]-lines[3][i];
        float l=0.25f*inject[0],r=0.25f*inject[1],gain=0.5f*dark_state[FX_SLOT].gain;
        lines[0][i]=l+saturate(gain*(a+c));
        lines[1][i]=r+saturate(gain*(b+d));
        lines[2][i]=r+saturate(gain*(a-c));
        lines[3][i]=-l+saturate(gain*(b-d));
    }
    for (unsigned k=0;k<4;++k) write_block(dark_tank[k],TANK_CAP,lines[k]);
    dark_state[FX_SLOT].head+=FX_FRAMES;
    if (dark_state[FX_SLOT].age<TANK_CAP) dark_state[FX_SLOT].age+=FX_FRAMES;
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
        wet[ch]=color.touch_gain*gain*sculpt.post[ch];
    }
}

void signature_process(FxMode mode,unsigned bpm100,uint32_t phase,uint32_t step,
                       bool inline_mode,bool free_time,const int16_t *input,float *output)
{
    unsigned word=atomic_load_explicit(&color.controls[mode-FX_DD7_DUB],memory_order_relaxed);
    unsigned xy=word&0xffffffu;
    float x=(xy&4095)/4095.0f,y=(xy>>12)/4095.0f;
    if (xy!=color.previous_word) {
        if (mode==FX_DD7_DUB) dub_state[FX_SLOT].target_g=tanf(3.14159265f*dub_highpass_hz(y)/AUDIO_RATE);
        if (mode==FX_BLACKHOLE) {
            unsigned iy=(unsigned)(y*64), ny=iy<64?iy+1:iy;
            dark_state[FX_SLOT].target_gain=blackhole_feedback(x);
            dark_state[FX_SLOT].target_damping=dark_lp_table[iy]+(y*64-iy)*(dark_lp_table[ny]-dark_lp_table[iy]);
        }
        if (mode==FX_DRIVE_FILTER) {
            sculpt.target_g=tanf(3.14159265f*fmaxf(40,sculpt_hz(x))/AUDIO_RATE);
            sculpt.target_k=1/(1.4f+0.8f*y);
            sculpt.target_drive=1+11*y*y;
            sculpt.target_morph=x<0.45f?-1:(x>0.55f?1:0);
        }
        color.previous_word=xy;
    }
    if (mode==FX_BLACKHOLE) {
        dark_block(input,output,(word&PRESS)!=0,(word&HOLD)!=0,inline_mode,x);
        return;
    }
    if (mode==FX_DD7_DUB) {
        bool hold=(word&HOLD)!=0;
        int target=(int)(free_time?dub_free_frames(x):dub_frames(x,bpm100))*DUB_UNIT;
        float feedback=dub_feedback(y);
        for (unsigned i=0;i<FX_FRAMES;++i) {
            color.touch_gain=ramp(color.touch_gain,(word&PRESS) && !hold ? 1.0f : 0);
            color.dry_gain=ramp(color.dry_gain,inline_mode?1.0f:0);
            float in[2]={input[2*i]/32768.0f,input[2*i+1]/32768.0f},wet[2];
            dub_sample(in,wet,target,hold,feedback);
            for (unsigned ch=0;ch<2;++ch)
                output[2*i+ch]=32768.0f*(wet[ch]*(1-0.5f*color.dry_gain)+in[ch]*color.dry_gain);
        }
        return;
    }
    static const unsigned rates[5]={1,2,3,4,8};
    unsigned rate=rates[signature_band(x)];
    bool down=(word&(PRESS|HOLD))!=0;
    GateState *gate=&gates[FX_SLOT];
    if (mode==FX_GATER) {
        unsigned event=tempo_phase_revision();
        if (event!=gate->event) gate->origin=0;
        if (down && !gate->down) gate->origin=phase;
#ifdef CDJ_LINK_SYNC
        /* Joining a playing deck mid-beat must not retrigger the gate. */
        if (tempo_link_active()) gate->origin=0;
#endif
        gate->event=event;
        gate->down=down;
    }
    for (unsigned i=0;i<FX_FRAMES;++i,phase+=step) {
        color.touch_gain=ramp(color.touch_gain,down?1.0f:0);
        color.dry_gain=ramp(color.dry_gain,inline_mode?1.0f:0);
        float in[2]={input[2*i]/32768.0f,input[2*i+1]/32768.0f},wet[2];
        switch (mode) {
        case FX_DRIVE_FILTER: sculpt_sample(in,wet); break;
        default:
            gate->duty+=0.0069f*(0.15f+0.7f*y-gate->duty);
            float target=down && (float)((phase-gate->origin)*rate)*(1.0f/4294967296.0f)<gate->duty ? 1:0;
            gate->env+=(target>gate->env?0.013793f:0.005935f)*(target-gate->env);
            for (unsigned ch=0;ch<2;++ch)
                wet[ch]=hp1(in[ch],0.013005f,&gate->hp[ch])*gate->env;
            break;
        }
        for (unsigned ch=0;ch<2;++ch) {
            float mix=wet[ch]*(1-0.5f*color.dry_gain)+in[ch]*color.dry_gain;
            output[2*i+ch]=mix*32768;
        }
    }
    if (mode==FX_GATER) atomic_store_explicit(&gate_meter,(unsigned)(255*gate->env),memory_order_relaxed);
}
