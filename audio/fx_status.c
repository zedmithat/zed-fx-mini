#ifdef XONE_SIGNATURE
#include "fx_status.h"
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
#endif
