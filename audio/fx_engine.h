#pragma once
#include "audio_block.h"
#include <stdbool.h>

/* Call init before enabling audio. Foreground setters are single-writer;
   controls are sampled once per audio block. XY is normalized to [0,1]. */
void fx_engine_init(void);
void fx_engine_set_bpm(float bpm);
void fx_engine_set_xy(float x, float y);
void fx_engine_set_inline(bool enabled);
#ifdef XONE_PERFORMANCE
void fx_engine_set_delay_pad(float x, float y, bool down);
#endif
#ifdef XONE_DJ_FILTER
/* Retain the original eight IDs for the legacy panel and regression builds. */
typedef enum { FX_TAPE, FX_FILT, FX_ROLL, FX_PLAT, FX_DD7, FX_BLKH, FX_GATE, FX_DRIV,
       FX_SPIR, FX_SHIM, FX_REVR, FX_COMB, FX_FRZE,
#ifdef XONE_CLUB_UI
       FX_FSHF, FX_TERA, FX_SPRG, FX_CRYS, FX_PONG, FX_MPTC,
       FX_DUCK, FX_PLUK, FX_PHAS, FX_RESO, FX_CHOR, FX_RING, FX_VORT,
#endif
       FX_COUNT,
       FX_DELAY=FX_TAPE, FX_FILTER=FX_FILT, FX_REVERB=FX_PLAT, FX_DD7_DUB=FX_DD7,
       FX_BLACKHOLE=FX_BLKH, FX_GATER=FX_GATE, FX_DRIVE_FILTER=FX_DRIV } FxId;
typedef FxId FxMode;
#ifdef XONE_SIGNATURE
typedef enum { FX_STATE_RUNNING, FX_STATE_FADING_OUT, FX_STATE_SWITCHING, FX_STATE_FADING_IN } FxSwitchState;
typedef struct {
    float x_norm, y_norm, global_bpm;
    bool touch_active, hold_active, inline_mode, free_time;
    unsigned tap_sync_flag;
    FxId requested_fx;
} FxControlBus;
#ifdef XONE_CLUB_UI
enum { FX_BANK_A, FX_BANK_B, FX_BANKS };
typedef struct {
    FxControlBus bank[FX_BANKS];
    bool enabled[FX_BANKS];
    unsigned focus;
#ifdef CDJ_LINK_SYNC
    /* One event stream for both slots, retained across intervening UI writes. */
    uint32_t link_serial;
    uint8_t link_beat;
    bool link_reacquire;
#endif
} FxSeriesControl;
FxSeriesControl fx_series_controls(void);
void fx_series_publish(FxSeriesControl pair);
#endif
typedef struct { char field[3][26]; } FxStatusText;
typedef struct {
    void (*init)(void);
    void (*process)(const int16_t *in,float *out);
    void (*get_status_text)(const FxControlBus *controls,FxStatusText *text);
} FxModule;
extern const FxModule fx_table[FX_COUNT];
FxControlBus fx_engine_controls(void);
void fx_engine_publish(FxControlBus controls);
void fx_engine_set_pad(FxId id,float x,float y,bool down,bool hold);
void fx_engine_tap(void);
void fx_engine_process_block(const int16_t *in,int16_t *out,uint32_t frames);
#endif
void fx_engine_select_mode(FxMode mode);
#ifdef SIGNATURE_BOARD_PROFILE
FxMode fx_engine_audible_mode(void);
#endif
void fx_engine_select_filter(bool selected);
#endif
void fx_engine_process_metered(const int16_t *input,int16_t *output,InputWindow *meter);
#ifndef XONE_SIGNATURE
#define fx_engine_process_block fx_engine_process_metered
#endif
