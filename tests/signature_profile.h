#pragma once
#include "fx_engine.h"
extern volatile unsigned signature_peak_cycles[8], signature_profile_done;
const int16_t *signature_profile_input(void);
#define signature_signal (signature_profile_input())
void signature_profile_init(void);
void signature_profile_poll(unsigned blocks);
