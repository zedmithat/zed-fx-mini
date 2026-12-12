#include "filter_panel.h"
#include "dj_filter.h"
#ifdef XONE_STEREO_REVERB
#include "stereo_reverb.h"
#endif
#ifdef XONE_BEAT_ROLL
#include "beat_roll.h"
#endif
#include "fx_engine.h"
#ifdef XONE_SIGNATURE
#include "signature_fx.h"
#include <string.h>
static bool pack_page, midi_source;
#endif
#ifdef XONE_AUTO_TEMPO
#include "auto_tempo.h"
static bool automatic = true, tracking;
#endif
#ifdef XONE_PERFORMANCE
#include "tempo_sync.h"
static TempoSync tempo;
static bool hold;
static float delay_x = 0.5f, delay_y;
#endif
#include "stm32746g_discovery_lcd.h"
#include "stm32746g_discovery_ts.h"
#include <math.h>

enum { LEFT = 12, RIGHT = 467, TOP = 107, BOTTOM = 231 };
static const uint32_t panel = 0xff1a242b, bg = 0xff0d1117, accent = 0xff44cba1, fg = 0xffe3e8ed;
typedef struct { int x, width; FxMode mode; const char *name; } Tab;
#ifdef XONE_STEREO_REVERB
enum { ROUTING_X = 366 };
static FxMode mode = FX_REVERB;
#ifdef XONE_SIGNATURE
static const Tab original_tabs[]={{8,80,FX_FILTER,"FILTER"},{91,72,FX_DELAY,"DELAY"},
                                  {166,65,FX_ROLL,"ROLL"},{234,85,FX_REVERB,"REVERB"}};
static const Tab pack_tabs[]={{8,80,FX_DD7_DUB,"DD-7"},{91,72,FX_BLACKHOLE,"DARK"},
                              {166,73,FX_GATER,"GATER"},{242,77,FX_DRIVE_FILTER,"DRIVE"}};
#define choices (pack_page ? pack_tabs : original_tabs)
#define TAB_COUNT 4u
#else
static const Tab choices[] = {{8,86,FX_FILTER,"FILTER"}, {98,78,FX_DELAY,"DELAY"},
                              {180,70,FX_ROLL,"ROLL"}, {254,108,FX_REVERB,"REVERB"}};
#endif
#else
enum { ROUTING_X = 298 };
#ifdef XONE_BEAT_ROLL
static FxMode mode = FX_ROLL;
static const Tab choices[] = {{8,94,FX_FILTER,"FILTER"}, {106,94,FX_DELAY,"DELAY"},
                              {204,90,FX_ROLL,"ROLL"}};
#else
static FxMode mode = FX_FILTER;
static const Tab choices[] = {{8,132,FX_FILTER,"FILTER"}, {144,132,FX_DELAY,"DELAY"}};
#endif
#endif
static bool inline_mode, was_down, pad_gesture, active;
static int px = 240, py = BOTTOM;
#ifndef TAB_COUNT
#define TAB_COUNT (sizeof choices / sizeof choices[0])
#endif
#ifdef XONE_SIGNATURE
static int last_x[4]={240,240,240,240}, last_y[4]={BOTTOM,BOTTOM,BOTTOM,BOTTOM};
static int pad_top(void) { return mode>=FX_DD7_DUB ? TOP+24 : TOP; }
#else
static int pad_top(void) { return TOP; }
#endif

static void box(int x, int y, int w, int h, uint32_t color)
{
    BSP_LCD_SetTextColor(color);
    BSP_LCD_FillRect(x,y,w,h);
}

static void label(int x, int y, const char *value, uint32_t ink, uint32_t paper)
{
    BSP_LCD_SetFont(&Font16);
    BSP_LCD_SetTextColor(ink);
    BSP_LCD_SetBackColor(paper);
    BSP_LCD_DisplayStringAt(x,y,(uint8_t *)value,LEFT_MODE);
}

static void tabs(void)
{
    for (unsigned i = 0; i < TAB_COUNT; ++i) {
        const Tab *tab = &choices[i];
        uint32_t fill = tab->mode == mode ? accent : panel;
        box(tab->x,5,tab->width,33,fill);
        label(tab->x+6,13,tab->name,tab->mode == mode ? bg : fg,fill);
    }
#ifdef XONE_SIGNATURE
    box(322,5,40,33,panel);
    label(336,13,pack_page ? "<" : ">",fg,panel);
#endif
    box(ROUTING_X,5,472-ROUTING_X,33,panel);
    label(ROUTING_X+9,13,inline_mode ? "INLINE" : "KILL-DRY",fg,panel);
}

static void marker(uint32_t color)
{
    int x0 = px-9 < LEFT ? LEFT : px-9, x1 = px+9 > RIGHT ? RIGHT : px+9;
    int y0 = py-9 < pad_top() ? pad_top() : py-9, y1 = py+9 > BOTTOM ? BOTTOM : py+9;
#ifdef XONE_PERFORMANCE
    uint32_t halo = color == panel ? panel : 0xff287460;
    if (py > pad_top()) box(x0,py-1,x1-x0+1,1,halo);
    if (py < BOTTOM) box(x0,py+1,x1-x0+1,1,halo);
    if (px > LEFT) box(px-1,y0,1,y1-y0+1,halo);
    if (px < RIGHT) box(px+1,y0,1,y1-y0+1,halo);
#endif
    box(x0,py,x1-x0+1,1,color);
    box(px,y0,1,y1-y0+1,color);
}

static void number(char *field, unsigned width, unsigned value)
{
    do {
        field[--width] = (char)('0' + value % 10);
        value /= 10;
    } while (width && value);
}

static void status(void)
{
    box(8,239,464,26,bg);
#ifdef XONE_SIGNATURE
    if (mode>=FX_DD7_DUB) {
        float x=(float)(px-LEFT)/(RIGHT-LEFT),y=(float)(BOTTOM-py)/(BOTTOM-pad_top());
        unsigned band=signature_band(x);
        static const char *const dub_notes[]={"1/32","1/16","1/8","3/16D","1/4"};

        char left[16]="",right[16]="";
        const char *first=left,*second=right,*title="";
        if (mode==FX_DD7_DUB) {
            first=dub_notes[band];
            memcpy(right,"FB    %",8);
            number(right+3,3,(unsigned)lroundf(100*dub_feedback(y)));
            if (hold) second="FB 99.8%";
            title=hold ? "DD-7 DUB   /   FROZEN" : "DD-7 DUB   /   HOLD TO FREEZE";
        } else {
            FxControlBus controls=fx_engine_controls();
            controls.requested_fx=mode; controls.x_norm=x; controls.y_norm=y;
            controls.hold_active=hold;
            FxStatusText status_text;
            fx_table[mode].get_status_text(&controls,&status_text);
            static char detail[2][26];
            strcpy(detail[0],status_text.field[0]); strcpy(detail[1],status_text.field[1]);
            first=detail[0]; second=detail[1];
            title=mode==FX_BLACKHOLE?"BLACKHOLE DARK REVERB":(mode==FX_GATER?"SYNC GATER":"DRIVE + SCULPT");
        }
        box(LEFT,TOP,RIGHT-LEFT+1,22,panel);
        label(LEFT+4,TOP+2,first,fg,panel);
        label(RIGHT-4-(int)strlen(second)*11,TOP+2,second,accent,panel);
        label(12,244,title,fg,bg);
        return;
    }
#endif
    if (mode == FX_DELAY) {
#ifdef XONE_PERFORMANCE
        static const char *const names[] = {"1/8","3/16","1/4","1/2","1/1"};
        unsigned band = tempo_delay_band(delay_x);
        unsigned frames = tempo_frames(tempo.bpm100,tempo_delay_sixteenths(band));
        char detail[] = "     ms     FB    %";
        number(detail,4,(frames+24)/48);
        number(&detail[15],3,(unsigned)lroundf(86*delay_y));
        label(12,244,names[band],fg,bg);
        label(85,244,detail,fg,bg);
#else
        label(12,244,"120 BPM   1/4   500 ms   FB 0%",fg,bg);
#endif
#ifdef XONE_STEREO_REVERB
    } else if (mode == FX_REVERB) {
        if (active) {
            char line[] = "DECAY 0.00 s     DAMPING    %";
            unsigned time = 35u + (unsigned)(465*(px-LEFT)/(RIGHT-LEFT));
            number(&line[6],1,time/100);
            line[8] = '0'; line[9] = '0';
            number(&line[8],2,time%100);
            number(&line[25],3,(unsigned)(100*(BOTTOM-py)/(BOTTOM-TOP)));
            label(12,244,line,fg,bg);
        } else label(12,244,"X: DECAY   Y: DAMPING   HP: 150 Hz",fg,bg);
#endif
#ifdef XONE_BEAT_ROLL
    } else if (mode == FX_ROLL) {
        if (active) {
            char line[] = "120 BPM   1/     HIGH-PASS    %";
#ifdef XONE_PERFORMANCE
            number(line,3,(tempo.bpm100+50)/100);
            if (tempo.bpm100 < 9950) line[0] = ' ';
#endif
            number(&line[12],2,beat_roll_divisor((float)(px-LEFT)/(RIGHT-LEFT)));
            number(&line[27],3,(unsigned)(100*(BOTTOM-py)/(BOTTOM-TOP)));
            label(12,244,line,fg,bg);
        } else label(12,244,"X: 1/4 - 1/64   Y: HIGH-PASS",fg,bg);
#endif
    } else if (!active) {
        label(12,244,"X: CUTOFF       Y: RESONANCE / DRIVE",fg,bg);
    } else {
        float x = (float)(px-LEFT)/(RIGHT-LEFT);
        float y = (float)(BOTTOM-py)/(BOTTOM-TOP);
        unsigned q100 = (unsigned)lroundf(100*(0.70710678f+3.29289322f*y*y));
        char line[] = "      Hz   Q 0.00   DRIVE    %";
        number(line,5,(unsigned)lroundf(dj_filter_hz(x)));
        number(&line[13],1,q100/100);
        number(&line[15],2,q100%100);
        number(&line[26],3,(unsigned)lroundf(100*y));
        label(12,244,line,fg,bg);
    }
}

static void draw_pad(void)
{
    box(LEFT,TOP,RIGHT-LEFT+1,BOTTOM-TOP+1,panel);
#ifndef XONE_PERFORMANCE
    if (mode == FX_DELAY) label(157,159,"DUB TAPE DELAY",fg,panel);
#endif
    status();
}

#ifdef XONE_PERFORMANCE
static void tempo_bar(bool tapping)
{
    char bpm[] = "   .0 BPM";
    unsigned tenths = (tempo.bpm100+5)/10;
    number(bpm,3,tenths/10);
    number(&bpm[4],1,tenths%10);
#ifdef XONE_AUTO_TEMPO
    box(8,43,102,49,panel);
    label(9,46,bpm,fg,panel);
    const char *source=automatic ? (tracking ? "AUTO LOCK" : "AUTO SEEK") : "MANUAL";
#ifdef XONE_SIGNATURE
    if (midi_source) source="MIDI";
#endif
    label(12,70,source,
          automatic && tracking ? accent : fg,panel);
#else
    label(9,60,bpm,fg,bg);
#endif
    box(114,43,56,49,tapping ? accent : panel);
    label(125,60,"TAP",tapping ? bg : fg,tapping ? accent : panel);
    box(176,43,68,49,hold ? accent : panel);
    label(187,60,"HOLD",hold ? bg : fg,hold ? accent : panel);
}
#endif

static void publish_pad(void)
{
    float x = (float)(px-LEFT)/(RIGHT-LEFT), y = (float)(BOTTOM-py)/(BOTTOM-pad_top());
#ifdef XONE_SIGNATURE
    FxControlBus c=fx_engine_controls();
    c.requested_fx=mode; c.x_norm=x; c.y_norm=y; c.touch_active=active; c.hold_active=hold;
    fx_engine_publish(c);
    return;
#endif
    if (mode == FX_FILTER) dj_filter_set_pad(x,y,active);
#ifdef XONE_STEREO_REVERB
    if (mode == FX_REVERB) stereo_reverb_set_pad(x,y,active);
#endif
#ifdef XONE_BEAT_ROLL
    if (mode == FX_ROLL) beat_roll_set_pad(x,y,active);
#endif
#ifdef XONE_PERFORMANCE
    if (mode == FX_DELAY) {
        delay_x = x;
        delay_y = y;
        fx_engine_set_delay_pad(x,y,active);
    }
#endif
}

bool filter_panel_init(void)
{
    if (BSP_TS_Init(480,272) != TS_OK) {
        label(20,130,"FT5336 INIT FAILED",fg,bg);
        return false;
    }
#ifdef XONE_PERFORMANCE
    tempo_sync_init(&tempo);
    tempo_bar(false);
#endif
    tabs();
    draw_pad();
    return true;
}

#ifdef XONE_SIGNATURE
/* Call from the foreground after dequeueing timestamped UART bytes. */
void filter_panel_midi_byte(uint8_t byte,uint32_t time_us)
{
    if (byte!=0xFA && byte!=0xF8) return;
    bool redraw=!midi_source;
    automatic=false;
    tracking=false;
    midi_source=true;
    if (tempo_sync_midi_byte(&tempo,byte,time_us)) {
        fx_engine_set_bpm(tempo.bpm100/100.0f);
        redraw=true;
    }
    if (redraw) { tempo_bar(false); status(); }
}
#endif

void filter_panel_poll(void)
{
#ifdef XONE_AUTO_TEMPO
    unsigned measured=auto_tempo_poll();
    if (automatic && (tracking!=(measured!=0) || (measured && measured!=tempo.bpm100))) {
        tracking=measured!=0;
        if (tracking) {
            tempo.bpm100=measured;
            fx_engine_set_bpm(measured/100.0f);
        }
        tempo_bar(false);
        status();
    }
#endif
    TS_StateTypeDef touch = {0};
    if (BSP_TS_GetState(&touch) != TS_OK) return;
    bool down = touch.touchDetected != 0;
    int x = touch.touchX[0], y = touch.touchY[0];
    if (down && !was_down) {
#ifdef XONE_PERFORMANCE
        if (y >= 43 && y < 92) {
#ifdef XONE_AUTO_TEMPO
            if (x>=8 && x<110) {
#ifdef XONE_SIGNATURE
                midi_source=false;
#endif
                automatic=!automatic;
                tracking=false;
                tempo.have_tap=false;
                tempo_bar(false);
            }
#endif
            if (x >= 114 && x < 170) {
#ifdef XONE_SIGNATURE
                midi_source=false;
#endif
#ifdef XONE_AUTO_TEMPO
                automatic=false;
                tracking=false;
                if (!tempo.have_tap || HAL_GetTick()-tempo.last_tap_ms>=200)
                    auto_tempo_reset_tracking();
#endif
                if (tempo_sync_tap(&tempo,HAL_GetTick()))
                    fx_engine_set_bpm(tempo.bpm100 / 100.0f);
                tempo_bar(true);
                status();
            } else if (x >= 176 && x < 244) {
                hold = !hold;
#ifdef XONE_SIGNATURE
                if (mode==FX_DD7_DUB) { publish_pad(); status(); }
#endif
                tempo_bar(false);
            }
        }
#endif
        if (y >= 5 && y < 38) {
            if (x >= ROUTING_X && x < 472) {
                inline_mode = !inline_mode;
                fx_engine_set_inline(inline_mode);
            }
#ifdef XONE_SIGNATURE
            else if (x>=322 && x<362) pack_page=!pack_page;
#endif
            else {
                for (unsigned i = 0; i < TAB_COUNT; ++i) {
                    const Tab *tab = &choices[i];
                    if (x < tab->x || x >= tab->x + tab->width) continue;
                    if (tab->mode == mode) break;
#ifdef XONE_PERFORMANCE
                    if (active) {
                        active = false;
                        publish_pad();
                    }
                    hold = false;
                    tempo_bar(false);
#endif
                    mode = tab->mode;
#ifdef XONE_SIGNATURE
                    if (mode>=FX_DD7_DUB) {
                        px=last_x[mode-FX_DD7_DUB];
                        py=last_y[mode-FX_DD7_DUB];
                        publish_pad();
                    }
#endif
                    fx_engine_select_mode(mode);
                    draw_pad();
                    break;
                }
            }
            tabs();
        }
        pad_gesture = x >= LEFT && x <= RIGHT && y >= pad_top() && y <= BOTTOM;
#ifndef XONE_PERFORMANCE
        pad_gesture = pad_gesture && mode != FX_DELAY;
#endif
    }
    bool touching_pad = down && pad_gesture && x >= LEFT && x <= RIGHT && y >= pad_top() && y <= BOTTOM;
    bool next_active = touching_pad;
#ifdef XONE_PERFORMANCE
    next_active = touching_pad || (hold && (active || mode==FX_ROLL));
#ifdef XONE_SIGNATURE
    if (mode==FX_DD7_DUB) next_active=touching_pad;
#endif
    if (was_down && !down && !pad_gesture) tempo_bar(false);
#endif
    if (next_active != active || (touching_pad && (x != px || y != py))) {
        if (active) marker(panel);
        active = next_active;
        if (touching_pad) {
            px = x;
            py = y;
        }
        if (active) marker(accent);
        publish_pad();
        status();
    }
    if (!down) pad_gesture = false;
    was_down = down;
}
