/* Stereo wet returns for the four-page panel. No bulk clears in the IRQ. */
#include "page_fx.h"
#ifdef XONE_CLUB_UI
#include "fx_pool.h"
#include "grain_fx.h"
#ifdef CDJ_LINK_SYNC
#include "tempo_sync.h"
#endif
#include <string.h>

enum { SHORT=1536, LONG_LINE=98000, CHANGE=576 };
_Static_assert(sizeof(((FxShortPool*)0)->micro)==SHORT*2*sizeof(float),"Short line capacity");
_Static_assert(sizeof(((FxPool*)0)->long_line)==LONG_LINE*2*sizeof(float),"Long line capacity");
_Static_assert(LONG_LINE>2*AUDIO_RATE,"Four eighth notes at 60 BPM");
typedef struct {
    unsigned head, valid, age, fade, tap, next, goal;
    uint32_t phase[3];
    float step, rate, amount, target, damping, sustain;
    float hp[2],lp[2],sub[2],previous[2],state[2][8];
    float fast,slow,kick,env;
    bool ready;
#ifdef CDJ_LINK_SYNC
    unsigned cycle_beats;
    float base_rate;
#endif
} Voice;
static Voice voices[2];
#define VOICE (&voices[FX_SLOT])
static inline float low(float x,float *z,float a) { *z+=a*(x-*z); return *z; }
static inline float high(float x,float *z,float a) { return x-low(x,z,a); }
static inline float approach(float x,float goal) { return x+0.005f*(goal-x); }
static inline void tick(Voice *s,unsigned length) {
    if(++s->head==length)s->head=0;
    if(s->valid<length)++s->valid;
}
static inline unsigned index_at(const Voice *s,unsigned length,unsigned d) {
    return s->head>=d?s->head-d:s->head+length-d;
}
static inline float fractional(const Voice *s,float (*buf)[2],float delay,unsigned ch) {
    unsigned k=(unsigned)delay;
    if(k>s->valid)return 0;
    unsigned j=index_at(s,SHORT,k);
    float a=buf[j][ch], b=k==s->valid?0:buf[j?j-1:SHORT-1][ch];
    return a+(delay-k)*(b-a);
}
/* A wrap-safe oscillator reuses the engine's interpolated half-Hann table. */
static inline float sine(uint32_t phase) {
    return 1-2*fx_hann((phase-0x40000000u)*(1.0f/4294967296.0f));
}
static inline float pole(float x,float *state,float a) {
    float v=*state+a*x;
    *state=x-a*v;
    return v;
}
static unsigned zone(float x) { return x>=1?3:(unsigned)(x*4); }
static unsigned note(float x) { return 43+(unsigned)(36*x+0.5f); }
static float pitch(float x) { return 440*exp2f(((float)note(x)-69)/12); }
static float carrier(float x) { return 20*powf(35,x); }
static float tone(float y) { return 900*powf(12,y); }
static float chorus_rate(float x) { return 0.1f+x*(2.0f/3); }
static const unsigned delays[4]={1,2,3,4};
static const float rotations[4]={0.25f,0.5f,1,2};

void page_fx_init(void) {
    *VOICE=(Voice){.age=AUDIO_RATE};
}

void page_fx_controls(const FxControlBus *c) {
    Voice *s=VOICE;
    float x=c->x_norm,y=c->y_norm, beat=c->global_bpm/60;
    float hz=0;
    s->target=y;
    switch(c->requested_fx){
    case FX_PLUK: {
        float f=pitch(x);
        s->rate=AUDIO_RATE/f;
        s->goal=(unsigned)lroundf(AUDIO_RATE*30.0f/c->global_bpm);
        s->damping=expf(-6.907755f/(f*(0.2f+2.8f*y)));
        break;
    }
    case FX_PHAS: hz=beat*rotations[zone(x)]*0.25f; break;
    case FX_CHOR:
        hz=chorus_rate(x);
        if(!s->ready){s->phase[1]=1435507079u;s->phase[2]=2871014157u;}
        break;
    case FX_RING:
        hz=carrier(x);
        s->target=1-expf(-6.2831853f*tone(y)/AUDIO_RATE);
        break;
    case FX_RESO: case FX_VORT: case FX_DUCK: {
        unsigned unit=c->requested_fx==FX_RESO?2:delays[zone(x)];
        s->goal=(unsigned)lroundf(AUDIO_RATE*7.5f*unit/c->global_bpm);
        hz=beat*0.25f*(c->requested_fx==FX_RESO?rotations[zone(x)]:1);
        if(c->requested_fx==FX_RESO)s->target=0.91f*y;
        if(c->requested_fx==FX_DUCK)s->target=0.14f+0.7f*y;
        break;
    }
    default: break;
    }
    if(hz>0)s->rate=hz*(4294967296.0f/AUDIO_RATE);
#ifdef CDJ_LINK_SYNC
    s->cycle_beats=c->requested_fx==FX_VORT?4u:16u>>zone(x);
    s->base_rate=s->rate;
#endif
    if(!s->ready){
        s->step=s->rate;s->amount=s->target;s->sustain=s->damping;
        s->tap=s->next=s->goal;s->ready=true;
    }
}

unsigned page_tail_span(FxId id) {
    Voice *s=VOICE;
    unsigned d=s->tap>s->next?s->tap:s->next;
    if(d<s->goal)d=s->goal;
    return d*(id==FX_RESO?5:id==FX_VORT?4:id==FX_DUCK?3:0);
}

/* Only the first 8 ms of a detected attack excite the string. */
void pluk_block(const int16_t *in,float *out) {
    Voice *s=VOICE;
    float (*buf)[2]=FX_SHORT.micro;
    for(unsigned i=0;i<fx_render_frames;i++){
        float x[2],energy=0;
        for(unsigned c=0;c<2;c++){
            x[c]=high(in[2*i+c]/32768.0f,&s->hp[c],0.014296f);
            energy+=fabsf(high(x[c],&s->lp[c],0.15f))+0.2f*fabsf(x[c]);
        }
        low(energy,&s->fast,0.025f);low(energy,&s->slow,0.00045f);
        /* Sustained upstream returns (especially FRZE) have no fresh attack.
           Re-excite from real audio at eighth-note intervals in that case. */
        if(s->age>2880 && s->fast>0.004f &&
           (s->fast>2.1f*s->slow || (s->age>=s->goal && s->slow>0.004f)))s->age=0;
        float excitation=s->age<384?1-s->age*(1.0f/384):0;
        if(s->age<48000)++s->age;
        s->step=approach(s->step,s->rate);
        s->sustain=approach(s->sustain,s->damping);
        for(unsigned c=0;c<2;c++){
            float v=0.5f*(fractional(s,buf,s->step-0.5f,c)+fractional(s,buf,s->step+0.5f,c));
            buf[s->head][c]=x[c]*excitation+fx_saturate(v*s->sustain);
            out[2*i+c]=32768*v;
        }
        tick(s,SHORT);
    }
}

/* Interpolate coefficients in groups of 16 samples. The all-pass pole
   approximation stays well inside the unit circle over 190..3230 Hz. */
#ifdef CDJ_LINK_SYNC
/* Start a cold voice on the deck's grid. Steer an existing voice through
   its smoothed rate so a seek cannot jump the pan or filter coefficients. */
static void follow_bar(Voice *s)
{
    s->rate=s->base_rate;
    if (!tempo_link_active()) return;
    uint32_t target=tempo_link_cycle(s->cycle_beats);
    if (!s->valid) s->phase[0]=target;
    float correction=(int32_t)(target-s->phase[0])*(1.0f/12000.0f);
    float limit=0.75f*s->base_rate;
    s->rate+=fminf(limit,fmaxf(-limit,correction));
}
#endif

static inline float phaser_pole(uint32_t p) {
    float t=0.01243547f*exp2f(4.087463f*(0.5f+0.49f*sine(p)));
    float g=t*(1+t*t*(0.33333333f+0.13333333f*t*t));
    return (g-1)/(g+1);
}

void phas_block(const int16_t *in,float *out) {
    Voice *s=VOICE;
#ifdef CDJ_LINK_SYNC
    follow_bar(s);
#endif
    float (*buf)[2]=FX_SHORT.micro;
    float a[2]={phaser_pole(s->phase[0]),phaser_pole(s->phase[0]+287101416u)},delta[2]={0};
    for(unsigned i=0;i<fx_render_frames;i++){
        if(!(i&15u))for(unsigned c=0;c<2;c++){
            uint32_t end=s->phase[0]+16u*(uint32_t)s->step+287101416u*c;
            delta[c]=(phaser_pole(end)-a[c])*0.0625f;
        }
        s->amount=approach(s->amount,s->target);
        for(unsigned c=0;c<2;c++){
            buf[s->head][c]=high(in[2*i+c]/32768.0f,&s->hp[c],0.01816f);
            float v=s->valid<48?0:buf[index_at(s,SHORT,48)][c];
            float u=v+0.64f*s->amount*fx_saturate(s->previous[c]);
            for(unsigned j=0;j<6;j++)u=pole(u,&s->state[c][j],a[c]);
            s->previous[c]=u;
            v=pole(pole(v,&s->state[c][6],-0.23f),&s->state[c][7],-0.23f);
            out[2*i+c]=16384*(u+v);
            a[c]+=delta[c];
        }
        tick(s,SHORT);
        s->step=approach(s->step,s->rate);s->phase[0]+=(uint32_t)s->step;
    }
}

void chor_block(const int16_t *in,float *out) {
    Voice *s=VOICE;
    float (*buf)[2]=FX_SHORT.micro;
    const float ratios[3]={1,1.5f,2.5f};
    for(unsigned i=0;i<fx_render_frames;i++){
        s->amount=approach(s->amount,s->target);
        s->step=approach(s->step,s->rate);
        for(unsigned c=0;c<2;c++){
            buf[s->head][c]=high(in[2*i+c]/32768.0f,&s->hp[c],0.01816f);
            float sum=0;
            for(unsigned j=0;j<3;j++){
                float lag=672+288*j+129.6f*s->amount*sine(s->phase[j]+375960902u*c);
                sum+=fractional(s,buf,lag,c);
            }
            out[2*i+c]=sum*(32768.0f/3);
        }
        for(unsigned j=0;j<3;j++)s->phase[j]+=(uint32_t)(s->step*ratios[j]+0.5f);
        tick(s,SHORT);
    }
}

void ring_block(const int16_t *in,float *out) {
    Voice *s=VOICE;
    for(unsigned i=0;i<fx_render_frames;i++){
        s->step=approach(s->step,s->rate);s->amount=approach(s->amount,s->target);
        float wave=sine(s->phase[0]);
        s->phase[0]+=(uint32_t)s->step;
        for(unsigned c=0;c<2;c++){
            float v=high(in[2*i+c]/32768.0f,&s->hp[c],0.01816f);
            v=low(v*wave,&s->lp[c],s->amount);
            out[2*i+c]=32768*high(v,&s->sub[c],0.003267f);
        }
    }
}

/* Crossfade whole groups of taps on a tempo or division change.
   Never read the preceding owner's SDRAM, even on the first sample. */
static inline float tap(const Voice *s,float (*buf)[2],unsigned d,unsigned ch) {
    return d>s->valid?0:buf[index_at(s,LONG_LINE,d)][ch];
}
static inline float read_tap(const Voice *s,float (*buf)[2],unsigned k,unsigned c) {
    float a=tap(s,buf,k*s->tap,c);
    if(!s->fade)return a;
    float b=tap(s,buf,k*s->next,c);
    return b+(a-b)*(s->fade*(1.0f/CHANGE));
}
static inline void begin(Voice *s,unsigned last_tap) {
    /* Keep the sounding heads until the new, longer group has valid history. */
    if(!s->fade && s->tap!=s->goal &&
       (s->goal<s->tap || s->valid>=last_tap*s->goal)){
        s->fade=CHANGE;s->next=s->goal;
    }
    s->amount=approach(s->amount,s->target);
    s->step=approach(s->step,s->rate);
}
static inline void finish(Voice *s) {
    tick(s,LONG_LINE);
    if(s->fade && !--s->fade)s->tap=s->next;
    s->phase[0]+=(uint32_t)(s->step+0.5f);
}

/* Opposite taps share equal-power gains with channels reversed.
   Interpolate a 16-frame span instead of computing eight roots per frame. */
static inline void pan_weights(uint32_t phase,float *w) {
    for(unsigned j=0;j<2;j++){
        float p=0.5f+0.5f*sine(phase+j*0x40000000u);
        w[j]=sqrtf(p);
        w[j+2]=sqrtf(1-p);
    }
}

void vort_block(const int16_t *in,float *out) {
    Voice *s=VOICE;
#ifdef CDJ_LINK_SYNC
    follow_bar(s);
#endif
    float (*buf)[2]=FX_MEMORY->long_line;
    float w[4],dw[4]={0};
    pan_weights(s->phase[0],w);
    for(unsigned i=0;i<fx_render_frames;i++){
        begin(s,4);
        if(!(i&15u)){
            float end[4];
            pan_weights(s->phase[0]+16u*(uint32_t)(s->step+0.5f),end);
            for(unsigned j=0;j<4;j++)dw[j]=(end[j]-w[j])*0.0625f;
        }
        float sum[2]={0},v[2];
        for(unsigned j=0;j<4;j++){
            unsigned d=(j+1)*s->tap;
            if(d<=s->valid){
                const float *a=buf[index_at(s,LONG_LINE,d)];
                v[0]=a[0];v[1]=a[1];
            } else v[0]=v[1]=0;
            if(s->fade){
                unsigned next=(j+1)*s->next;
                float mix=s->fade*(1.0f/CHANGE);
                for(unsigned c=0;c<2;c++){
                    float b=tap(s,buf,next,c);
                    v[c]=b+(v[c]-b)*mix;
                }
            }
            sum[0]+=w[j^2u]*(0.72f*v[0]+0.28f*v[1]);
            sum[1]+=w[j]*(0.72f*v[1]+0.28f*v[0]);
        }
        for(unsigned j=0;j<4;j++)w[j]+=dw[j];
        for(unsigned c=0;c<2;c++){
            float back=low(0.16f*v[c]+0.84f*v[1-c],&s->lp[c],0.37f);
            back=high(back,&s->sub[c],0.024565f);
            float x=high(in[2*i+c]/32768.0f,&s->hp[c],0.024565f);
            buf[s->head][c]=x+s->amount*0.87f*fx_saturate(back);
            out[2*i+c]=16384*sum[c];
        }
        finish(s);
    }
}

void duck_block(const int16_t *in,float *out) {
    Voice *s=VOICE;
    float (*buf)[2]=FX_MEMORY->long_line;
    for(unsigned i=0;i<fx_render_frames;i++){
        begin(s,3);
        float key=fabsf(low((in[2*i]+in[2*i+1])/65536.0f,&s->kick,0.0194f));
        low(key,&s->env,key>s->env?0.009f:0.0004f);
        float k=s->env*(1/0.051f);
        float gain=0.14f+0.86f/(1+k*k);
        float l=read_tap(s,buf,3,0),r=read_tap(s,buf,1,1);
        for(unsigned c=0;c<2;c++){
            float back=high(s->amount*(c?l:r),&s->sub[c],0.029f);
            float x=high(in[2*i+c]/32768.0f,&s->hp[c],0.02456f);
            buf[s->head][c]=x+fx_saturate(low(back,&s->lp[c],0.395f));
            out[2*i+c]=32768*gain*(c?0.87f*r+0.13f*l:0.87f*l+0.13f*r);
        }
        finish(s);
    }
}

static inline float resonance_g(uint32_t phase) {
    float t=0.02683444f*exp2f(2.4594316f*(0.5f+0.5f*sine(phase)));
    return t*(1+t*t*(0.33333333f+0.13333333f*t*t));
}
void reso_block(const int16_t *in,float *out) {
    Voice *s=VOICE;
#ifdef CDJ_LINK_SYNC
    follow_bar(s);
#endif
    float (*buf)[2]=FX_MEMORY->long_line;
    float g[2]={resonance_g(s->phase[0]),resonance_g(s->phase[0]+751921804u)},delta[2]={0};
    for(unsigned i=0;i<fx_render_frames;i++){
        begin(s,5);
        if(!(i&15u))for(unsigned c=0;c<2;c++)
            delta[c]=(resonance_g(s->phase[0]+16u*(uint32_t)s->step+751921804u*c)-g[c])*0.0625f;
        float a[2]={read_tap(s,buf,3,0),read_tap(s,buf,5,1)};
        for(unsigned c=0;c<2;c++){
            float u=0.83f*a[c]+0.17f*a[1-c];
            float *z=s->state[c];
            float b=(z[0]+g[c]*(u-z[1]))/(1+g[c]*(g[c]+0.61f));
            float l=z[1]+g[c]*b;
            z[0]=2*b-z[0];z[1]=2*l-z[1];
            float y=0.24f*u+0.76f*0.61f*b;
            float back=high(s->amount*(0.57f*y+0.43f*a[1-c]),&s->sub[c],0.029f);
            float x=high(in[2*i+c]/32768.0f,&s->hp[c],0.02456f);
            buf[s->head][c]=x+fx_saturate(low(back,&s->lp[c],0.395f));
            out[2*i+c]=32768*y;
            g[c]+=delta[c];
        }
        finish(s);
    }
}

static void number(char *s,const char *label,unsigned n,const char *unit) {
    char digits[10];unsigned k=0;
    while(*label)*s++=*label++;
    do {digits[k++]=(char)('0'+n%10);n/=10;}while(n);
    while(k)*s++=digits[--k];
    strcpy(s,unit);
}
void page_fx_status(const FxControlBus *c,FxStatusText *text) {
    static const char *const rates[]={"4 BARS","2 BARS","1 BAR","1/2 BAR"};
    static const char *const notes[]={"1/32","1/16","3/32","1/8"};
    char (*f)[26]=text->field;
    float x=c->x_norm,y=c->y_norm;
    switch(c->requested_fx){
    case FX_PLUK:
        number(f[0],"NOTE ",note(x),"");number(f[1],"DECAY ",lroundf(200+2800*y)," ms");
        number(f[2],"PITCH ",lroundf(pitch(x))," Hz");break;
    case FX_PHAS:
        strcpy(f[0],rates[zone(x)]);number(f[1],"RES ",lroundf(100*y),"%");strcpy(f[2],"HPF 140 Hz");break;
    case FX_CHOR:
        number(f[0],"RATE ",lroundf(1000*chorus_rate(x))," mHz");number(f[1],"DEPTH ",lroundf(100*y),"%");
        strcpy(f[2],"3 VOICES");break;
    case FX_RING:
        number(f[0],"FREQ ",lroundf(carrier(x))," Hz");number(f[1],"TONE ",lroundf(100*y),"%");
        number(f[2],"LPF ",lroundf(tone(y))," Hz");break;
    case FX_RESO:
        strcpy(f[0],rates[zone(x)]);number(f[1],"FB ",lroundf(91*y),"%");strcpy(f[2],"L 3/16 R 5/16");break;
    case FX_DUCK:
        strcpy(f[0],notes[zone(x)]);number(f[1],"FB ",lroundf(14+70*y),"%");strcpy(f[2],"DUCK 3:1");break;
    default:
        strcpy(f[0],notes[zone(x)]);number(f[1],"FB ",lroundf(87*y),"%");strcpy(f[2],"4 TAPS");break;
    }
}
#endif
