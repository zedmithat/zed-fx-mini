#include "fx_engine.h"
#include "tempo_sync.h"
#include "fx_pool.h"
#include <string.h>
#include <math.h>
#include <stdatomic.h>
#ifdef XONE_SIGNATURE
#include "signature_fx.h"
static FxMode audible_mode;
static FxSwitchState switch_state;
static unsigned route_level;
unsigned fx_render_frames=BLOCK_FRAMES;
#ifdef STM32F746xx
__attribute__((section(".sdram.fx_pool"),aligned(32)))
#endif
FxSdramPool fx_pool;
static FxControlBus slots[2], render_bus;
#ifdef XONE_CLUB_UI
volatile float fx_input_peak[CHANNELS], fx_input_rms[CHANNELS];
#endif
static atomic_uint published;
typedef struct { float x,y; bool down,held; } PadSetting;
static PadSetting remembered[FX_COUNT];
static unsigned revision, applied_revision, seen_tap;
static unsigned tape_freeze;
static uint32_t render_phase, render_step;
FxControlBus fx_engine_controls(void) {
    return slots[atomic_load_explicit(&published,memory_order_acquire)&1u];
}
/* Single foreground writer, preemptible by the audio IRQ. No retries in IRQ. */
static void publish_bus(FxControlBus c) {
#ifdef XONE_CLUB_UI
    c.inline_mode=false;
#endif
    unsigned next=atomic_load_explicit(&published,memory_order_relaxed)+1;
    slots[next&1]=c;
    atomic_store_explicit(&published,next,memory_order_release);
}
void fx_engine_publish(FxControlBus c) {
    if ((unsigned)c.requested_fx>=FX_COUNT || !isfinite(c.x_norm) || !isfinite(c.y_norm) || !isfinite(c.global_bpm)) return;
    c.x_norm=fmaxf(0,fminf(1,c.x_norm)); c.y_norm=fmaxf(0,fminf(1,c.y_norm));
    c.global_bpm=fmaxf(60,fminf(180,c.global_bpm));
    remembered[c.requested_fx]=(PadSetting){c.x_norm,c.y_norm,c.touch_active,c.hold_active};
    publish_bus(c);
}
void fx_engine_set_pad(FxId id,float x,float y,bool down,bool held) {
    if ((unsigned)id>=FX_COUNT || !isfinite(x) || !isfinite(y)) return;
    remembered[id]=(PadSetting){x,y,down,held};
    FxControlBus c=fx_engine_controls();
    if (id==c.requested_fx) {
        c.x_norm=x; c.y_norm=y; c.touch_active=down; c.hold_active=held;
        fx_engine_publish(c);
    }
}
void fx_engine_tap(void) {
    FxControlBus c=fx_engine_controls(); ++c.tap_sync_flag; publish_bus(c);
}

#ifdef SIGNATURE_BOARD_PROFILE
FxMode fx_engine_audible_mode(void) { return audible_mode; }
#endif
#endif
#ifdef XONE_DJ_FILTER
#include "dj_filter.h"
#ifdef XONE_STEREO_REVERB
#include "stereo_reverb.h"
#endif
#ifdef XONE_BEAT_ROLL
#include "beat_roll.h"
#endif
static atomic_uint selected_mode;
void fx_engine_select_mode(FxMode mode)
{
    if ((unsigned)mode>=FX_COUNT) return;
#ifdef XONE_SIGNATURE
    FxControlBus c=fx_engine_controls(); PadSetting p=remembered[mode];
    c.requested_fx=mode; c.x_norm=p.x; c.y_norm=p.y; c.touch_active=p.down; c.hold_active=p.held;
    publish_bus(c);
#endif
    atomic_store_explicit(&selected_mode, mode, memory_order_relaxed);
}
void fx_engine_select_filter(bool selected)
{
    fx_engine_select_mode(selected ? FX_FILTER : FX_DELAY);
}
#endif

enum { RING_FRAMES = 4 * AUDIO_RATE + 1, FADE_FRAMES = 480 };
#ifdef STM32F746xx
_Static_assert(ATOMIC_INT_LOCK_FREE == 2 && sizeof(unsigned) == 4, "Controls require lock-free words");
#define DELAY_MEMORY __attribute__((section(".sdram_bss.delay"), aligned(32)))
#else
#define DELAY_MEMORY
#endif
#ifdef XONE_SIGNATURE
#define delay_line fx_pool.tape
#else
static float delay_line[RING_FRAMES][CHANNELS] DELAY_MEMORY;
#endif
static atomic_uint xy, bpm100, inline_mode;
static unsigned write_pos, history, tap, next_tap, fade;
static float feedback, dry_mix, bass[CHANNELS], tone[CHANNELS];
#ifdef XONE_PERFORMANCE
static unsigned delay_gate;
#endif

static float clamp(float v, float low, float high)
{
    return v < low ? low : (v > high ? high : v);
}

void fx_engine_set_bpm(float bpm)
{
#ifdef XONE_SIGNATURE
    if (!isfinite(bpm)) return;
    FxControlBus c=fx_engine_controls(); c.global_bpm=clamp(bpm,60,180); publish_bus(c);
#endif
    if (isfinite(bpm))
        atomic_store_explicit(&bpm100, (unsigned)(clamp(bpm, 60, 180)*100 + 0.5f), memory_order_relaxed);
}

static void set_delay(float x, float y, bool down)
{
    if (!isfinite(x) || !isfinite(y)) return;
    unsigned level = (unsigned)(clamp(y, 0, 1)*65535 + 0.5f);
    unsigned word = (tempo_delay_band(x)<<16) | level | ((unsigned)down<<24);
    atomic_store_explicit(&xy, word, memory_order_relaxed);
}

#ifdef XONE_PERFORMANCE
void fx_engine_set_delay_pad(float x, float y, bool down)
{
#ifdef XONE_SIGNATURE
    fx_engine_set_pad(FX_TAPE,x,y,down,false);
#else
    set_delay(x, y, down);
#endif
}
#endif

void fx_engine_set_xy(float x, float y)
{
#ifdef XONE_SIGNATURE
    {
        FxControlBus c=fx_engine_controls();
        c.x_norm=x; c.y_norm=y; fx_engine_publish(c); return;
    }
#else
#ifdef XONE_DJ_FILTER
    unsigned mode = atomic_load_explicit(&selected_mode, memory_order_relaxed);
#ifdef XONE_STEREO_REVERB
    if (mode == FX_REVERB) {
        stereo_reverb_set_xy(x, y);
        return;
    }
#endif
#ifdef XONE_BEAT_ROLL
    if (mode == FX_ROLL) {
        beat_roll_set_xy(x, y);
        return;
    }
#endif
    if (mode == FX_FILTER) {
        dj_filter_set_xy(x, y);
        return;
    }
#endif
    unsigned controls = atomic_load_explicit(&xy, memory_order_relaxed);
    set_delay(x, y, (controls >> 24) != 0);
#endif
}

void fx_engine_set_inline(bool enabled)
{
#ifdef XONE_CLUB_UI
    enabled=false;
#endif
#ifdef XONE_SIGNATURE
    FxControlBus c=fx_engine_controls(); c.inline_mode=enabled; publish_bus(c);
#endif
    atomic_store_explicit(&inline_mode, enabled, memory_order_relaxed);
}

void fx_engine_init(void)
{
    /* History validity also allows a bounded reset of a previously used line. */
    write_pos = history = fade = 0;
    tap = next_tap = AUDIO_RATE / 2;
    feedback = dry_mix = 0;
    for (unsigned ch = 0; ch < CHANNELS; ++ch) bass[ch] = tone[ch] = 0;
#ifdef XONE_DJ_FILTER
    fx_engine_select_filter(false);
#endif
    fx_engine_set_bpm(120);
    set_delay(0.5f, 0, false);
#ifdef XONE_PERFORMANCE
    delay_gate = 0;
#endif
    fx_engine_set_inline(false);
#ifdef XONE_DJ_FILTER
    dj_filter_init();
#ifdef XONE_BEAT_ROLL
    beat_roll_init();
#ifdef XONE_STEREO_REVERB
    stereo_reverb_init();
    fx_engine_select_mode(FX_REVERB);
#ifdef XONE_SIGNATURE
    audible_mode=FX_REVERB;
    route_level=256; switch_state=FX_STATE_RUNNING; fx_render_frames=BLOCK_FRAMES;
    for (unsigned i=0;i<FX_COUNT;++i) remembered[i]=(PadSetting){0.5f,i==FX_DD7?0.5f:0,false,false};
    seen_tap=0; applied_revision=~0u;
    publish_bus((FxControlBus){.global_bpm=120,.x_norm=0.5f,.requested_fx=FX_PLAT});
    signature_init();
    tempo_phase_init();
#endif
#else
    fx_engine_select_mode(FX_ROLL);
#endif
#else
    fx_engine_select_filter(true);
#endif
#endif
}

static float read_tap(unsigned frames, unsigned ch)
{
    if (history < frames) return 0;
    unsigned pos = write_pos >= frames ? write_pos : write_pos + RING_FRAMES;
    return delay_line[pos - frames][ch];
}

#ifdef XONE_SIGNATURE
static void process_original(const int16_t *input, float *output, InputWindow *meter,FxMode mode)
#else
void fx_engine_process_block(const int16_t *input, int16_t *output, InputWindow *meter)
#endif
{
    unsigned controls = atomic_load_explicit(&xy, memory_order_relaxed);
    unsigned tempo = atomic_load_explicit(&bpm100, memory_order_relaxed);
    unsigned length = tempo_frames(tempo, tempo_delay_sixteenths((controls>>16) & 7));
    float y = (controls & 65535u) * (1.0f / 65535.0f);
    float target_feedback = 0.86f * y;
#ifdef XONE_SIGNATURE
    if (render_bus.hold_active) {
        length=fade?next_tap:tap;
        target_feedback=0.998f;
    }
#endif
    float target_dry = atomic_load_explicit(&inline_mode, memory_order_relaxed) ? 0.5f : 0;
#if defined(XONE_DJ_FILTER) && !defined(XONE_SIGNATURE)
    unsigned mode = atomic_load_explicit(&selected_mode, memory_order_relaxed);
#endif
#ifndef XONE_SIGNATURE
    audio_meter_block(input, meter);
#else
    (void)meter;
#endif
    if (!fade && length != tap) {
        next_tap = length;
        fade = FADE_FRAMES;
    }
    for (unsigned i = 0; i < FX_FRAMES; ++i) {
#ifdef XONE_SIGNATURE
        if (render_bus.hold_active && tape_freeze<240) ++tape_freeze;
        if (!render_bus.hold_active && tape_freeze) --tape_freeze;
        float freeze=tape_freeze/240.0f;
#endif
#ifdef XONE_PERFORMANCE
        if (mode == FX_DELAY && (controls >> 24)) {
            if (delay_gate < 128) ++delay_gate;
        } else if (delay_gate) --delay_gate;
#endif
        /* Same one-pole law as the OpenAV loopa delay, applied at 48 kHz. */
        feedback += 0.001f * (target_feedback - feedback);
        dry_mix += 0.004f * (target_dry - dry_mix);
        if (!target_dry && dry_mix < 1e-6f) dry_mix = 0;
        float blend = 1.0f - (float)fade / FADE_FRAMES;
        /* Raise the high-pass and darken the low-pass as feedback increases. */
        float hp = 0.012f + 0.02f * feedback;
        float lp = 0.58f - 0.38f * feedback;
        for (unsigned ch = 0; ch < CHANNELS; ++ch) {
            unsigned n = CHANNELS*i + ch;
            float wet = read_tap(tap, ch);
            if (fade) wet += blend * (read_tap(next_tap, ch) - wet);
            bass[ch] += hp * (wet - bass[ch]);
            tone[ch] += lp * (wet - bass[ch] - tone[ch]);
            float echo = feedback * tone[ch];
            /* Saturate only the recirculating signal. First repeats stay clean. */
            echo /= 1.0f + fabsf(echo) / 32768.0f;
            float send = input[n];
#ifdef XONE_PERFORMANCE
            send *= (float)delay_gate / 128;
#endif
#ifdef XONE_DJ_FILTER
            if (mode != FX_DELAY) send = 0;
#endif
#ifdef XONE_SIGNATURE
            send*=1-freeze;
            echo=tape_freeze==240?wet:echo+freeze*(wet-echo);
#endif
            delay_line[write_pos][ch] = send + echo;
            float mixed = wet + dry_mix * (input[n] - wet);
#ifdef XONE_SIGNATURE
            output[n]=mixed;
#else
            output[n] = audio_limit_sample((int16_t)clamp(mixed, -32768, 32767));
#endif
        }
        if (fade && --fade == 0) tap = next_tap;
        if (++write_pos == RING_FRAMES) write_pos = 0;
        if (history < RING_FRAMES) ++history;
    }
#if defined(XONE_DJ_FILTER) && !defined(XONE_SIGNATURE)
    dj_filter_mix_block(input, output, mode == FX_FILTER, target_dry != 0);
#ifdef XONE_BEAT_ROLL
    beat_roll_mix_block(input, output, mode == FX_ROLL, target_dry != 0, tempo);
#ifdef XONE_STEREO_REVERB
    stereo_reverb_mix_block(input, output, mode == FX_REVERB, target_dry != 0);
#endif
#endif
#endif
}

#ifdef XONE_SIGNATURE
static void init_tape(void) {
    write_pos=history=fade=delay_gate=tape_freeze=0;
    tap=next_tap=AUDIO_RATE/2; feedback=dry_mix=0;
    memset(bass,0,sizeof bass); memset(tone,0,sizeof tone);
}
static void init_color(void) { signature_enter(audible_mode); }
static void tape_block(const int16_t *in,float *out) { process_original(in,out,NULL,FX_TAPE); }
static void filter_block(const int16_t *in,float *out) { dj_filter_mix_block(in,out,true,render_bus.inline_mode); }
static void roll_block(const int16_t *in,float *out) { beat_roll_mix_block(in,out,true,render_bus.inline_mode,(unsigned)(render_bus.global_bpm*100+0.5f)); }
static void plate_block(const int16_t *in,float *out) { stereo_reverb_mix_block(in,out,true,render_bus.inline_mode); }
static void color_block(const int16_t *in,float *out) {
    signature_process(audible_mode,(unsigned)(render_bus.global_bpm*100+0.5f),render_phase,render_step,render_bus.inline_mode,in,out);
}
#include "fx_status.h"
const FxModule fx_table[FX_COUNT]={
    {init_tape,tape_block,tape_status},{dj_filter_init,filter_block,filter_status},
    {beat_roll_init,roll_block,roll_status},{stereo_reverb_init,plate_block,plate_status},
    {init_color,color_block,dub_status},{init_color,color_block,dark_status},
    {init_color,color_block,gate_status},{init_color,color_block,drive_status}
};
static void apply_controls(void) {
    float x=render_bus.x_norm,y=render_bus.y_norm;
    bool held=render_bus.hold_active, down=render_bus.touch_active;
    switch(audible_mode) {
    case FX_TAPE: set_delay(x,y,down); break;
    case FX_FILT: dj_filter_apply_pad(x,y,down||held); break;
    case FX_ROLL: beat_roll_apply_pad(x,y,down||held); break;
    case FX_PLAT: stereo_reverb_apply_pad(x,y,down); stereo_reverb_freeze(held); break;
    default:
        signature_apply_pad(audible_mode,x,y,down,held); break;
    }
}
void fx_engine_process_block(const int16_t *input,int16_t *output,uint32_t frames) {
    while (frames) {
        revision=atomic_load_explicit(&published,memory_order_acquire);
        render_bus=slots[revision&1];
        FxId request=render_bus.requested_fx;
        if (request!=audible_mode) switch_state=route_level?FX_STATE_FADING_OUT:FX_STATE_SWITCHING;
        else if (switch_state==FX_STATE_FADING_OUT || switch_state==FX_STATE_SWITCHING)
            switch_state=FX_STATE_FADING_IN;
        if (switch_state==FX_STATE_SWITCHING) {
            audible_mode=request;
            fx_table[request].init();
            applied_revision=~revision;
            switch_state=FX_STATE_FADING_IN;
        }
        if (audible_mode==request && applied_revision!=revision) {
            apply_controls();
            atomic_store_explicit(&bpm100,(unsigned)(render_bus.global_bpm*100+0.5f),memory_order_relaxed);
            atomic_store_explicit(&inline_mode,render_bus.inline_mode,memory_order_relaxed);
            applied_revision=revision;
        }
        unsigned n=frames<BLOCK_FRAMES?frames:BLOCK_FRAMES;
        if (switch_state==FX_STATE_FADING_OUT && n>route_level) n=route_level;
        fx_render_frames=n;
        if (seen_tap!=render_bus.tap_sync_flag) {
            tempo_phase_reset_audio();
            if (audible_mode==FX_ROLL) beat_roll_sync();
            seen_tap=render_bus.tap_sync_flag;
        }
        render_phase=tempo_phase_frames((unsigned)(render_bus.global_bpm*100+0.5f),&render_step,n);
        /* The classic mixers read the destination while blending their wet signal. */
        float scratch[BLOCK_WORDS]={0};
        fx_table[audible_mode].process(input,scratch);
        for (unsigned i=0;i<n;++i) {
            if (switch_state==FX_STATE_FADING_OUT && route_level) --route_level;
            if (switch_state==FX_STATE_FADING_IN && route_level<256) ++route_level;
            for (unsigned ch=0;ch<2;++ch) {
                float sample=scratch[2*i+ch]*(route_level/256.0f);
                float magnitude=fabsf(sample);
                if (magnitude>28672) {
                    float over=(float)(magnitude-28672);
                    magnitude=28672+over/(1+over/(0.98f*32768-28672));
                    sample=sample<0?-magnitude:magnitude;
                }
                output[2*i+ch]=(int16_t)sample;
            }
        }
        if (switch_state==FX_STATE_FADING_IN && route_level==256) switch_state=FX_STATE_RUNNING;
        input+=2*n; output+=2*n; frames-=n;
    }
}
void fx_engine_process_metered(const int16_t *input,int16_t *output,InputWindow *meter) {
#ifdef XONE_CLUB_UI
    InputWindow block={0};
    audio_meter_block(input,&block);
    for (unsigned ch=0;ch<CHANNELS;++ch) {
        fx_input_peak[ch]=block.peak[ch]/32768.0f;
        fx_input_rms[ch]=sqrtf((float)block.energy[ch]/BLOCK_FRAMES)/32768.0f;
        if (block.peak[ch]>meter->peak[ch]) meter->peak[ch]=block.peak[ch];
        meter->energy[ch]+=block.energy[ch];
    }
    meter->frames+=BLOCK_FRAMES;
#else
    audio_meter_block(input,meter);
#endif
    fx_engine_process_block(input,output,BLOCK_FRAMES);
}
#endif
