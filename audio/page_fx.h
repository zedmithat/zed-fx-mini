#pragma once
#include "fx_engine.h"
#ifdef XONE_CLUB_UI
void page_fx_init(void);
void page_fx_controls(const FxControlBus *c);
void page_fx_status(const FxControlBus *c,FxStatusText *text);
unsigned page_tail_span(FxId id);
void duck_block(const int16_t *input,float *out);
void pluk_block(const int16_t *input,float *out);
void phas_block(const int16_t *input,float *out);
void reso_block(const int16_t *input,float *out);
void chor_block(const int16_t *input,float *out);
void ring_block(const int16_t *input,float *out);
void vort_block(const int16_t *input,float *out);
#endif
