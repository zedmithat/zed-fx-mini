#pragma once
#include "fx_engine.h"

enum { SIGNATURE_RAMP = 144 };
void signature_init(void);
void signature_enter(FxMode mode);
void signature_set_pad(FxMode mode, float x, float y, bool pressed, bool hold);
void signature_apply_pad(FxMode mode, float x, float y, bool pressed, bool hold);
void signature_set_xy(FxMode mode, float x, float y);
void signature_process(FxMode mode, unsigned bpm100, uint32_t phase, uint32_t step,
                       bool inline_mode, bool free_time, const int16_t *input, float *output);
unsigned signature_band(float x);
unsigned dub_frames(float x, unsigned bpm100);
unsigned dub_free_frames(float x);
unsigned dub_tail_span(void);
void dub_set_free_time(bool enabled);
float dub_feedback(float y);
float dub_highpass_hz(float y);
float blackhole_feedback(float x);
float blackhole_tone(float y);
unsigned gater_level(void);
float sculpt_hz(float x);
