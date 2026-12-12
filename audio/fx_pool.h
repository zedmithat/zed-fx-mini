#pragma once
#include "audio_block.h"

typedef struct { int16_t ch[2]; } FxStereo;
typedef union FxSdramPool {
    float tape[192001][2];
    FxStereo roll[96000];
    float plate[10600];
    struct { float ring[65536][2], anchor[48000][2]; } dub;
    struct { float tank[4][8192], diffuser[4][512], seed[8192][2]; } dark;
} FxSdramPool;
#ifdef XONE_SIGNATURE
extern FxSdramPool fx_pool;
extern unsigned fx_render_frames;
#define FX_FRAMES fx_render_frames
#else
#define FX_FRAMES BLOCK_FRAMES
#endif
