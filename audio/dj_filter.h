#pragma once
#include "audio_block.h"
#include <stdbool.h>

void dj_filter_init(void);
float dj_filter_hz(float x);
void dj_filter_set_pad(float x, float y, bool down);
void dj_filter_apply_pad(float x, float y, bool down);
void dj_filter_set_xy(float x, float y);
/* The buffer initially contains the Delay return. Crossfade on tab changes. */
void dj_filter_mix_block(const int16_t *input, FxRenderSample *output, bool selected, bool inline_mode);
#ifdef XONE_SIGNATURE
void dj_filter_suspend(void);
#endif
