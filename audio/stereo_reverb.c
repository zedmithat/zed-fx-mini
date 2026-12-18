#include "stereo_reverb.h"
#include <math.h>
#include <stdatomic.h>

/* Four decorrelated tank lengths and four Schroeder input diffusers.
   Tank times are one quarter of Loopa zitaRev branches 0, 1, 2 and 4. */
enum { L0=2640, L1=3083, L2=2308, L3=1500, A0=229, A1=328, A2=351, A3=161,
       SAMPLES=L0+L1+L2+L3+A0+A1+A2+A3, RAMP=128, PRESSED=1u<<24 };
#ifdef STM32F746xx
#define REVERB_MEMORY __attribute__((section(".sdram_bss.reverb"), aligned(32)))
#else
#define REVERB_MEMORY
#endif
#include "fx_pool.h"
#include "fx_engine.h"
#ifdef XONE_SIGNATURE
#define reverb_memory FX_MEMORY->plate
_Static_assert(sizeof(fx_pool.plate)/sizeof(float)==SAMPLES,"plate storage");
#else
static float reverb_memory[SAMPLES] REVERB_MEMORY;
#endif
typedef struct { unsigned base, length, pos; } Line;
static const unsigned lengths[8] = {L0,L1,L2,L3,A0,A1,A2,A3};
static struct {
    Line tank[4], diffuser[4];
    float hp_state[2], low[4], gain[4], target_gain[4], damping, target_damping;
    unsigned age, gate, selection, dry, previous_xy;
    atomic_uint pad;
#ifdef XONE_SIGNATURE
    bool frozen;
    unsigned freeze_ramp;
#endif
} plates[2];
#define plate_state plates[FX_SLOT]
#ifdef XONE_SIGNATURE
void stereo_reverb_freeze(bool held) { plate_state.frozen=held; }
#endif


static float unit(float v) { return fminf(1, fmaxf(0, v)); }

void stereo_reverb_apply_pad(float x, float y, bool down)
{
    if (!isfinite(x) || !isfinite(y)) return;
    unsigned px = (unsigned)(unit(x)*4095 + 0.5f);
    unsigned py = (unsigned)(unit(y)*4095 + 0.5f);
    atomic_store_explicit(&plate_state.pad, px | (py<<12) | (down ? PRESSED : 0), memory_order_relaxed);
}
void stereo_reverb_set_pad(float x, float y, bool down)
{
#ifdef XONE_SIGNATURE
    fx_engine_set_pad(FX_PLAT,x,y,down,false);
#else
    stereo_reverb_apply_pad(x,y,down);
#endif
}

void stereo_reverb_set_xy(float x, float y)
{
    unsigned word = atomic_load_explicit(&plate_state.pad, memory_order_relaxed);
    stereo_reverb_set_pad(x, y, (word & PRESSED) != 0);
}

static void coefficients(unsigned xy)
{
    float decay = 0.35f + (4.65f/4095) * (xy & 4095u);
    for (unsigned k=0; k<4; ++k)
        plate_state.target_gain[k] = expf((-6.90775528f/AUDIO_RATE) * lengths[k] / decay);
    float y = (xy>>12) / 4095.0f;
    plate_state.target_damping = 0.93f - 0.85f*y;
    plate_state.previous_xy = xy;
}

void stereo_reverb_init(void)
{
#ifdef XONE_SIGNATURE
    plate_state.frozen=false;
    plate_state.freeze_ramp=0;
#endif
    unsigned offset = 0;
    for (unsigned k=0; k<8; ++k) {
        Line *line = k<4 ? &plate_state.tank[k] : &plate_state.diffuser[k-4];
        *line = (Line){offset,lengths[k],0};
        offset += lengths[k];
    }
    stereo_reverb_apply_pad(0.5f, 0.5f, false);
    coefficients(2048u | (2048u<<12));
    plate_state.damping = plate_state.target_damping;
    for (unsigned k=0; k<4; ++k) {
        plate_state.gain[k] = plate_state.target_gain[k];
        plate_state.low[k] = 0;
    }
    plate_state.hp_state[0] = plate_state.hp_state[1] = 0;
    plate_state.age = plate_state.gate = plate_state.dry = 0;
    plate_state.selection = RAMP;
}

static inline float read_line(const Line *line)
{
    return plate_state.age >= line->length ? reverb_memory[line->base + line->pos] : 0;
}

static inline void write_line(Line *line, float v)
{
    reverb_memory[line->base + line->pos] = v;
    if (++line->pos == line->length) line->pos = 0;
}

static inline float diffuse(Line *line, float input)
{
    float delayed = read_line(line);
    float result = delayed - 0.6f * input;
    write_line(line, input + 0.6f * result);
    return result;
}

static unsigned approach(unsigned level, bool up)
{
    if (up) return level < RAMP ? level+1 : level;
    return level ? level-1 : level;
}

void stereo_reverb_mix_block(const int16_t *input, FxRenderSample *output, bool selected, bool inline_mode)
{
#ifdef XONE_CLUB_UI
    (void)inline_mode;
#endif
    if (!selected && !plate_state.selection) return;
    unsigned word = atomic_load_explicit(&plate_state.pad, memory_order_relaxed);
    unsigned xy = word & (PRESSED-1);
    if (xy != plate_state.previous_xy) coefficients(xy);
    bool inject = selected && (word & PRESSED);
    for (unsigned i=0; i<FX_FRAMES; ++i) {
        float freeze=0;
#ifdef XONE_SIGNATURE
        if (plate_state.frozen && plate_state.freeze_ramp<240) ++plate_state.freeze_ramp;
        if (!plate_state.frozen && plate_state.freeze_ramp) --plate_state.freeze_ramp;
        freeze=plate_state.freeze_ramp/240.0f;
#endif
        plate_state.gate = approach(plate_state.gate,inject);
#ifndef XONE_CLUB_UI
        plate_state.selection = approach(plate_state.selection,selected);
        plate_state.dry = approach(plate_state.dry,inline_mode);
#endif
        plate_state.damping += 0.002f*(plate_state.target_damping-plate_state.damping);
        float source[2], tap[4];
        for (unsigned ch=0; ch<2; ++ch) {
            float sample = (float)input[2*i+ch] * ((float)plate_state.gate/RAMP)*(1-freeze);
            plate_state.hp_state[ch] += 0.01944483f * (sample-plate_state.hp_state[ch]);
            float high = 0.99037f * (sample-plate_state.hp_state[ch]) / 0.98055517f;
            float first = diffuse(&plate_state.diffuser[ch], high);
            source[ch] = diffuse(&plate_state.diffuser[ch+2], first) * 0.35f;
        }
        for (unsigned k=0; k<4; ++k) {
            float target=plate_state.target_gain[k]+freeze*(0.999f-plate_state.target_gain[k]);
            plate_state.gain[k] += 0.002f * (target-plate_state.gain[k]);
            tap[k] = read_line(&plate_state.tank[k]);
            plate_state.low[k] += (plate_state.damping+freeze*(1-plate_state.damping)) * (tap[k]-plate_state.low[k]);
        }
        /* Restore the small feedback loss as freeze reaches its endpoint. */
        float loop_gain[4];
        for (unsigned k=0;k<4;++k) loop_gain[k]=plate_state.gain[k]+freeze*(1-plate_state.gain[k]);
        /* Orthogonal four-way feedback distributes each reflection to all lines. */
        float a = plate_state.low[0]+plate_state.low[1], b = plate_state.low[0]-plate_state.low[1];
        float c = plate_state.low[2]+plate_state.low[3], d = plate_state.low[2]-plate_state.low[3];
        write_line(&plate_state.tank[0], source[0] + 0.5f*loop_gain[0]*(a+c));
        write_line(&plate_state.tank[1], source[1] + 0.5f*loop_gain[1]*(b+d));
        write_line(&plate_state.tank[2], -source[1] + 0.5f*loop_gain[2]*(a-c));
        write_line(&plate_state.tank[3], source[0] + 0.5f*loop_gain[3]*(b-d));
        float wet[2] = {0.55f*(tap[0]+tap[1]-tap[2]+tap[3]),
                        0.55f*(tap[0]-tap[1]-tap[2]-tap[3])};
        if (plate_state.age < L1) ++plate_state.age;
        for (unsigned ch=0; ch<2; ++ch) {
            unsigned n=2*i+ch;
#ifdef XONE_CLUB_UI
            /* The series mixer owns the plate_state.selection and release envelope. */
            output[n]=wet[ch];
#else
            float mix = (float)plate_state.dry/RAMP;
            float sample = wet[ch]*(1-0.5f*mix) + mix*input[n];
#ifdef XONE_SIGNATURE
            output[n]+=((float)plate_state.selection/RAMP)*(sample-output[n]);
#else
            int16_t limited = audio_limit_sample((int16_t)fminf(32767, fmaxf(-32768, sample)));
            output[n] = (int16_t)(output[n] + ((float)plate_state.selection/RAMP)*(limited-output[n]));
#endif
#endif
        }
    }
    if (!plate_state.selection) {
        plate_state.age = 0;
        plate_state.hp_state[0] = plate_state.hp_state[1] = 0;
        for (unsigned k=0; k<4; ++k) plate_state.low[k] = 0;
    }
}

#ifdef XONE_SIGNATURE
void stereo_reverb_suspend(void)
{
    plate_state.age=plate_state.gate=plate_state.selection=0;
    plate_state.hp_state[0]=plate_state.hp_state[1]=0;
    for (unsigned k=0;k<4;++k) plate_state.low[k]=0;
}
#endif
