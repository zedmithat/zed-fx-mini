#pragma once
#include "audio_block.h"
void input_meter_init(void);
void input_meter_draw(const InputWindow *window, uint32_t now);
void input_meter_fault(unsigned code);
