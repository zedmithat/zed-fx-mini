#pragma once
#include "audio_block.h"
#include <stdbool.h>

void beat_roll_init(void);
void beat_roll_sync(void);
void beat_roll_set_pad(float x, float y, bool down);
void beat_roll_apply_pad(float x, float y, bool down);
void beat_roll_set_xy(float x, float y);
unsigned beat_roll_divisor(float x);
void beat_roll_mix_block(const int16_t *input, FxRenderSample *output, bool selected,
                         bool inline_mode, unsigned bpm100);
float beat_roll_hz(float y);
