#pragma once
#include "fx_engine.h"
extern volatile unsigned signature_peak_cycles[FX_COUNT], signature_profile_done;
const int16_t *signature_profile_input(void);
#define signature_signal (signature_profile_input())
void signature_profile_init(void);
void signature_profile_poll(unsigned blocks);
#ifdef XONE_CLUB_UI
enum { PROFILE_CASES=52 };
extern volatile unsigned pair_index,pair_peaks[PROFILE_CASES],pair_blocks[PROFILE_CASES],pair_cpu[PROFILE_CASES];
#endif
