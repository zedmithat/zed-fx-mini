#pragma once
#include "audio_block.h"

typedef struct { int16_t ch[2]; } FxStereo;
enum { REVERSE_CAP=4*AUDIO_RATE+1, COMB_CAP=1220, FREEZE_CAP=5760, SPIRAL_CAP=38402,
       SHIM_PITCH=2048, SHIM_TANK=4096 };
typedef union FxPool {
    float tape[192001][2];
    FxStereo roll[96000];
    float plate[10600];
    float reverse[REVERSE_CAP][2];
    float spiral[SPIRAL_CAP][2];

    struct { float ring[65536][2], anchor[48000][2]; } dub;
    struct { float tank[4][8192], seed[8192][2]; } dark;
    float freeze[FREEZE_CAP][2];
    /* Stagger the four write positions by one cache line per lane. */
    struct { float tank[4][SHIM_TANK+8]; } shimmer;
    float long_line[98000][2];
    float spring[4][2048];
} FxPool;

typedef union {
#ifdef XONE_DELAY_VOICE
    float tape_motion[32][2];
    float dub_preroll[144][2];
#endif
    float pitch[SHIM_PITCH/2][4];
    float diffuser[4][512];
    float comb[COMB_CAP][2];
    float micro[1536][2];
    float chirp[2][3][64];
    float dispersion[2][8][64];
} FxShortPool;
#ifdef XONE_SIGNATURE
extern FxPool fx_pool,fx_pool_b;
extern FxShortPool short_pool[2];
extern unsigned fx_render_slot;
#define FX_SLOT fx_render_slot
#define FX_MEMORY (FX_SLOT ? &fx_pool_b : &fx_pool)
#define FX_SHORT (short_pool[FX_SLOT])
extern unsigned fx_render_frames;
#define FX_FRAMES fx_render_frames
#else
#define FX_FRAMES BLOCK_FRAMES
#define FX_SLOT 0
#endif
