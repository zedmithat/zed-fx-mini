#include "grain_fx.h"
#include "fx_pool.h"
#include "tempo_sync.h"
#include <math.h>
#include <string.h>

/* Per-bank state stays in DTCM, including the short stereo comb ring.
   The write count guards every read, including fractional neighbours. */
typedef struct {
    unsigned write, valid, gate, hop, next_hop, previous_hop, age;
    bool initialized, pressed;
    float x, y, target_x, target_y, hp[4], lp[4], phase[2];
    float gain[4], target_gain[4];
} GrainState;
static GrainState grains[2];
#define grain grains[FX_SLOT]
unsigned grain_tail_span(FxId id)
{
    if (id==FX_SPIR) return (unsigned)fmaxf(grain.x,grain.target_x)+1;
    /* The reverse heads can still reference two successive grain lengths. */
    unsigned hop=grain.hop>grain.previous_hop?grain.hop:grain.previous_hop;
    return 4*(hop>grain.next_hop?hop:grain.next_hop);
}

float half_hann[257];
float tanh_curve[769];
static const unsigned tank_length[4]={1613,2137,2801,3529};
enum { ATTACK=192, RELEASE=864 };

void grain_tables_init(void)
{
    for (unsigned i=0;i<=256;++i)
        half_hann[i]=0.5f-0.5f*cosf(i*(3.14159265359f/256));
    for (unsigned i=0;i<=768;++i) tanh_curve[i]=tanhf(i*(1.0f/128));
}

/* Limit a complete block without a function call per sample. */
void grain_limit_block(const float *input,int16_t *output,unsigned words)
{
    const float ceiling=32768.0f*0.98f;
#ifdef __GNUC__
#pragma GCC unroll 4
#endif
    for (unsigned i=0;i<words;++i)
        output[i]=(int16_t)(ceiling*fx_saturate(input[i]*(1.0f/ceiling)));
}


void grain_enter_a(void) { memset(&grain,0,sizeof grain); }
void grain_enter_b(void) { memset(&grain,0,sizeof grain); }

float spiral_ms(float x) { return 20*powf(40,x); }
float comb_hz(float x) { return 40*powf(650.0f/40,x); }
float freeze_speed(float x) { return 0.5f*exp2f(2*x); }
float freeze_hz(float y) { return 300*powf(10000.0f/300,y); }
unsigned reverse_band(float x) { return x<1.0f/3?0:(x<2.0f/3?1:2); }

void grain_controls(const FxControlBus *c)
{
    GrainState *s=&grain;
    float x=c->x_norm,y=c->y_norm;
    s->pressed=c->touch_active || c->hold_active;
    switch (c->requested_fx) {
    case FX_SPIR:
        s->target_x=48*spiral_ms(x);
        s->target_y=0.15f+0.79f*y;
        break;
    case FX_COMB:
        s->target_x=AUDIO_RATE/comb_hz(x);
        s->target_y=0.20f+0.73f*y;
        break;
    case FX_REVR:
        s->next_hop=tempo_frames((unsigned)(c->global_bpm*100+0.5f),2u<<reverse_band(x))/2;
        if (!s->hop) s->previous_hop=s->hop=s->next_hop;
        s->target_y=0.85f*y;
        break;
    case FX_FRZE:
        s->target_x=freeze_speed(x);
        s->target_y=1-expf((-6.2831853f/AUDIO_RATE)*freeze_hz(y));
        break;
    case FX_SHIM:
        s->target_x=0.85f*x;
        for (int k=0;k<4;++k) {
            float length=tank_length[k]+s->target_x*(SHIM_PITCH/2);
            s->target_gain[k]=expf((-6.90775528f/AUDIO_RATE)*length/(1.5f+10.5f*y));
            if (!s->initialized) s->gain[k]=s->target_gain[k];
        }
        break;
    default: return;
    }
    if (!s->initialized) {
        s->x=s->target_x;
        s->y=s->target_y;
        s->initialized=true;
    }
}

/* All internal audio is normalized. Only the wet taps reach the master. */
static inline float input_gain(GrainState *s)
{
    if (s->pressed && s->gate<ATTACK) ++s->gate;
    if (!s->pressed && s->gate) --s->gate;
    return s->gate*(1.0f/(32768*ATTACK));
}

static inline float highpass(float v,float *low,float alpha)
{
    *low+=alpha*(v-*low);
    return v-*low;
}

static inline void advance(GrainState *s,unsigned cap)
{
    if (++s->write==cap) s->write=0;
    if (s->valid<cap) ++s->valid;
}

static inline float history(const GrainState *s,float ring[][2],unsigned cap,unsigned lag,int ch)
{
    if (lag>s->valid) return 0;
    return ring[s->write>=lag?s->write-lag:s->write+cap-lag][ch];
}

static void delay_block(const int16_t *in,float *out,bool comb)
{
    GrainState *s=&grain;
    float (*ring)[2]=comb?FX_SHORT.comb:FX_MEMORY->spiral;
    unsigned cap=comb?COMB_CAP:SPIRAL_CAP;
    /* 1 - exp(-1 / (0.200 * 48000)) for the Spiral pitch glide. */
    float smooth=comb?0.002f:0.00010416124f;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        float gain=input_gain(s);
        s->x+=smooth*(s->target_x-s->x);
        s->y+=0.005f*(s->target_y-s->y);
        for (int ch=0;ch<2;++ch) {
            float delay=s->x*((comb && ch)?1.015f:1);
            unsigned lag=(unsigned)delay;
            float a=history(s,ring,cap,lag,ch),b=history(s,ring,cap,lag+1,ch);
            float wet=a+(delay-lag)*(b-a);
            float hp=highpass(wet,&s->hp[ch],comb?0.01558524f:0.02328653f);
            ring[s->write][ch]=in[2*i+ch]*gain+fx_saturate(s->y*hp);
            out[2*i+ch]=32768*wet;
        }
        advance(s,cap);
    }
}

void spiral_block(const int16_t *in,float *out) { delay_block(in,out,false); }
void comb_block(const int16_t *in,float *out) { delay_block(in,out,true); }

void reverse_block(const int16_t *in,float *out)
{
    GrainState *s=&grain;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        /* A half-cycle apart, Hann B is 1-Hann A. The older head keeps
           its absolute position when the incoming hop changes length. */
        float a=hann_rise((float)s->age/s->hop);
        unsigned lag=1+2*s->age,older=lag+2*s->previous_hop;
        float gain=input_gain(s);
        s->y+=0.005f*(s->target_y-s->y);
        for (int ch=0;ch<2;++ch) {
            float young=history(s,FX_MEMORY->reverse,REVERSE_CAP,lag,ch);
            float old=history(s,FX_MEMORY->reverse,REVERSE_CAP,older,ch);
            float wet=old+a*(young-old);
            float hp=highpass(wet,&s->hp[ch],0.02328653f);
            FX_MEMORY->reverse[s->write][ch]=in[2*i+ch]*gain+fx_saturate(s->y*hp);
            out[2*i+ch]=32768*wet;
        }
        advance(s,REVERSE_CAP);
        if (++s->age==s->hop) {
            s->age=0;
            s->previous_hop=s->hop;
            s->hop=s->next_hop;
        }
    }
}

/* Position zero is the oldest sample. Missing pre-roll is silence. */
static inline float capture_read(float pos,int ch)
{
    const GrainState *s=&grain;
    unsigned k=(unsigned)pos;
    float a=history(s,FX_MEMORY->freeze,FREEZE_CAP,FREEZE_CAP-k,ch);
    float b=history(s,FX_MEMORY->freeze,FREEZE_CAP,k+1==FREEZE_CAP?FREEZE_CAP:FREEZE_CAP-k-1,ch);
    return a+(pos-k)*(b-a);
}

void freeze_block(const int16_t *in,float *out)
{
    GrainState *s=&grain;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        s->x+=0.005f*(s->target_x-s->x);
        s->y+=0.005f*(s->target_y-s->y);
        if (!s->pressed && !s->gate) {
            for (int ch=0;ch<2;++ch) {
                FX_MEMORY->freeze[s->write][ch]=in[2*i+ch]*(1.0f/32768);
                out[2*i+ch]=s->lp[ch]=s->phase[ch]=0;
            }
            advance(s,FREEZE_CAP);
            continue;
        }
        /* Freeze the write head through the entire 18 ms release. */
        if (s->pressed) s->gate=s->gate+5<RELEASE?s->gate+5:RELEASE;
        else --s->gate;
        for (int ch=0;ch<2;++ch) {
            float p=s->phase[ch],q=p+FREEZE_CAP/2;
            if (q>=FREEZE_CAP) q-=FREEZE_CAP;
            float a=hann_rise(fminf(p,FREEZE_CAP-p)*(2.0f/FREEZE_CAP));
            float first=capture_read(p,ch),second=capture_read(q,ch);
            float wet=second+a*(first-second);
            s->lp[ch]+=s->y*(wet-s->lp[ch]);
            out[2*i+ch]=s->lp[ch]*(32768.0f/RELEASE)*s->gate;
            p+=s->x*(ch?1.003f:1);
            if (p>=FREEZE_CAP) p-=FREEZE_CAP;
            s->phase[ch]=p;
        }
    }
}

/* Two descending delay ramps read at 2x speed. Their discontinuities are
   1024 frames apart and each wrap occurs at zero window weight. */
void shimmer_block(const int16_t *in,float *out)
{
    GrainState *s=&grain;
    FxPool *pool=FX_MEMORY;
    float (*pitch)[4]=FX_SHORT.pitch;
    _Static_assert(SHIM_PITCH==2048 && SHIM_TANK==4096,"Check dual-head masks");
    for (unsigned i=0;i<FX_FRAMES;++i) {
        float gain=input_gain(s),v[4],loop[4];
        float l=in[2*i]*gain*0.32f,r=in[2*i+1]*gain*0.32f;
        unsigned phase=s->write&(SHIM_PITCH-1);
        unsigned other=phase^(SHIM_PITCH/2);
        unsigned a=SHIM_PITCH-phase,b=SHIM_PITCH-other;
        unsigned fold=phase<SHIM_PITCH/2?phase:a;
        unsigned h=fold>>2;
        float w=half_hann[h];
        if (fold&3u) w+=(fold&3u)*0.25f*(half_hann[h+1]-w);
        s->x+=0.005f*(s->target_x-s->x);
        static const float silent[4];
        /* Both 2x heads only address even history frames: 2*t and
           2*t + 1024 modulo 2048. Store those frames exactly, without
           resampling. Read all channels before overwriting a wrap tap. */
        unsigned row=phase&(SHIM_PITCH/2-1);
        const float *tap_a=s->valid<a?silent:pitch[row];
        const float *tap_b=s->valid<b?silent:pitch[row^(SHIM_PITCH/4)];
        for (int k=0;k<4;++k) {
            unsigned delay=tank_length[k];
            v[k]=s->valid<delay?0:pool->shimmer.tank[k][(s->write-delay)&(SHIM_TANK-1)];
            float first=tap_a[k],second=tap_b[k];

            float shifted=second+w*(first-second);
            float hp=highpass(v[k]+s->x*(shifted-v[k]),&s->hp[k],0.0258402f);
            s->lp[k]+=0.692136f*(hp-s->lp[k]);
            s->gain[k]+=0.002f*(s->target_gain[k]-s->gain[k]);
            loop[k]=fx_saturate(s->lp[k]*s->gain[k]);
        }
        /* Normalized Hadamard feedback, with the pitch shifter in the loop. */
        float p=loop[0]+loop[1],q=loop[0]-loop[1];
        float u=loop[2]+loop[3],t=loop[2]-loop[3];
        if (!(phase&1u)) memcpy(pitch[phase/2],v,sizeof v);
        pool->shimmer.tank[0][s->write]= l+0.5f*(p+u);
        pool->shimmer.tank[1][s->write]= r+0.5f*(q+t);
        pool->shimmer.tank[2][s->write]=-r+0.5f*(p-u);
        pool->shimmer.tank[3][s->write]= l+0.5f*(q-t);
        out[2*i]=16384*(v[0]+v[1]-v[2]+v[3]);
        out[2*i+1]=16384*(v[0]-v[1]-v[2]-v[3]);
        advance(s,SHIM_TANK);
    }
}
