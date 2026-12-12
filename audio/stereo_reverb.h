#pragma once
#include "audio_block.h"
#include <stdbool.h>

void stereo_reverb_init(void);
void stereo_reverb_set_pad(float x, float y, bool down);
void stereo_reverb_apply_pad(float x, float y, bool down);
void stereo_reverb_set_xy(float x, float y);
void stereo_reverb_mix_block(const int16_t *input, FxRenderSample *output, bool selected, bool inline_mode);
#ifdef XONE_SIGNATURE
void stereo_reverb_freeze(bool held);
void stereo_reverb_suspend(void);
#endif
