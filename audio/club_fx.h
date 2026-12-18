#pragma once
#include "fx_engine.h"
#ifdef XONE_CLUB_UI
void club_fx_init(void);
void club_fx_controls(const FxControlBus *c);
void club_fx_status(const FxControlBus *c,FxStatusText *text);
unsigned club_tail_span(FxId id);
float shift_hz(float x);
unsigned rhythm_zone(float x);
extern const unsigned rhythm_notes[4][2];
void fshf_block(const int16_t *input,float *out);
void tera_block(const int16_t *input,float *out);
void sprg_block(const int16_t *input,float *out);
void crys_block(const int16_t *input,float *out);
void pong_block(const int16_t *input,float *out);
void mptc_block(const int16_t *input,float *out);
#endif
