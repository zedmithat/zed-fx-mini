#include "fx_engine.h"
#if defined(SIGNATURE_BOARD_PROFILE) && defined(XONE_CLUB_UI)
#include "stm32f7xx.h"
volatile uint32_t module_stats[6][3];
#endif
#include "tempo_sync.h"
#include "fx_pool.h"
#include <string.h>
#include <math.h>
#include <stdatomic.h>
#ifdef XONE_SIGNATURE
#include "signature_fx.h"
#include "grain_fx.h"
#ifdef XONE_CLUB_UI
#include "series_route.h"
#ifdef XONE_SERIES_MATCH
#include "series_match.h"
#endif
#ifdef XONE_RETURN_TRIMS
#include "return_trim.h"
#endif
#endif
static FxMode audible_mode;
static FxSwitchState switch_state;
static unsigned route_level;
unsigned fx_render_frames=BLOCK_FRAMES;
#ifdef STM32F746xx
__attribute__((section(".sdram.fx_a"),aligned(32)))
#endif
FxPool fx_pool;
#ifdef STM32F746xx
__attribute__((section(".sdram.fx_b"),aligned(32)))
#endif
FxPool fx_pool_b;
FxShortPool short_pool[2];
unsigned fx_render_slot;
static FxControlBus render_bus;
#ifndef XONE_CLUB_UI
static FxControlBus slots[2];
#endif
#ifdef XONE_CLUB_UI
volatile float fx_input_peak[CHANNELS], fx_input_rms[CHANNELS];
#endif
static atomic_uint published;
typedef struct { float x,y; bool down,held; } PadSetting;
static PadSetting remembered[FX_COUNT];
static unsigned revision, applied_revision, seen_tap;

static uint32_t render_phase, render_step;
#ifdef XONE_CLUB_UI
typedef enum { STAGE_IDLE, STAGE_ON, STAGE_TAIL } StageState;
typedef struct {
    FxControlBus applied;
    StageState state;
    unsigned level,feed,revision,recorded,quiet,guard;
    bool fast_rise,playing,configured;
#ifdef XONE_SERIES_MATCH
    bool priming;
    unsigned warm_frames;
#elif defined(XONE_DUB_TAPE_PAIR)
    bool prime_tape;
#endif
} SeriesStage;
static SeriesStage stages[FX_BANKS];
static FxSeriesControl series_slots[2];

FxSeriesControl fx_series_controls(void)
{
    return series_slots[atomic_load_explicit(&published,memory_order_acquire)&1u];
}

FxControlBus fx_engine_controls(void)
{
    FxSeriesControl p=fx_series_controls();
    return p.bank[p.focus];
}

/* The UI is the only writer. Publish both stages and the shared clock as one snapshot. */
void fx_series_publish(FxSeriesControl p)
{
    if (p.focus>=FX_BANKS) return;
    for (unsigned i=0;i<FX_BANKS;++i) {
        FxId id=p.bank[i].requested_fx;
        if ((unsigned)id>=FX_COUNT || id==FX_FILT || id==FX_DRIV) return;
    }
    float bpm=p.bank[p.focus].global_bpm;
    if (!isfinite(bpm)) return;
    for (unsigned i=0;i<FX_BANKS;++i) {
        FxControlBus *c=&p.bank[i];
        if (!isfinite(c->x_norm) || !isfinite(c->y_norm)) return;
        c->x_norm=fmaxf(0,fminf(1,c->x_norm));
        c->y_norm=fmaxf(0,fminf(1,c->y_norm));
        c->global_bpm=fmaxf(60,fminf(180,bpm));
        c->tap_sync_flag=p.bank[p.focus].tap_sync_flag;
        c->inline_mode=false;
        if (!p.enabled[i]) c->touch_active=c->hold_active=false;
    }
    unsigned next=atomic_load_explicit(&published,memory_order_relaxed)+1;
    series_slots[next&1]=p;
    atomic_store_explicit(&published,next,memory_order_release);
}

static void publish_bus(FxControlBus c)
{
    FxSeriesControl p=fx_series_controls();
    p.bank[p.focus]=c;
    fx_series_publish(p);
}
#else
FxControlBus fx_engine_controls(void) {
    return slots[atomic_load_explicit(&published,memory_order_acquire)&1u];
}
/* Single foreground writer, preemptible by the audio IRQ. No retries in IRQ. */
static void publish_bus(FxControlBus c) {
    unsigned next=atomic_load_explicit(&published,memory_order_relaxed)+1;
    slots[next&1]=c;
    atomic_store_explicit(&published,next,memory_order_release);
}
#endif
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
#define delay_line FX_MEMORY->tape
#else
static float delay_line[RING_FRAMES][CHANNELS] DELAY_MEMORY;
#endif
static atomic_uint bpm100,inline_mode;
static struct {
    atomic_uint xy;
    unsigned write_pos,history,tap,next_tap,fade,delay_gate,tape_freeze;
#ifdef XONE_DELAY_VOICE
    uint32_t wow,flutter,motion_head;
#endif
    float feedback,dry_mix,bass[CHANNELS],tone[CHANNELS];
} tape_states[2];
#define tape_state tape_states[FX_SLOT]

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
    atomic_store_explicit(&tape_state.xy, word, memory_order_relaxed);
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
    unsigned controls = atomic_load_explicit(&tape_state.xy, memory_order_relaxed);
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
#ifdef XONE_SIGNATURE
    fx_render_slot=0;
#endif
    /* History validity also allows a bounded reset of a previously used line. */
    tape_state.write_pos = tape_state.history = tape_state.fade = 0;
    tape_state.tap = tape_state.next_tap = AUDIO_RATE / 2;
    tape_state.feedback = tape_state.dry_mix = 0;
    for (unsigned ch = 0; ch < CHANNELS; ++ch) tape_state.bass[ch] = tape_state.tone[ch] = 0;
#ifdef XONE_DJ_FILTER
    fx_engine_select_filter(false);
#endif
    fx_engine_set_bpm(120);
    set_delay(0.5f, 0, false);
#ifdef XONE_PERFORMANCE
    tape_state.delay_gate = 0;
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
#ifdef XONE_CLUB_UI
    memset(stages,0,sizeof stages);
#ifdef XONE_SERIES_MATCH
    match.valid=false;
#endif
    fx_series_publish((FxSeriesControl){.bank={
        {.requested_fx=FX_TAPE,.x_norm=0.5f,.global_bpm=120},
        {.requested_fx=FX_DD7,.x_norm=0.5f,.y_norm=0.5f,.global_bpm=120}},
        .focus=FX_BANK_B});
#endif
    signature_init();
    grain_tables_init();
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

#ifdef XONE_DELAY_VOICE
/* Fold a wrapping phase into a smooth bipolar curve, with zero slope at turns. */
static inline float tape_motion_wave(uint32_t phase)
{
    uint32_t folded=(phase&0x80000000u)?~phase:phase;
    float u=(float)(folded>>7)*(1.0f/16777216.0f);
    return u*u*(6.0f-4.0f*u)-1.0f;
}
#endif

static float read_tap(unsigned frames, unsigned ch)
{
    if (tape_state.history < frames) return 0;
    unsigned pos = tape_state.write_pos >= frames ? tape_state.write_pos : tape_state.write_pos + RING_FRAMES;
    return delay_line[pos - frames][ch];
}

#ifdef XONE_SIGNATURE
static void process_original(const int16_t *input, float *output, InputWindow *meter,FxMode mode)
#else
void fx_engine_process_block(const int16_t *input, int16_t *output, InputWindow *meter)
#endif
{
    unsigned controls = atomic_load_explicit(&tape_state.xy, memory_order_relaxed);
#ifdef XONE_CLUB_UI
    unsigned tempo = (unsigned)(render_bus.global_bpm*100+0.5f);
#else
    unsigned tempo = atomic_load_explicit(&bpm100, memory_order_relaxed);
#endif
    unsigned length = tempo_frames(tempo, tempo_delay_sixteenths((controls>>16) & 7));
    float y = (controls & 65535u) * (1.0f / 65535.0f);
    float target_feedback = 0.86f * y;
#ifdef XONE_SIGNATURE
    if (render_bus.hold_active) {
        length=tape_state.fade?tape_state.next_tap:tape_state.tap;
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
    if (!tape_state.fade && length != tape_state.tap) {
        tape_state.next_tap = length;
        tape_state.fade = FADE_FRAMES;
    }
    for (unsigned i = 0; i < FX_FRAMES; ++i) {
#ifdef XONE_SIGNATURE
        if (render_bus.hold_active && tape_state.tape_freeze<240) ++tape_state.tape_freeze;
        if (!render_bus.hold_active && tape_state.tape_freeze) --tape_state.tape_freeze;
        float freeze=tape_state.tape_freeze/240.0f;
#endif
#ifdef XONE_PERFORMANCE
        if (mode == FX_DELAY && (controls >> 24)) {
            if (tape_state.delay_gate < 128) ++tape_state.delay_gate;
        } else if (tape_state.delay_gate) --tape_state.delay_gate;
#endif
        /* Same one-pole law as the OpenAV loopa delay, applied at 48 kHz. */
        tape_state.feedback += 0.001f * (target_feedback - tape_state.feedback);
        tape_state.dry_mix += 0.004f * (target_dry - tape_state.dry_mix);
        if (!target_dry && tape_state.dry_mix < 1e-6f) tape_state.dry_mix = 0;
        float blend = 1.0f - (float)tape_state.fade / FADE_FRAMES;
        /* Raise the high-pass and darken the low-pass as feedback increases. */
#ifdef XONE_DELAY_VOICE
        /* Stereo-linked motion is confined to feedback. Never move the first hit.
           Phase increments are 0.53 Hz and 4.1 Hz at 48 kHz. */
        tape_state.wow+=47424u;
        tape_state.flutter+=366862u;
        float lag=9.0f+5.8f*tape_motion_wave(tape_state.wow)+tape_motion_wave(tape_state.flutter);
        unsigned whole=(unsigned)lag;
        float fraction=lag-whole;
        unsigned head=tape_state.motion_head++;
        unsigned a=(head-whole)&31u,b=(a-1u)&31u;
        float hp=0.01944f+0.012f*tape_state.feedback;
        float lp=0.552f-0.403f*tape_state.feedback;
        float drive=1.45f+0.9f*tape_state.feedback*tape_state.feedback;
        float inverse=32768.0f/drive;
#else
        float hp = 0.012f + 0.02f * tape_state.feedback;
        float lp = 0.58f - 0.38f * tape_state.feedback;
#endif
        for (unsigned ch = 0; ch < CHANNELS; ++ch) {
            unsigned n = CHANNELS*i + ch;
            float wet = read_tap(tape_state.tap, ch);
            if (tape_state.fade) wet += blend * (read_tap(tape_state.next_tap, ch) - wet);
            float replay=wet;
#ifdef XONE_DELAY_VOICE
            FX_SHORT.tape_motion[head&31u][ch]=wet;
            float v=FX_SHORT.tape_motion[a][ch];
            replay=v+fraction*(FX_SHORT.tape_motion[b][ch]-v);
#endif
            tape_state.bass[ch] += hp * (replay - tape_state.bass[ch]);
            tape_state.tone[ch] += lp * (replay - tape_state.bass[ch] - tape_state.tone[ch]);
            float echo = tape_state.feedback * tape_state.tone[ch];
            /* Saturate only the recirculating signal. First repeats stay clean. */
#ifdef XONE_DELAY_VOICE
            float u=clamp(echo*(drive/32768.0f),-3.0f,3.0f);
            float sq=u*u;
            echo=inverse*(u*(27.0f+sq)/(27.0f+9.0f*sq));
#else
            echo /= 1.0f + fabsf(echo) / 32768.0f;
#endif
            float send = input[n];
#ifdef XONE_PERFORMANCE
            send *= (float)tape_state.delay_gate / 128;
#endif
#ifdef XONE_DJ_FILTER
            if (mode != FX_DELAY) send = 0;
#endif
#ifdef XONE_SIGNATURE
            send*=1-freeze;
            echo=tape_state.tape_freeze==240?wet:echo+freeze*(wet-echo);
#endif
            delay_line[tape_state.write_pos][ch] = send + echo;
            float mixed = wet + tape_state.dry_mix * (input[n] - wet);
#ifdef XONE_SIGNATURE
            output[n]=mixed;
#else
            output[n] = audio_limit_sample((int16_t)clamp(mixed, -32768, 32767));
#endif
        }
        if (tape_state.fade && --tape_state.fade == 0) tape_state.tap = tape_state.next_tap;
        if (++tape_state.write_pos == RING_FRAMES) tape_state.write_pos = 0;
        if (tape_state.history < RING_FRAMES) ++tape_state.history;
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
#ifdef XONE_DELAY_VOICE
    tape_state.wow=tape_state.flutter=tape_state.motion_head=0;
    memset(FX_SHORT.tape_motion,0,sizeof FX_SHORT.tape_motion);
#endif
    tape_state.write_pos=tape_state.history=tape_state.fade=tape_state.delay_gate=tape_state.tape_freeze=0;
    tape_state.tap=tape_state.next_tap=AUDIO_RATE/2; tape_state.feedback=tape_state.dry_mix=0;
    memset(tape_state.bass,0,sizeof tape_state.bass); memset(tape_state.tone,0,sizeof tape_state.tone);
}
static void init_color(void) { signature_enter(audible_mode); }
static void tape_block(const int16_t *in,float *out) { process_original(in,out,NULL,FX_TAPE); }
static void filter_block(const int16_t *in,float *out) { dj_filter_mix_block(in,out,true,render_bus.inline_mode); }
static void roll_block(const int16_t *in,float *out) { beat_roll_mix_block(in,out,true,render_bus.inline_mode,(unsigned)(render_bus.global_bpm*100+0.5f)); }
static void plate_block(const int16_t *in,float *out) { stereo_reverb_mix_block(in,out,true,render_bus.inline_mode); }
static void color_block(const int16_t *in,float *out) {
    signature_process(audible_mode,(unsigned)(render_bus.global_bpm*100+0.5f),render_phase,render_step,render_bus.inline_mode,render_bus.free_time,in,out);
}
#include "fx_status.h"
#ifdef XONE_CLUB_UI
#include "club_fx.h"
#include "page_fx.h"
#endif
const FxModule fx_table[FX_COUNT]={
    {init_tape,tape_block,tape_status},{dj_filter_init,filter_block,filter_status},
    {beat_roll_init,roll_block,roll_status},{stereo_reverb_init,plate_block,plate_status},
    {init_color,color_block,dub_status},{init_color,color_block,dark_status},
    {init_color,color_block,gate_status},{init_color,color_block,drive_status},
    [FX_SPIR]={grain_enter_a,spiral_block,spiral_status},
    [FX_SHIM]={grain_enter_b,shimmer_block,shimmer_status},
    [FX_REVR]={grain_enter_a,reverse_block,reverse_status},
    [FX_COMB]={grain_enter_b,comb_block,comb_status},
    [FX_FRZE]={grain_enter_b,freeze_block,freeze_status},
#ifdef XONE_CLUB_UI
    [FX_FSHF]={club_fx_init,fshf_block,club_fx_status},
    [FX_TERA]={club_fx_init,tera_block,club_fx_status},
    [FX_SPRG]={club_fx_init,sprg_block,club_fx_status},
    [FX_CRYS]={club_fx_init,crys_block,club_fx_status},
    [FX_PONG]={club_fx_init,pong_block,club_fx_status},
    [FX_MPTC]={club_fx_init,mptc_block,club_fx_status},
    [FX_DUCK]={page_fx_init,duck_block,page_fx_status},
    [FX_PLUK]={page_fx_init,pluk_block,page_fx_status},
    [FX_PHAS]={page_fx_init,phas_block,page_fx_status},
    [FX_RESO]={page_fx_init,reso_block,page_fx_status},
    [FX_CHOR]={page_fx_init,chor_block,page_fx_status},
    [FX_RING]={page_fx_init,ring_block,page_fx_status},
    [FX_VORT]={page_fx_init,vort_block,page_fx_status},
#endif
};
static void apply_controls(void) {
    float x=render_bus.x_norm,y=render_bus.y_norm;
    bool held=render_bus.hold_active, down=render_bus.touch_active;
#ifdef XONE_CLUB_UI
    if (audible_mode>=FX_DUCK) { page_fx_controls(&render_bus); return; }
    if (audible_mode>=FX_FSHF) { club_fx_controls(&render_bus); return; }
#endif
    switch(audible_mode) {
    case FX_TAPE: set_delay(x,y,down); break;
    case FX_FILT: dj_filter_apply_pad(x,y,down||held); break;
    case FX_ROLL: beat_roll_apply_pad(x,y,down||held); break;
    case FX_PLAT: stereo_reverb_apply_pad(x,y,down); stereo_reverb_freeze(held); break;
    case FX_SPIR: case FX_SHIM: case FX_REVR: case FX_COMB: case FX_FRZE:
        grain_controls(&render_bus); break;
    default:
        signature_apply_pad(audible_mode,x,y,down,held); break;
    }
}
#ifdef XONE_CLUB_UI
/* The wet return and through-route have independent gains. Only the latter
   follows the muted input during spillover. All counters belong to the IRQ. */
enum { FEED_FRAMES=576, LEVEL_MAX=1728, QUIET_FRAMES=4800 };
static const float quiet_pcm=5.827065f; /* 32768 * 10^(-75/20) */
static StageBlock a_block,b_block;
static int16_t interstage[BLOCK_WORDS],feed_pcm[BLOCK_WORDS];
static const int16_t silence[BLOCK_WORDS];

static unsigned echo_span(const FxControlBus *c)
{
    unsigned bpm=(unsigned)(c->global_bpm*100+0.5f);
    if (c->requested_fx>=FX_DUCK) return page_tail_span(c->requested_fx);
    if (c->requested_fx>=FX_FSHF) return club_tail_span(c->requested_fx);
    switch (c->requested_fx) {
    case FX_TAPE: {
        unsigned goal=tempo_frames(bpm,tempo_delay_sixteenths(tempo_delay_band(c->x_norm)));
        unsigned current=tape_state.tap>tape_state.next_tap?tape_state.tap:tape_state.next_tap;
        return goal>current?goal:current;
    }
    case FX_DD7: {
        unsigned goal=c->free_time?dub_free_frames(c->x_norm):dub_frames(c->x_norm,bpm);
        unsigned current=dub_tail_span();
        return goal>current?goal:current;
    }
    case FX_SPIR: case FX_REVR: return grain_tail_span(c->requested_fx);
    case FX_BLKH: return 5000; /* Longest modulated line is just over 103 ms. */
    default: return 0;
    }
}

static void monitor_tail(SeriesStage *st,const float *wet,unsigned n)
{
    if (st->feed) return;
    /* A block peak is the stereo envelope. A pending repeat extends its hold
       time so a sparse delay never loses the next echo in a silent gap. */
    for (unsigned j=0;j<2*n;++j) {
        if (fabsf(wet[j])>=quiet_pcm) { st->quiet=0; return; }
    }
    st->quiet+=n;
    if (st->quiet>=QUIET_FRAMES && st->quiet>=st->guard+BLOCK_FRAMES)
        *st=(SeriesStage){0};
}

/* A UI publication can change only the other slot. Do not recalculate this
   slot's coefficients on a focus change or an unrelated finger movement. */
static bool controls_changed(const FxControlBus *a,const FxControlBus *b)
{
    return a->requested_fx!=b->requested_fx || a->global_bpm!=b->global_bpm ||
           a->x_norm!=b->x_norm || a->y_norm!=b->y_norm ||
           a->hold_active!=b->hold_active || a->touch_active!=b->touch_active ||
           a->free_time!=b->free_time || a->tap_sync_flag!=b->tap_sync_flag;
}

static void render_stage(unsigned bank,const FxSeriesControl *p,const int16_t *in,StageBlock *block)
{
    fx_render_slot=bank;
    SeriesStage *st=&stages[bank];
    FxControlBus next=p->bank[bank];
    bool enabled=p->enabled[bank];
    bool replace=st->state!=STAGE_IDLE && next.requested_fx!=st->applied.requested_fx;
    unsigned n=fx_render_frames;
    if (st->state==STAGE_IDLE || ((!enabled || replace) && !st->level)) {
#ifdef XONE_SERIES_MATCH
        if (bank==FX_BANK_B) match.valid=false;
#endif
        if (!enabled) {
            *st=(SeriesStage){0};
            memset(block,0,sizeof *block);
            return;
        }
        *st=(SeriesStage){.state=STAGE_ON,.feed=FEED_FRAMES,.fast_rise=replace,
                          .revision=~revision,.applied=next};
#ifdef XONE_SERIES_MATCH
        /* Keep an already live wet path while the other stage fills. Cold
           simultaneous startup still goes straight through both processors. */
        const SeriesStage *other=&stages[1-bank];
        st->priming=other->state==STAGE_ON && other->level==LEVEL_MAX;
        if (st->priming) st->fast_rise=false;
#elif defined(XONE_DUB_TAPE_PAIR)
        /* A live DD-7 remains the only return until the new TAPE tap is valid.
           Do not expose slot A when both slots are started together. */
        st->prime_tape=bank==FX_BANK_B && next.requested_fx==FX_TAPE &&
            stages[0].state==STAGE_ON && stages[0].level==LEVEL_MAX &&
            stages[0].applied.requested_fx==FX_DD7;
#endif
        audible_mode=next.requested_fx;
        fx_table[audible_mode].init();
        replace=false;
    }
    FxId id=st->applied.requested_fx;
#ifdef XONE_DUB_TAPE_PAIR
    bool dub_tape=bank==FX_BANK_B && id==FX_TAPE && stages[0].applied.requested_fx==FX_DD7;
    if (bank==FX_BANK_B)
        in=series_feed(in,&a_block,interstage,enabled || st->feed,n,dub_tape);
#endif
    bool capture=id==FX_FRZE || id==FX_ROLL;
    bool trigger=enabled && !replace && (next.touch_active || next.hold_active);
    if (!replace && enabled) {
        st->state=STAGE_ON;
        if (capture && !st->playing) {
            unsigned bpm=(unsigned)(next.global_bpm*100+0.5f);
            unsigned required=id==FX_FRZE?FREEZE_CAP:288000000u/(bpm*(beat_roll_divisor(next.x_norm)/4u));
            if (trigger && st->recorded>=required) st->playing=true;
            else if (st->recorded<AUDIO_RATE) st->recorded+=n;
        }
        /* Keep the read head moving during the outer 18 ms release. */
        next.touch_active=!capture || st->playing;
        if (capture && !st->playing) next.hold_active=false;
        if (st->revision!=revision || st->applied.touch_active!=next.touch_active) {
            st->revision=revision;
            if (!st->configured || controls_changed(&st->applied,&next)) {
                st->configured=true;
                st->applied=next;
                audible_mode=id;
                render_bus=next;
                apply_controls();
            }
        }
    } else if (!replace && !capture && st->state==STAGE_ON) {
        st->state=STAGE_TAIL;
        st->quiet=0;
        st->guard=echo_span(&st->applied);
        /* Release infinite feedback without reopening a frozen input. */
        if (st->applied.hold_active) {
            st->applied.hold_active=false;
            if (id==FX_TAPE || id==FX_PLAT || id==FX_DD7 || id==FX_BLKH)
                st->applied.touch_active=false;
            audible_mode=id;
            render_bus=st->applied;
            apply_controls();
        }
    }
    bool tail=st->state==STAGE_TAIL;
    bool up=!replace && (!capture || (trigger && st->playing));
    unsigned delta=(replace || (up && st->fast_rise))?6:((capture && !up)?2:3);
    bool ramp=tail?st->feed!=0:st->feed!=FEED_FRAMES;
#ifdef XONE_SERIES_MATCH
    if (stages[1-bank].state!=STAGE_ON) st->priming=false;
    unsigned wait=st->priming?n:0;
    /* With a live return keep the old wet signal until the slowest line
       has arrived. Reverse needs the older Hann head at the next seam. */
    unsigned warm=0;
    if (st->priming) {
        switch (id) {
        case FX_REVR: warm=3*(grain_tail_span(id)/4); break;
        case FX_BLKH: warm=5000; break;
        case FX_PLAT: warm=3083; break;
        case FX_SHIM: warm=3529; break;
        default: break;
        }
    }
#elif defined(XONE_DUB_TAPE_PAIR)
    /* Keep recording during pre-roll, including partial DMA blocks. */
    unsigned wait=0;
    if (st->prime_tape) {
        if (dub_tape && stages[0].state==STAGE_ON && tape_state.history<tape_state.tap)
            wait=tape_state.tap-tape_state.history;
        st->prime_tape=wait>=n;
    }
#else
    const unsigned wait=0;
#endif
    for (unsigned i=0;i<n;++i) {
        if (up && i>=wait) st->level=st->level+delta<LEVEL_MAX?st->level+delta:LEVEL_MAX;
        else st->level=st->level>delta?st->level-delta:0;
        float wet=st->level*(1.0f/LEVEL_MAX);
        block->mix[i]=wet;
        if (ramp) {
            if (tail) { if (st->feed) --st->feed; }
            else if (st->feed<FEED_FRAMES) ++st->feed;
            float feed=st->feed*(1.0f/FEED_FRAMES);
            feed_pcm[2*i]=(int16_t)(feed*in[2*i]);
            feed_pcm[2*i+1]=(int16_t)(feed*in[2*i+1]);
            block->route[i]=wet<feed?wet:feed;
        } else block->route[i]=tail?0:wet;
    }
    if (st->level==LEVEL_MAX || !enabled) st->fast_rise=false;
    audible_mode=id;
    render_bus=st->applied;
    memset(block->wet,0,2*n*sizeof(float));
#ifdef SIGNATURE_BOARD_PROFILE
    uint32_t started=DWT->CYCCNT;
#endif
    fx_table[id].process(ramp?feed_pcm:(tail?silence:in),block->wet);
#ifdef XONE_RETURN_TRIMS
    /* Measure the audible tail after trim, including the muted-input decay. */
    trim_wet_block(id,block->wet,n);
#endif
#ifdef XONE_SERIES_MATCH
    if (st->priming && up) {
        /* Detect actual wet arrival, including modulation, arbitrary tempo,
           partial blocks and late captures. Never open a dry output path. */
        unsigned skip=warm>st->warm_frames?warm-st->warm_frames:0;
        if (st->warm_frames<REVERSE_CAP) st->warm_frames+=n;
        for (unsigned i=skip;i<n;++i) {
            if (st->priming && fabsf(block->wet[2*i])<1 && fabsf(block->wet[2*i+1])<1) continue;
            st->priming=false;
            st->level+=3;
            block->mix[i]=block->route[i]=st->level*(1.0f/LEVEL_MAX);
        }
    }
    if (bank==FX_BANK_B) {
#ifdef TEST_SERIES_TAP
        extern void observe_second_wet(const float *,unsigned);
        observe_second_wet(block->wet,n);
#endif
        match_series(stages[0].applied.requested_fx,&st->applied,
                     &a_block,block,interstage,n,trigger && st->playing,
                     stages[0].state!=STAGE_IDLE,up && !tail);
    }
#endif
#ifdef SIGNATURE_BOARD_PROFILE
    uint32_t cost=DWT->CYCCNT-started;
    if (id>=FX_FSHF && id<=FX_MPTC) {
        volatile uint32_t *stats=module_stats[id-FX_FSHF];
        if (cost>stats[0]) stats[0]=cost;
        stats[1]+=cost;
        ++stats[2];
    }
#endif
    if (tail && !replace) {
        if (!ramp) monitor_tail(st,block->wet,n);
#ifdef XONE_SERIES_MATCH
    } else if (!st->level && !replace && (!enabled || (capture && st->playing && !trigger))) {
        /* A cold capture can be armed before its first nonzero sample. */
#else
    } else if (!st->level && !replace && (!enabled || (capture && st->playing))) {
#endif
        /* Start a fresh pre-roll after release. No stale loop on retrigger. */
        *st=(SeriesStage){0};
    }
}

void fx_engine_process_block(const int16_t *input,int16_t *output,uint32_t frames)
{
    while (frames) {
        revision=atomic_load_explicit(&published,memory_order_acquire);
        const FxSeriesControl *p=&series_slots[revision&1];
        unsigned n=frames<BLOCK_FRAMES?frames:BLOCK_FRAMES;
        fx_render_frames=n;
        unsigned tempo=(unsigned)(p->bank[0].global_bpm*100+0.5f);
        atomic_store_explicit(&bpm100,tempo,memory_order_relaxed);
#ifdef CDJ_LINK_SYNC
        tempo_link_audio(p->link_serial,p->link_beat,p->link_reacquire);
#endif
        if (seen_tap!=p->bank[0].tap_sync_flag) {
            tempo_phase_reset_audio();
            for (unsigned i=0;i<2;++i) if (stages[i].state==STAGE_ON && stages[i].applied.requested_fx==FX_ROLL) {
                fx_render_slot=i;
                beat_roll_sync();
            }
            seen_tap=p->bank[0].tap_sync_flag;
        }
        render_phase=tempo_phase_frames(tempo,&render_step,n);
        render_stage(FX_BANK_A,p,input,&a_block);
#ifdef XONE_DUB_TAPE_PAIR
        render_stage(FX_BANK_B,p,input,&b_block);
#else
        const int16_t *source=series_feed(input,&a_block,interstage,p->enabled[1] || stages[1].feed,n,false);
        render_stage(FX_BANK_B,p,source,&b_block);
#endif
        series_return(&a_block,&b_block,output,n);
        input+=2*n; output+=2*n; frames-=n;
    }
}
#else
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
#endif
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
