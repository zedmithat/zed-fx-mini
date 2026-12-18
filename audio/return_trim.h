#pragma once
#include "fx_engine.h"

/* Fixed per-effect wet trims measured at 48 kHz. Never feed this gain
   back into the same effect or use it on the dry route to the other slot. */
static const float return_trim[FX_COUNT] = {
    [FX_TAPE] = 0.50118723f,  /* -6.0 dB */
    [FX_SPIR] = 0.50118723f,  /* -6.0 dB */
    [FX_ROLL] = 1.05925373f,  /* +0.5 dB */
    [FX_PLAT] = 1.12201845f,  /* +1.0 dB */
    [FX_REVR] = 0.53088444f,  /* -5.5 dB */
    [FX_DD7] = 1.18850223f,  /* +1.5 dB */
    [FX_BLKH] = 2.98538262f,  /* +9.5 dB */
    [FX_SHIM] = 1.49623566f,  /* +3.5 dB */
    [FX_COMB] = 0.50118723f,  /* -6.0 dB */
    [FX_FRZE] = 0.74989421f,  /* -2.5 dB */
    [FX_FSHF] = 0.79432823f,  /* -2.0 dB */
    [FX_TERA] = 0.84139514f,  /* -1.5 dB */
    [FX_SPRG] = 2.81838293f,  /* +9.0 dB */
    [FX_CRYS] = 0.84139514f,  /* -1.5 dB */
    [FX_PONG] = 0.56234133f,  /* -5.0 dB */
    [FX_MPTC] = 1.00000000f,  /* 0.0 dB */
    [FX_FILT] = 1.0f, [FX_DRIV] = 1.0f,
    [FX_GATE] = 0.89125094f, /* -1.0 dB */
    [FX_DUCK] = 2.11348904f, /* +6.5 dB */
    [FX_PLUK] = 0.63095734f, /* -4.0 dB */
    [FX_PHAS] = 1.12201845f, /* +1.0 dB */
    [FX_RESO] = 3.34965439f, /* +10.5 dB */
    [FX_CHOR] = 1.77827941f, /* +5.0 dB */
    [FX_RING] = 1.41253754f, /* +3.0 dB */
    [FX_VORT] = 1.33352143f  /* +2.5 dB */
};

static inline void trim_wet_block(FxId id, float *pcm, unsigned frames)
{
    const float gain=return_trim[id];
#ifdef __GNUC__
#pragma GCC unroll 4
#endif
    for (unsigned i=0;i<2*frames;++i) pcm[i]*=gain;
}
