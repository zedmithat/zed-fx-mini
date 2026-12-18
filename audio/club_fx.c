#include "club_fx.h"
#ifdef XONE_CLUB_UI
#include "fx_pool.h"
#include "grain_fx.h"
#include "tempo_sync.h"
#include <math.h>
#include <string.h>

enum { LONG_CAP=98000, GRAIN=1440, CHANGE=576, MICRO_SWEEP=192 };
typedef struct {
    unsigned head,valid,delay[2],target[2],next[2],fade;
    float x,y,tx,ty,hp[4],lp[4],feedback[4];
    float phase[2],step[2],osc[2],hilbert[2][12];
    bool ready;
} ClubState;
static ClubState states[2];
const unsigned rhythm_notes[4][2]={{2,3},{3,4},{4,6},{6,8}};

unsigned rhythm_zone(float x) { return x>=1?3:(unsigned)(4*x); }
float shift_hz(float x)
{
    float v=2*x-1;
    return fabsf(v)<=0.04f?0:copysignf((fabsf(v)-0.04f)*(50/0.96f),v);
}

void club_fx_init(void)
{
    ClubState *s=&states[FX_SLOT];
    *s=(ClubState){.osc={1,0}};
    /* Short all-pass and delay histories use validity guards, never bulk clears. */
}

void club_fx_controls(const FxControlBus *c)
{
    ClubState *s=&states[FX_SLOT];
    float x=c->x_norm,y=c->y_norm;
    s->ty=y;
    switch (c->requested_fx) {
    case FX_FSHF: s->tx=shift_hz(x)*(6.283185307f/AUDIO_RATE); break;
    case FX_TERA: s->tx=5760+15840*x; break;
    case FX_SPRG: s->tx=0.46f+0.49f*x; break;
    case FX_CRYS: case FX_PONG: {
        static const unsigned divisions[]={2,3,4,8};
        unsigned zone=rhythm_zone(x),bpm=(unsigned)(100*c->global_bpm+0.5f);
        for (unsigned ch=0;ch<2;++ch) {
            unsigned notes=c->requested_fx==FX_CRYS?divisions[zone]:rhythm_notes[zone][ch];
            s->target[ch]=tempo_frames(bpm,notes);
            if (!s->ready) s->delay[ch]=s->next[ch]=s->target[ch];
        }
        break;
    }
    case FX_MPTC: {
        s->tx=576+768*y;
        float ratio=exp2f((3+15*x)/1200);
        s->step[0]=(1-1/ratio)/MICRO_SWEEP;
        s->step[1]=(1-ratio)/MICRO_SWEEP;
        if (!s->ready) memcpy(s->phase,s->step,sizeof s->phase);
        break;
    }
    default: break;
    }
    if (!s->ready) { s->x=s->tx; s->y=y; s->ready=true; }
}

unsigned club_tail_span(FxId id)
{
    const ClubState *s=&states[FX_SLOT];
    if (id==FX_TERA) return (unsigned)fmaxf(s->x,s->tx)+512;
    if (id!=FX_CRYS && id!=FX_PONG) return 0;
    unsigned span=0;
    for (unsigned ch=0;ch<2;++ch) {
        if (s->delay[ch]>span) span=s->delay[ch];
        if (s->next[ch]>span) span=s->next[ch];
        if (s->target[ch]>span) span=s->target[ch];
    }
    return span+(id==FX_CRYS?GRAIN:0);
}

static inline float high(float x,float *z,float alpha)
{
    *z+=alpha*(x-*z);
    return x-*z;
}
static inline float low(float x,float *z,float alpha)
{
    *z+=alpha*(x-*z);
    return *z;
}
static inline void tick(ClubState *s,unsigned cap)
{
    if (++s->head==cap) s->head=0;
    if (s->valid<cap) ++s->valid;
}
static inline float read_at(const ClubState *s,const float (*ring)[2],unsigned cap,unsigned lag,unsigned ch)
{
    if (lag>s->valid) return 0;
    return ring[s->head>=lag?s->head-lag:s->head+cap-lag][ch];
}
static inline float linear(const ClubState *s,const float (*ring)[2],unsigned cap,float lag,unsigned ch)
{
    unsigned i=(unsigned)lag;
    if (i>s->valid) return 0;
    unsigned pos=s->head>=i?s->head-i:s->head+cap-i;
    float a=ring[pos][ch],b=i==s->valid?0:ring[pos?pos-1:cap-1][ch];
    return a+(lag-i)*(b-a);
}

/* Interleaved first-order all-pass poles fitted for quadrature from
   100 Hz to 19 kHz at 48 kHz. Q lags I. The zero shift is still wet. */
void fshf_block(const int16_t *input,float *out)
{
    static const float pole[12]={-0.995683092f,-0.985406141f,-0.969600257f,-0.942611817f,-0.895508367f,-0.814702690f,
                                 -0.682326967f,-0.481738163f,-0.210159126f,0.110806074f,0.447984624f,0.798256596f};
    ClubState *s=&states[FX_SLOT];
    float cs=s->osc[0],sn=s->osc[1];
    for (unsigned i=0;i<FX_FRAMES;++i) {
        s->x+=0.004f*(s->tx-s->x);
        s->y+=0.005f*(s->ty-s->y);
        /* Interleave the two channels so the M7 can issue independent FMAs. */
        float ql=high(input[2*i]*(1.0f/32768)+s->feedback[0],&s->hp[0],0.0194434f);
        float qr=high(input[2*i+1]*(1.0f/32768)+s->feedback[1],&s->hp[1],0.0194434f);
        float rl=ql,rr=qr;
        float *zl=s->hilbert[0],*zr=s->hilbert[1];
#ifdef __GNUC__
#pragma GCC unroll 6
#endif
        for (unsigned k=0;k<12;k+=2) {
            float a=pole[k],b=pole[k+1];
            float l=zl[k]+a*ql,r=zr[k]+a*qr;
            float u=zl[k+1]+b*rl,v=zr[k+1]+b*rr;
            zl[k]=ql-a*l; zr[k]=qr-a*r;
            zl[k+1]=rl-b*u; zr[k+1]=rr-b*v;
            ql=l; qr=r; rl=u; rr=v;
        }
        float left=rl*cs-ql*sn,right=rr*cs-qr*sn,gain=0.85f*s->y;
        s->feedback[0]=fx_saturate(left*gain);
        s->feedback[1]=fx_saturate(right*gain);
        out[2*i]=left*32768; out[2*i+1]=right*32768;
        float c=1-0.5f*s->x*s->x,t=cs*c-sn*s->x;
        sn=sn*c+cs*s->x; cs=t;
    }
    float norm=1.5f-0.5f*(cs*cs+sn*sn);
    s->osc[0]=cs*norm; s->osc[1]=sn*norm;
}

/* Validity is per timeline. Every short AP cell is written before first read. */
static inline float disperse(ClubState *s,float *line,unsigned length,float g,float x)
{
    unsigned pos=s->head&63u;
    float old=s->valid<length?0:line[(pos-length)&63u];
    float v=old-g*x;
    line[pos]=x+g*v;
    return v;
}

void tera_block(const int16_t *input,float *out)
{
    static const unsigned length[8]={5,11,13,17,23,31,41,53};
    ClubState *s=&states[FX_SLOT];
    float (*line)[2]=FX_MEMORY->long_line;
    float (*ap)[8][64]=FX_SHORT.dispersion;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        s->x+=0.00018f*(s->tx-s->x);
        s->y+=0.004f*(s->ty-s->y);
        for (unsigned ch=0;ch<2;++ch) {
            float tap=linear(s,line,32768,s->x,ch);
            float wet=high(tap,&s->hp[ch],0.0194434f+0.0064f*s->y);
            for (unsigned k=0;k<8;++k)
                wet=disperse(s,ap[ch][k],length[k]+2*ch,0.71f-0.024f*k,wet);
            float loop=low(wet,&s->lp[ch],0.18f+0.51f*s->y);
            line[s->head][ch]=input[2*i+ch]*(1.0f/32768)+fx_saturate((0.23f+0.71f*s->y)*loop);
            out[2*i+ch]=wet*32768;
        }
        tick(s,32768);
    }
}

void sprg_block(const int16_t *input,float *out)
{
    static const unsigned taps[]={743,997,1301,1601};
    ClubState *s=&states[FX_SLOT];
    float (*tank)[2048]=FX_MEMORY->spring;
    float (*ap)[3][64]=FX_SHORT.chirp;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        s->x+=0.004f*(s->tx-s->x);
        s->y+=0.004f*(s->ty-s->y);
        float v[2],d[4];
        float wobble=0.033f*s->osc[1];
        s->osc[0]-=0.00043f*s->osc[1];
        s->osc[1]+=0.00043f*s->osc[0];
        for (unsigned ch=0;ch<2;++ch) {
            float u=high(input[2*i+ch]*(1.0f/32768),&s->hp[2+ch],0.0232865f);
            for (unsigned k=0;k<3;++k)
                u=disperse(s,ap[ch][k],9+12*k+2*ch,0.73f-0.055f*k+(ch?-wobble:wobble),u);
            v[ch]=0.46f*u;
        }
        for (unsigned k=0;k<4;++k) {
            float tap=s->valid<taps[k]?0:tank[k][(s->head-taps[k])&2047];
            d[k]=low(high(tap,&s->feedback[k],0.03851f),&s->lp[k],0.23f+0.215f*s->y);
        }
        float sum=0.5f*(d[0]+d[1]+d[2]+d[3]);
        for (unsigned k=0;k<4;++k)
            tank[k][s->head]=v[k&1]+fx_saturate(s->x*(d[k]-sum));
        out[2*i]=24576*(d[0]+d[2]); out[2*i+1]=24576*(d[1]+d[3]);
        tick(s,2048);
    }
}

static inline void begin_change(ClubState *s)
{
    if (!s->fade && (s->target[0]!=s->delay[0] || s->target[1]!=s->delay[1])) {
        s->next[0]=s->target[0]; s->next[1]=s->target[1];
        s->fade=CHANGE;
    }
}
static inline void finish_change(ClubState *s)
{
    if (s->fade && !--s->fade) {
        s->delay[0]=s->next[0]; s->delay[1]=s->next[1];
    }
    tick(s,LONG_CAP);
}
static inline float timed(ClubState *s,float (*line)[2],unsigned ch,unsigned extra)
{
    float old=read_at(s,line,LONG_CAP,s->delay[ch]+extra,ch);
    if (!s->fade) return old;
    float next=read_at(s,line,LONG_CAP,s->next[ch]+extra,ch);
    return next+(old-next)*(s->fade*(1.0f/CHANGE));
}

/* CRYS uses the same delay for both channels, including during a change. */
static inline const float *crys_pair(const ClubState *s,const float (*line)[2],unsigned lag)
{
    static const float zero[2];
    if (lag>s->valid) return zero;
    return line[(s->head>=lag?s->head:s->head+LONG_CAP)-lag];
}

static inline void crys_tap(const ClubState *s,const float (*line)[2],unsigned extra,float v[2])
{
    const float *old=crys_pair(s,line,s->delay[0]+extra);
    if (!s->fade) {
        v[0]=old[0]; v[1]=old[1];
        return;
    }
    const float *next=crys_pair(s,line,s->next[0]+extra);
    float blend=s->fade*(1.0f/CHANGE);
    v[0]=next[0]+(old[0]-next[0])*blend;
    v[1]=next[1]+(old[1]-next[1])*blend;
}

void crys_block(const int16_t *input,float *out)
{
    ClubState *s=&states[FX_SLOT];
    float (*line)[2]=FX_MEMORY->long_line;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        begin_change(s);
        s->y+=0.005f*(s->ty-s->y);
        unsigned a=(unsigned)s->phase[0],b=a+GRAIN/2;
        if (b>=GRAIN) b-=GRAIN;
        float w=fx_hann(a*(1.0f/GRAIN));
        /* Decreasing lag by one per frame doubles read speed. Reuse the
           main line for the 30 ms grains without an extra delay buffer. */
        float u[2],v[2],echo[2];
        crys_tap(s,line,GRAIN-a,u);
        crys_tap(s,line,GRAIN-b,v);
        crys_tap(s,line,0,echo);
        for (unsigned ch=0;ch<2;++ch) {
            float pitch=low(v[ch]+w*(u[ch]-v[ch]),&s->lp[ch],0.70f-0.40f*s->y);
            float src=high(input[2*i+ch]*(1.0f/32768),&s->hp[ch],0.0232865f);
            line[s->head][ch]=src+fx_saturate(0.88f*s->y*pitch);
            out[2*i+ch]=32768*echo[ch];
        }
        s->phase[0]=a+1==GRAIN?0:a+1;
        finish_change(s);
    }
}

void pong_block(const int16_t *input,float *out)
{
    ClubState *s=&states[FX_SLOT];
    float (*line)[2]=FX_MEMORY->long_line;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        begin_change(s);
        s->y+=0.005f*(s->ty-s->y);
        float l=timed(s,line,0,0),r=timed(s,line,1,0);
        float mid=0.5f*(l+r),side=(0.25f+0.25f*s->y)*(l-r);
        for (unsigned ch=0;ch<2;++ch) {
            float v=high(ch?l:r,&s->hp[ch],0.02584f);
            float loop=low(v,&s->lp[ch],0.618034f);
            line[s->head][ch]=input[2*i+ch]*(1.0f/32768)+fx_saturate(0.9f*s->y*loop);
        }
        out[2*i]=32768*(mid+side); out[2*i+1]=32768*(mid-side);
        finish_change(s);
    }
}

void mptc_block(const int16_t *input,float *out)
{
    ClubState *s=&states[FX_SLOT];
    float (*line)[2]=FX_SHORT.micro;
    for (unsigned i=0;i<FX_FRAMES;++i) {
        s->x+=0.0004f*(s->tx-s->x);
        s->y+=0.004f*(s->ty-s->y);
        for (unsigned ch=0;ch<2;++ch) {
            float p=s->osc[ch],q=p<0.5f?p+0.5f:p-0.5f;
            float a=linear(s,line,1536,s->x+(p-0.5f)*MICRO_SWEEP,ch);
            float b=linear(s,line,1536,s->x+(q-0.5f)*MICRO_SWEEP,ch);
            float wet=b+hann_rise(1-fabsf(2*p-1))*(a-b);
            s->phase[ch]+=0.002f*(s->step[ch]-s->phase[ch]);
            p+=s->phase[ch];
            s->osc[ch]=p>=1?p-1:(p<0?p+1:p);
            float src=high(input[2*i+ch]*(1.0f/32768),&s->hp[ch],0.0194434f);
            line[s->head][ch]=src+fx_saturate(0.4f*s->y*wet);
            out[2*i+ch]=32768*wet;
        }
        tick(s,1536);
    }
}
#endif
