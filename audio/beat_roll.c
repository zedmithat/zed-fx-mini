#include "beat_roll.h"
#include "fx_pool.h"
#include "fx_engine.h"
#include <math.h>
#include <stdatomic.h>

enum { CAPACITY = AUDIO_RATE * 2, EDGE = 128, RAMP = 96, DOWN = 1 << 20 };
#ifdef STM32F746xx
#define ROLL_MEMORY __attribute__((section(".sdram_bss.roll"), aligned(32)))
#else
#define ROLL_MEMORY
#endif
#ifdef XONE_SIGNATURE
#define live_ring fx_pool.roll
#else
static FxStereo live_ring[CAPACITY] ROLL_MEMORY;
#endif
static atomic_uint pad;
static unsigned head, valid, anchor, phase, period;
static unsigned gate, selection, dry;
static bool pressed;
static float low[CHANNELS], band_state[CHANNELS], hp, previous_wet[CHANNELS], bridge[CHANNELS];
static unsigned bridge_left;

static float unit(float value) { return fminf(1, fmaxf(0, value)); }

unsigned beat_roll_divisor(float x)
{
    unsigned band = (unsigned)(unit(x) * 5);
    return 4u << (band < 5 ? band : 4);
}
float beat_roll_hz(float y) { return 60*powf(2500.0f/60,unit(y)); }

void beat_roll_apply_pad(float x, float y, bool down)
{
    if (!isfinite(x) || !isfinite(y)) return;
    unsigned tone = (unsigned)(unit(y) * 4095 + 0.5f);
    atomic_store_explicit(&pad, (beat_roll_divisor(x)/4) | (tone << 5) | (down ? DOWN : 0),
                          memory_order_relaxed);
}
void beat_roll_set_pad(float x, float y, bool down)
{
#ifdef XONE_SIGNATURE
    fx_engine_set_pad(FX_ROLL,x,y,down,false);
#else
    beat_roll_apply_pad(x,y,down);
#endif
}

void beat_roll_set_xy(float x, float y)
{
    unsigned value = atomic_load_explicit(&pad, memory_order_relaxed);
    beat_roll_set_pad(x, y, (value & DOWN) != 0);
}

void beat_roll_init(void)
{
    head = valid = anchor = phase = gate = bridge_left = dry = 0;
    selection = RAMP;

    period = AUDIO_RATE / 4;
    pressed = false;
    hp = 0;
    for (unsigned ch = 0; ch < CHANNELS; ++ch)
        low[ch] = band_state[ch] = previous_wet[ch] = bridge[ch] = 0;
    beat_roll_apply_pad(0.5f, 0, false);
}

static unsigned step(unsigned level, bool up)
{
    if (up) return level < RAMP ? level + 1 : level;
    return level ? level - 1 : 0;
}

void beat_roll_sync(void)
{
    if (!pressed) return;
    phase=0;
    bridge_left=EDGE;
    for (unsigned ch=0;ch<CHANNELS;++ch) bridge[ch]=previous_wet[ch];
}

void beat_roll_mix_block(const int16_t *input, FxRenderSample *output, bool selected,
                         bool inline_mode, unsigned bpm100)
{
    unsigned ctrl = atomic_load_explicit(&pad, memory_order_relaxed);
    bool down = selected && (ctrl & DOWN);
    unsigned length = 288000000u / (bpm100*(ctrl & 31u));
    if (length < 512) length=512;
    if (length > CAPACITY-EDGE) length=CAPACITY-EDGE;
    static unsigned last_tone;
    static float target_hp;
    unsigned tone=(ctrl>>5)&4095u;
    if (tone!=last_tone || !target_hp) {
        target_hp=tanf(3.14159265f*beat_roll_hz(tone/4095.0f)/AUDIO_RATE);
        last_tone=tone;
    }
    if (!gate) hp=target_hp;
    if (down && (!pressed || period!=length)) {
        if (!pressed) {
            anchor=(head+CAPACITY-length)%CAPACITY;
            phase=0;
        } else if (phase>=length) phase%=length;
        period=length;
        bridge_left=gate?EDGE:0;
        for (unsigned ch=0;ch<CHANNELS;++ch) bridge[ch]=previous_wet[ch];
    }
    pressed = down;
    for (unsigned i = 0; i < FX_FRAMES; ++i) {
        gate = step(gate, down);
        selection = step(selection, selected);
        dry = step(dry, inline_mode);
        const int16_t *frame = &input[i * CHANNELS];
        if (gate) {
            unsigned slot=(anchor+phase)%CAPACITY;
            unsigned remaining=period-phase;
            unsigned before=(anchor+CAPACITY-remaining)%CAPACITY;
            unsigned oldest=(head+CAPACITY-valid)%CAPACITY;
            bool have=(slot+CAPACITY-oldest)%CAPACITY<valid;
            bool have_before=(before+CAPACITY-oldest)%CAPACITY<valid;
            float blend=remaining<EDGE ? 1-(float)remaining/EDGE : 0;
            hp+=0.005f*(target_hp-hp);
            float k=1.2f, inv=1/(1+hp*(hp+k));
            for (unsigned ch=0;ch<CHANNELS;++ch) {
                float v=have?live_ring[slot].ch[ch]:0;
                if (blend) v+=blend*((have_before?live_ring[before].ch[ch]:0)-v);
                float bp=(band_state[ch]+hp*(v-low[ch]))*inv;
                float lp=low[ch]+hp*bp;
                band_state[ch]=2*bp-band_state[ch]; low[ch]=2*lp-low[ch];
                float wet=v-lp-k*bp;
                if (bridge_left) wet+=(bridge[ch]-wet)*((float)bridge_left/EDGE);
                previous_wet[ch]=wet;
            }
            if (bridge_left) --bridge_left;
            if (++phase == period) phase = 0;
        }
        if (!gate && !down) {
            live_ring[head]=(FxStereo){{frame[0],frame[1]}};
            if (++head==CAPACITY) head=0;
            if (valid<CAPACITY) ++valid;
        }
        if (!selection) continue;
        float wet_gain = (float)gate / RAMP;
        float dry_gain = (1 - wet_gain) * ((float)dry / RAMP);
        for (unsigned ch = 0; ch < CHANNELS; ++ch) {
            unsigned n = i * CHANNELS + ch;
            float mixed = dry_gain * frame[ch] + wet_gain * previous_wet[ch];
#ifdef XONE_SIGNATURE
            output[n]+=((float)selection/RAMP)*(mixed-output[n]);
#else
            int16_t limited = audio_limit_sample((int16_t)fmaxf(-32768, fminf(32767, mixed)));
            output[n] = (int16_t)(output[n] + (limited - output[n]) * ((float)selection / RAMP));
#endif
        }
    }
}

