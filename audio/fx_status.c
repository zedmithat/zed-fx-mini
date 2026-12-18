#ifdef XONE_SIGNATURE
#include "fx_status.h"
#include "grain_fx.h"
#include "signature_fx.h"
#include "beat_roll.h"
#include "dj_filter.h"
#include "tempo_sync.h"
#include <math.h>
#include <string.h>
static void value(char out[26],const char *prefix,unsigned n,const char *suffix)
{
    char digits[10]; unsigned k=0;
    while (*prefix) *out++=*prefix++;
    do { digits[k++]=(char)('0'+n%10); n/=10; } while(n);
    while(k) *out++=digits[--k];
    while (*suffix) *out++=*suffix++;
    *out=0;
}
void tape_status(const FxControlBus *c,FxStatusText *t) {
    static const char *const notes[]={"TIME 1/8","TIME 3/16D","TIME 1/4","TIME 1/2","TIME 1/1"};
    unsigned band=tempo_delay_band(c->x_norm);
    strcpy(t->field[0],notes[band]); value(t->field[1],"FB ",lroundf(86*c->y_norm),"%");
    value(t->field[2],"DELAY ",(tempo_frames(lroundf(c->global_bpm*100),tempo_delay_sixteenths(band))+24)/48," ms");
}
void filter_status(const FxControlBus *c,FxStatusText *t) {
    strcpy(t->field[0],"LOW-PASS"); value(t->field[1],"DRIVE ",lroundf(100*c->y_norm),"%");
    value(t->field[2],"CUT ",lroundf(dj_filter_hz(c->x_norm))," Hz");
}
void plate_status(const FxControlBus *c,FxStatusText *t) {
    value(t->field[0],"DECAY ",lroundf(350+4650*c->x_norm)," ms");
    value(t->field[1],"DAMP ",lroundf(100*c->y_norm),"%"); strcpy(t->field[2],"HPF 150 Hz");
}
void roll_status(const FxControlBus *c,FxStatusText *t) {
    value(t->field[0],"LOOP 1/",beat_roll_divisor(c->x_norm),"");
    value(t->field[1],"HPF ",lroundf(beat_roll_hz(c->y_norm))," Hz");
    strcpy(t->field[2],c->touch_active||c->hold_active?"LOCKED":"READY");
}
void dub_status(const FxControlBus *c,FxStatusText *t) {
    static const char *const notes[]={"SYNC 1/32","SYNC 1/16","SYNC 1/8","SYNC 3/16D","SYNC 1/4"};
    if (c->hold_active) {
        strcpy(t->field[0],"TIME LOCKED"); strcpy(t->field[1],"FB 99.8%");
        strcpy(t->field[2],"FILTER BYPASS"); return;
    }
    if (c->free_time) value(t->field[0],"FREE ",(dub_free_frames(c->x_norm)+24)/48," ms");
    else strcpy(t->field[0],notes[signature_band(c->x_norm)]);
    value(t->field[1],"FB ",lroundf(100*dub_feedback(c->y_norm)),"%");
    value(t->field[2],"HPF ",lroundf(dub_highpass_hz(c->y_norm))," Hz");
}
void dark_status(const FxControlBus *c,FxStatusText *t) {
    if (c->hold_active) strcpy(t->field[0],"DRONE 99.9%");
    else value(t->field[0],"DECAY ",lroundf(100*blackhole_feedback(c->x_norm)),"%");
    value(t->field[1],"LPF ",lroundf(blackhole_tone(c->y_norm))," Hz");
    strcpy(t->field[2],"PRE HPF 200 Hz");
}
void gate_status(const FxControlBus *c,FxStatusText *t) {
    static const char *const rates[]={"RATE 1/4","RATE 1/8","RATE 1/8T","RATE 1/16","RATE 1/32"};
    strcpy(t->field[0],rates[signature_band(c->x_norm)]);
    value(t->field[1],"DUTY ",lroundf(15+70*c->y_norm),"%"); strcpy(t->field[2],"HPF 100 Hz");
}
void drive_status(const FxControlBus *c,FxStatusText *t) {
    float hz=sculpt_hz(c->x_norm);
    strcpy(t->field[0],hz?(c->x_norm<0.45f?"LPF":"HPF"):"OPEN");
    value(t->field[1],"DRIVE ",lroundf(100*c->y_norm),"%");
    if (hz) value(t->field[2],"CUT ",lroundf(hz)," Hz"); else strcpy(t->field[2],"FULL BAND");
}
void spiral_status(const FxControlBus *c,FxStatusText *t) {
    value(t->field[0],"TIME ",lroundf(spiral_ms(c->x_norm))," ms");
    value(t->field[1],"FB ",lroundf(15+79*c->y_norm),"%");
    strcpy(t->field[2],"HPF 180 Hz");
}
void shimmer_status(const FxControlBus *c,FxStatusText *t) {
    value(t->field[0],"SHIM ",lroundf(85*c->x_norm),"%");
    value(t->field[1],"DECAY ",lroundf(1500+10500*c->y_norm)," ms");
    strcpy(t->field[2],"+1 OCT");
}
void reverse_status(const FxControlBus *c,FxStatusText *t) {
    static const char *const notes[]={"SYNC 1/8","SYNC 1/4","SYNC 1/2"};
    strcpy(t->field[0],notes[reverse_band(c->x_norm)]);
    value(t->field[1],"FB ",lroundf(85*c->y_norm),"%");
    strcpy(t->field[2],"HPF 180 Hz");
}
void comb_status(const FxControlBus *c,FxStatusText *t) {
    value(t->field[0],"FREQ ",lroundf(comb_hz(c->x_norm))," Hz");
    value(t->field[1],"RES ",lroundf(20+73*c->y_norm),"%");
    strcpy(t->field[2],"HPF 120 Hz");
}
void freeze_status(const FxControlBus *c,FxStatusText *t) {
    unsigned rate=lroundf(100*freeze_speed(c->x_norm));
    char *s=t->field[0];
    s[0]='0'+rate/100; s[1]='.'; s[2]='0'+rate/10%10; s[3]='0'+rate%10;
    s[4]='x'; s[5]=0;
    value(t->field[1],"LPF ",lroundf(freeze_hz(c->y_norm))," Hz");
    strcpy(t->field[2],c->touch_active||c->hold_active?"FROZEN":"REC 120 ms");
}
#ifdef XONE_CLUB_UI
#include "club_fx.h"
void club_fx_status(const FxControlBus *c,FxStatusText *t)
{
    static const char *const notes[]={"1/8","3/16","1/4","1/2"};
    static const char *const ratios[]={"1/8 : 3/16","3/16 : 1/4","1/4 : 3/8","3/8 : 1/2"};
    float x=c->x_norm,y=c->y_norm;
    char (*f)[26]=t->field;
    switch (c->requested_fx) {
    case FX_FSHF:
        value(f[0],shift_hz(x)<0?"SHIFT -":"SHIFT ",lroundf(fabsf(shift_hz(x)))," Hz");
        value(f[1],"FB ",lroundf(85*y),"%"); strcpy(f[2],"HPF 150 Hz"); break;
    case FX_TERA:
        value(f[0],"TIME ",lroundf(120+330*x)," ms");
        value(f[1],"FB ",lroundf(23+71*y),"%"); strcpy(f[2],"DISPERSION"); break;
    case FX_SPRG:
        value(f[0],"DECAY ",lroundf(100*x),"%");
        value(f[1],"TONE ",lroundf(100*y),"%"); strcpy(f[2],"300-4500 Hz"); break;
    case FX_CRYS:
        strcpy(f[0],notes[rhythm_zone(x)]); value(f[1],"FB ",lroundf(88*y),"%");
        strcpy(f[2],"+12 ST"); break;
    case FX_PONG:
        strcpy(f[0],ratios[rhythm_zone(x)]); value(f[1],"FB ",lroundf(90*y),"%");
        value(f[2],"WIDTH ",lroundf(50+50*y),"%"); break;
    default:
        value(f[0],"+/-",lroundf(3+15*x)," ct"); value(f[1],"TIME ",lroundf(12+16*y)," ms");
        value(f[2],"FB ",lroundf(40*y),"%"); break;
    }
}
#endif
#endif
