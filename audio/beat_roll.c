#include "beat_roll.h"
#include "fx_pool.h"
#include "fx_engine.h"
#ifdef CDJ_LINK_SYNC
#include "tempo_sync.h"
#endif
#include <math.h>
#include <stdatomic.h>

enum { CAPACITY = AUDIO_RATE * 2, EDGE = 128, RAMP = 96, DOWN = 1 << 20 };
#ifdef STM32F746xx
#define ROLL_MEMORY __attribute__((section(".sdram_bss.roll"), aligned(32)))
#else
#define ROLL_MEMORY
#endif
#ifdef XONE_SIGNATURE
#define live_ring FX_MEMORY->roll
#else
static FxStereo live_ring[CAPACITY] ROLL_MEMORY;
#endif
static struct {
    atomic_uint pad;
    unsigned head, valid, anchor, phase, period;
    unsigned gate, selection, dry;
    bool pressed;
    float low[CHANNELS], band_state[CHANNELS], hp, previous_wet[CHANNELS], bridge[CHANNELS];
    unsigned bridge_left;
    unsigned last_tone;
    float target_hp;
} loops[2];
#define loop_state loops[FX_SLOT]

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
    atomic_store_explicit(&loop_state.pad, (beat_roll_divisor(x)/4) | (tone << 5) | (down ? DOWN : 0),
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
    unsigned value = atomic_load_explicit(&loop_state.pad, memory_order_relaxed);
    beat_roll_set_pad(x, y, (value & DOWN) != 0);
}

void beat_roll_init(void)
{
    loop_state.head = loop_state.valid = loop_state.anchor = loop_state.phase = loop_state.gate = loop_state.bridge_left = loop_state.dry = 0;
    loop_state.selection = RAMP;

    loop_state.period = AUDIO_RATE / 4;
    loop_state.pressed = false;
    loop_state.hp = 0;
    for (unsigned ch = 0; ch < CHANNELS; ++ch)
        loop_state.low[ch] = loop_state.band_state[ch] = loop_state.previous_wet[ch] = loop_state.bridge[ch] = 0;
    beat_roll_apply_pad(0.5f, 0, false);
}

static unsigned step(unsigned level, bool up)
{
    if (up) return level < RAMP ? level + 1 : level;
    return level ? level - 1 : 0;
}

void beat_roll_sync(void)
{
    if (!loop_state.pressed) return;
    loop_state.phase=0;
    loop_state.bridge_left=EDGE;
    for (unsigned ch=0;ch<CHANNELS;++ch) loop_state.bridge[ch]=loop_state.previous_wet[ch];
}

void beat_roll_mix_block(const int16_t *input, FxRenderSample *output, bool selected,
                         bool inline_mode, unsigned bpm100)
{
    unsigned ctrl = atomic_load_explicit(&loop_state.pad, memory_order_relaxed);
    bool down = selected && (ctrl & DOWN);
    unsigned length = 288000000u / (bpm100*(ctrl & 31u));
    if (length < 512) length=512;
    if (length > CAPACITY-EDGE) length=CAPACITY-EDGE;
    unsigned tone=(ctrl>>5)&4095u;
    if (tone!=loop_state.last_tone || !loop_state.target_hp) {
        loop_state.target_hp=tanf(3.14159265f*beat_roll_hz(tone/4095.0f)/AUDIO_RATE);
        loop_state.last_tone=tone;
    }
    if (!loop_state.gate) loop_state.hp=loop_state.target_hp;
#ifdef CDJ_LINK_SYNC
    if (down && tempo_link_active()) {
        /* Use the last complete grid-aligned loop when history permits it.
           Changing tempo or division never moves the captured anchor. */
        uint32_t phase=tempo_link_cycle(1)*(ctrl&31u);
        unsigned expected=(unsigned)(((uint64_t)phase*length)>>32);
        unsigned distance=expected>loop_state.phase?expected-loop_state.phase:loop_state.phase-expected;
        if (!loop_state.pressed || loop_state.period!=length ||
            (distance>BLOCK_FRAMES && distance<length-BLOCK_FRAMES)) {
            if (!loop_state.pressed) {
                unsigned extra=loop_state.valid>=length+expected?expected:0;
                loop_state.anchor=(loop_state.head+CAPACITY-length-extra)%CAPACITY;
            }
            loop_state.period=length;
            loop_state.phase=expected;
            loop_state.bridge_left=loop_state.gate?EDGE:0;
            for (unsigned ch=0;ch<CHANNELS;++ch) loop_state.bridge[ch]=loop_state.previous_wet[ch];
        }
    } else
#endif
    if (down && (!loop_state.pressed || loop_state.period!=length)) {
        if (!loop_state.pressed) {
            loop_state.anchor=(loop_state.head+CAPACITY-length)%CAPACITY;
            loop_state.phase=0;
        } else if (loop_state.phase>=length) loop_state.phase%=length;
        loop_state.period=length;
        loop_state.bridge_left=loop_state.gate?EDGE:0;
        for (unsigned ch=0;ch<CHANNELS;++ch) loop_state.bridge[ch]=loop_state.previous_wet[ch];
    }
    loop_state.pressed = down;
    for (unsigned i = 0; i < FX_FRAMES; ++i) {
        loop_state.gate = step(loop_state.gate, down);
        loop_state.selection = step(loop_state.selection, selected);
        loop_state.dry = step(loop_state.dry, inline_mode);
        const int16_t *frame = &input[i * CHANNELS];
        if (loop_state.gate) {
            unsigned slot=(loop_state.anchor+loop_state.phase)%CAPACITY;
            unsigned remaining=loop_state.period-loop_state.phase;
            unsigned before=(loop_state.anchor+CAPACITY-remaining)%CAPACITY;
            unsigned oldest=(loop_state.head+CAPACITY-loop_state.valid)%CAPACITY;
            bool have=(slot+CAPACITY-oldest)%CAPACITY<loop_state.valid;
            bool have_before=(before+CAPACITY-oldest)%CAPACITY<loop_state.valid;
            float blend=remaining<EDGE ? 1-(float)remaining/EDGE : 0;
            loop_state.hp+=0.005f*(loop_state.target_hp-loop_state.hp);
            float k=1.2f, inv=1/(1+loop_state.hp*(loop_state.hp+k));
            for (unsigned ch=0;ch<CHANNELS;++ch) {
                float v=have?live_ring[slot].ch[ch]:0;
                if (blend) v+=blend*((have_before?live_ring[before].ch[ch]:0)-v);
                float bp=(loop_state.band_state[ch]+loop_state.hp*(v-loop_state.low[ch]))*inv;
                float lp=loop_state.low[ch]+loop_state.hp*bp;
                loop_state.band_state[ch]=2*bp-loop_state.band_state[ch]; loop_state.low[ch]=2*lp-loop_state.low[ch];
                float wet=v-lp-k*bp;
                if (loop_state.bridge_left) wet+=(loop_state.bridge[ch]-wet)*((float)loop_state.bridge_left/EDGE);
                loop_state.previous_wet[ch]=wet;
            }
            if (loop_state.bridge_left) --loop_state.bridge_left;
            if (++loop_state.phase == loop_state.period) loop_state.phase = 0;
        }
        if (!loop_state.gate && !down) {
            live_ring[loop_state.head]=(FxStereo){{frame[0],frame[1]}};
            if (++loop_state.head==CAPACITY) loop_state.head=0;
            if (loop_state.valid<CAPACITY) ++loop_state.valid;
        }
        if (!loop_state.selection) continue;
        float wet_gain = (float)loop_state.gate / RAMP;
        float dry_gain = (1 - wet_gain) * ((float)loop_state.dry / RAMP);
        for (unsigned ch = 0; ch < CHANNELS; ++ch) {
            unsigned n = i * CHANNELS + ch;
            float mixed = dry_gain * frame[ch] + wet_gain * loop_state.previous_wet[ch];
#ifdef XONE_SIGNATURE
            output[n]+=((float)loop_state.selection/RAMP)*(mixed-output[n]);
#else
            int16_t limited = audio_limit_sample((int16_t)fmaxf(-32768, fminf(32767, mixed)));
            output[n] = (int16_t)(output[n] + (limited - output[n]) * ((float)loop_state.selection / RAMP));
#endif
        }
    }
}

