#include "dj_filter.h"
#include "fx_pool.h"
#include "fx_engine.h"
#include <math.h>
#include <stdatomic.h>

static atomic_uint pad;
static unsigned previous;
static float g, target_g, damping, target_damping, drive, target_drive;
static float band_state[CHANNELS], low_state[CHANNELS];
static float gate, selection, dry;
static const unsigned pressed_bit = 1u << 30;

static float unit(float v) { return fminf(1, fmaxf(0, v)); }
float dj_filter_hz(float x) { return 20.0f * powf(900.0f, unit(x)); }

void dj_filter_apply_pad(float x, float y, bool down)
{
    if (!isfinite(x) || !isfinite(y)) return;
    unsigned px = (unsigned)(unit(x)*32767 + 0.5f);
    unsigned py = (unsigned)(unit(y)*32767 + 0.5f);
    atomic_store_explicit(&pad, px | (py << 15) | (down ? pressed_bit : 0), memory_order_relaxed);
}
void dj_filter_set_pad(float x, float y, bool down)
{
#ifdef XONE_SIGNATURE
    fx_engine_set_pad(FX_FILT,x,y,down,false);
#else
    dj_filter_apply_pad(x,y,down);
#endif
}

void dj_filter_set_xy(float x, float y)
{
    bool down = (atomic_load_explicit(&pad, memory_order_relaxed) & pressed_bit) != 0;
    dj_filter_set_pad(x, y, down);
}

static void coefficients(unsigned position)
{
    float x = (position & 32767u) / 32767.0f;
    float y = (position >> 15) / 32767.0f;
    target_g = tanf((3.14159265f/AUDIO_RATE) * dj_filter_hz(x));
    target_damping = 1.0f / (0.70710678f + 3.29289322f*y*y);
    target_drive = 1.0f + 2.0f*y;
}

void dj_filter_init(void)
{
    dj_filter_apply_pad(0.5f, 0, false);
    previous = atomic_load_explicit(&pad, memory_order_relaxed);
    coefficients(previous);
    g = target_g;
    drive = target_drive;
    damping = target_damping;
    gate = dry = 0;
    selection = 1;
    for (unsigned ch=0; ch<CHANNELS; ++ch) band_state[ch] = low_state[ch] = 0;
}

static float ramp(float from, float to)
{
    return fabsf(to-from) < 1e-5f ? to : from + 0.004f*(to-from);
}

static float soft_limit(float v)
{
    float magnitude = fabsf(v);
    if (magnitude <= 0.75f) return v;
    float over = magnitude - 0.75f;
    return copysignf(0.75f + over / (1 + 4*over), v);
}

void dj_filter_mix_block(const int16_t *input, FxRenderSample *output, bool selected, bool inline_mode)
{
    unsigned value = atomic_load_explicit(&pad, memory_order_relaxed);
    unsigned position = value & ~pressed_bit;
    if (position != previous) {
        coefficients(position);
        previous = position;
    }
    if (!selected && selection == 0) return;
    float target_gate = selected && (value & pressed_bit) ? 1.0f : 0.0f;
    for (unsigned i=0; i<FX_FRAMES; ++i) {
        /* Topology-preserving SVF with two trapezoidal integrators per channel. */
        g += 0.0026f * (target_g-g);
        damping += 0.0026f * (target_damping-damping);
        drive += 0.0026f * (target_drive-drive);
        gate = ramp(gate, target_gate);
        selection = ramp(selection, selected ? 1.0f : 0.0f);
        dry = ramp(dry, inline_mode ? 1.0f : 0.0f);
        float a1 = 1.0f / (1.0f + g*(g+damping));
        float a2 = g*a1;
        for (unsigned ch=0; ch<CHANNELS; ++ch) {
            unsigned n = 2*i+ch;
            float source = input[n] / 32768.0f;
            float driven = soft_limit(source*drive);
            float difference = driven-low_state[ch];
            float band = a1*band_state[ch] + a2*difference;
            float low = low_state[ch] + g*band;
            band_state[ch] = 2*band - band_state[ch];
            low_state[ch] = 2*low - low_state[ch];
            float filtered = soft_limit(low)*gate + soft_limit(source)*dry*(1-gate);
            float sample = output[n] + selection*(32768.0f*filtered - output[n]);
#ifdef XONE_SIGNATURE
            output[n]=sample;
#else
            output[n] = (int16_t)fminf(32767, fmaxf(-32768, sample));
#endif
        }
    }
}

#ifdef XONE_SIGNATURE
void dj_filter_suspend(void)
{
    selection=gate=0;
    for (unsigned ch=0;ch<CHANNELS;++ch) band_state[ch]=low_state[ch]=0;
}
#endif
