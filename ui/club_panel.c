#include "filter_panel.h"
#ifdef CDJ_LINK_MONITOR
#include "cdj_ethernet.h"
#endif
#include "input_meter.h"
#include "signature_fx.h"
#include "tempo_sync.h"
#include "auto_tempo.h"
#include "zed_art.h"
#include "club_font.h"
#include "club_touch_report.h"
#include "backlight.h"
#include "beat_roll.h"
#include "dj_filter.h"
#include "stereo_reverb.h"
#include "stm32746g_discovery_lcd.h"
#include "stm32746g_discovery_ts.h"
#include <math.h>
#include <string.h>
#ifdef STM32F746xx
#include "audio_stream.h"
#include "stm32f7xx_hal.h"
extern uint32_t __framebuffer[];
#define PIXELS __framebuffer
#else
extern uint32_t club_test_pixels[480*272];
extern volatile float dsp_cpu_avg_pct;
bool club_test_snapshot(int16_t samples[32]);
void club_test_text(int x,int y,const char *text,unsigned scale,uint32_t fg,uint32_t bg);
void club_test_tab(int x,int y,const char *text,uint32_t fg);
#define PIXELS club_test_pixels
#endif

#define RGB(v) (0xff000000u | (v))
static const uint32_t black=RGB(0x08080A), panel=RGB(0x13151A), border=RGB(0x282C34);
static const uint32_t grid=RGB(0x1C1F26), ink=RGB(0xEEEEF1), muted=RGB(0x838894);
static const uint32_t green=RGB(0x39FF14), orange=RGB(0xFF7A00), red=RGB(0xFF2A4B);
typedef struct { FxMode mode; const char *tab,*name; uint32_t color; } Effect;
enum { HAWTIN_START=0, TAB_COUNT=6, CLASSIC_START=TAB_COUNT, NEW_START=2*TAB_COUNT,
       DUB_START=3*TAB_COUNT, PANEL_COUNT=4*TAB_COUNT };
static const Effect effects[PANEL_COUNT]={
    {FX_DD7_DUB,"DD-7","DUB DELAY",RGB(0xFF7A00)}, {FX_BLACKHOLE,"BLKH","BLACKHOLE",RGB(0x00D1FF)},
    {FX_SHIM,"SHIM","SHIMMER",RGB(0xCE88FF)}, {FX_COMB,"COMB","COMB RESON",RGB(0xFF4262)},
    {FX_FRZE,"FRZE","GRAN FREEZE",RGB(0x59F5CD)}, {FX_DUCK,"DUCK","DUCK ECHO",RGB(0xFFA760)},
    {FX_DELAY,"TAPE","TAPE DELAY",RGB(0xFFBD52)}, {FX_SPIR,"SPIR","SPIRAL DLY",RGB(0x26D5AD)},
    {FX_ROLL,"ROLL","BEAT ROLL",RGB(0xD4E853)}, {FX_REVERB,"PLAT","STEREO VERB",RGB(0xBA9CFF)},
    {FX_REVR,"REVR","REVERSE DLY",RGB(0xFF875C)}, {FX_GATE,"GATE","SYNC GATER",RGB(0x39FF14)},
    {FX_FSHF,"FSHF","FREQ SHIFT",RGB(0x4CDEFF)}, {FX_TERA,"TERA","TERA ECHO",RGB(0x65E7AC)},
    {FX_SPRG,"SPRG","SPRING",RGB(0xF2C261)}, {FX_CRYS,"CRYS","CRYSTAL DLY",RGB(0xCC9FFF)},
    {FX_PONG,"PONG","PING PONG",RGB(0xFF775F)}, {FX_MPTC,"MPTC","MICRO PITCH",RGB(0x80ACFF)},
    {FX_PLUK,"PLUK","PLUCK",RGB(0xFFAC55)}, {FX_PHAS,"PHAS","PHASER",RGB(0x6FE4C1)},
    {FX_RESO,"RESO","RESONANT ECHO",RGB(0x5CCAFF)}, {FX_CHOR,"CHOR","CHORUS",RGB(0xC3A2FF)},
    {FX_RING,"RING","RING MOD",RGB(0xFF8196)}, {FX_VORT,"VORT","VORTEX",RGB(0x72DDFF)}
};
/* Logical rectangles use exclusive end coordinates after the 180-degree rotation. */
#ifdef ZED_WIDE_RHYTHM
enum { TRACE_LEVEL=198 };
enum { WIDTH=480, HEIGHT=272, MARGIN=6, GAP=4, SAFE_RIGHT=WIDTH-MARGIN,
       SAFE_BOTTOM=HEIGHT-MARGIN, BAR_Y=MARGIN, BAR_H=44, TAB_Y=SAFE_BOTTOM-BAR_H,
       TAB_ADVANCE=9, TAB_END=390, PAGE_X=TAB_END+GAP,
       METER_LABEL_X=359, LED_COUNT=12, LED_W=9, LED_X=SAFE_RIGHT-LED_W*LED_COUNT,
       STATUS_ROW_PITCH=15, BPM_Y=17, CPU_Y=32, METER_TOP=BPM_Y-1,
       PAD_FRAME_X=MARGIN, PAD_FRAME_TOP=BAR_Y+BAR_H+GAP,
       PAD_END=SAFE_RIGHT, PAD_W=PAD_END-PAD_FRAME_X, PAD_FRAME_HEIGHT=TAB_Y-GAP-PAD_FRAME_TOP,
       LEFT=PAD_FRAME_X+7, RIGHT=PAD_END-8, MID=PAD_FRAME_TOP+PAD_FRAME_HEIGHT/2,
       FIELD_TOP=PAD_FRAME_TOP+8, FIELD_BOTTOM=TAB_Y-GAP-17, PLOT_W=RIGHT-LEFT+1,
       AXIS_LEFT=PAD_FRAME_X+1, AXIS_RIGHT=PAD_END-2, DOT_RADIUS=4,
       AXIS_TOP=FIELD_TOP+15, AXIS_BOTTOM=FIELD_BOTTOM-2,
       TOP=AXIS_TOP+DOT_RADIUS, BOTTOM=2*MID-TOP };
_Static_assert(PAD_W==468 && PAD_FRAME_HEIGHT==164 && METER_LABEL_X+6<=LED_X,
               "Wide pad and stereo meter geometry");
_Static_assert(TOP<=MID-50 && BOTTOM>=MID+50,"Trace must fit between labels");
#else
enum { TRACE_LEVEL=62 };
enum { WIDTH=480, HEIGHT=272, MARGIN=6, GAP=4,
       SAFE_RIGHT=WIDTH-MARGIN, SAFE_BOTTOM=HEIGHT-MARGIN,
       BAR_Y=MARGIN, BAR_H=44, STATUS_X=MARGIN, STATUS_W=67,
       TAB_LEFT=STATUS_X+STATUS_W+GAP, TAB_W=43, TAB_PITCH=TAB_W+GAP,
       TAB_END=TAB_LEFT+TAB_COUNT*TAB_PITCH-GAP, TAB_ADVANCE=9,
       METER_LABEL_X=TAB_END+GAP, LED_COUNT=12, LED_W=9, LED_X=SAFE_RIGHT-LED_W*LED_COUNT,
       STATUS_GLYPH_H=7, STATUS_ROW_PITCH=15,
       BPM_Y=BAR_Y+(BAR_H-STATUS_ROW_PITCH-STATUS_GLYPH_H)/2, CPU_Y=BPM_Y+STATUS_ROW_PITCH,
       METER_TOP=BPM_Y-1,
       STRIP_COUNT=3, BUTTON_W=80, STRIP_X=SAFE_RIGHT-BUTTON_W,
       PAD_FRAME_X=MARGIN, PAD_FRAME_TOP=BAR_Y+BAR_H+GAP,
       PAD_END=STRIP_X-GAP, PAD_W=PAD_END-PAD_FRAME_X, PAD_FRAME_HEIGHT=SAFE_BOTTOM-PAD_FRAME_TOP,
       BUTTON_H=(PAD_FRAME_HEIGHT-(STRIP_COUNT-1)*GAP)/STRIP_COUNT,
       LEFT=PAD_FRAME_X+6, RIGHT=PAD_END-7, MID=PAD_FRAME_TOP+PAD_FRAME_HEIGHT/2,
       FIELD_TOP=PAD_FRAME_TOP+7, FIELD_BOTTOM=SAFE_BOTTOM-14, PLOT_W=RIGHT-LEFT+1,
       AXIS_LEFT=PAD_FRAME_X+1, AXIS_RIGHT=PAD_END-2,
       AXIS_TOP=FIELD_TOP+8, AXIS_BOTTOM=FIELD_BOTTOM-2, DOT_RADIUS=4,
       BOTTOM=AXIS_BOTTOM-DOT_RADIUS, TOP=MID-(BOTTOM-MID) };
_Static_assert(STATUS_W>=7*6+1+4*6 && METER_LABEL_X+6<=LED_X,"Status and stereo labels must fit");
_Static_assert(TAB_W>=3*TAB_ADVANCE+8+8,"Leave four pixels per side for each tab label");
_Static_assert(STRIP_COUNT*BUTTON_H+(STRIP_COUNT-1)*GAP==PAD_FRAME_HEIGHT,
               "Control strip must fit three equal rows");
_Static_assert(BUTTON_W>=78 && BUTTON_H>=68,"Control tile contents must fit");
#endif
_Static_assert(LEFT-DOT_RADIUS>=AXIS_LEFT && RIGHT+DOT_RADIUS<=AXIS_RIGHT &&
               TOP-DOT_RADIUS>=AXIS_TOP && BOTTOM+DOT_RADIUS<=AXIS_BOTTOM,
               "The entire cursor must fit inside the plot at both extremes");
typedef struct { int x,y,w,h; } ButtonRect;
static bool contains(ButtonRect r,int x,int y) {
    return x>=r.x && x<r.x+r.w && y>=r.y && y<r.y+r.h;
}
static const ButtonRect pad_rect={PAD_FRAME_X,PAD_FRAME_TOP,PAD_W,PAD_FRAME_HEIGHT};
#ifdef ZED_WIDE_RHYTHM
static const ButtonRect tap_rect={6,BAR_Y,92,BAR_H},clock_rect={102,BAR_Y,60,BAR_H};
static const ButtonRect slot_rects[]={{166,BAR_Y,60,BAR_H},{242,BAR_Y,60,BAR_H}};
static const ButtonRect hold_rect={306,BAR_Y,49,BAR_H},page_rect={PAGE_X,TAB_Y,80,BAR_H};
static ButtonRect tab_rect(unsigned i) {
    /* Share the rounding error across the row and leave four pixels between keys. */
    int stride=PAGE_X-MARGIN;
    int left=MARGIN+((int)i*stride+TAB_COUNT/2)/TAB_COUNT;
    int end=MARGIN+((int)(i+1)*stride+TAB_COUNT/2)/TAB_COUNT-GAP;
    return (ButtonRect){left,TAB_Y,end-left,BAR_H};
}
static unsigned local_beat=1;
#else
static const ButtonRect clock_rect={STATUS_X,BAR_Y,STATUS_W,BAR_H};
static ButtonRect tab_rect(unsigned i) {
    return (ButtonRect){TAB_LEFT+(int)i*TAB_PITCH,BAR_Y,TAB_W,BAR_H};
}
#endif
typedef struct { int x,y; } PadPoint;
static PadPoint cursor;
typedef struct {
    int index;
    bool enabled,held,free_time;
    uint8_t page_start; /* Browsing is independent of the sounding effect. */
    PadPoint positions[PANEL_COUNT];
} PanelBank;
static PanelBank banks[FX_BANKS]={
    {.index=CLASSIC_START,.page_start=CLASSIC_START},
    {.index=HAWTIN_START,.page_start=HAWTIN_START}
};
static PanelBank *focus=&banks[FX_BANK_B];
static bool active,boot_select;
static bool effect_details_dirty,hold_button_dirty,tabs_dirty,bank_button_dirty,tap_button_dirty,pad_dirty;
static bool auto_mode=true,locked,midi,tap_lit;
static int tap_led=-1;
static unsigned tap_bpm_drawn;
static uint16_t prev_btn_mask;
static uint8_t prev_aux_mask;
static uint16_t pad_contacts,primary_contact;
static uint32_t tap_ms,phase_ms,last_midi_ms;
static uint32_t tap_down_ms;
static bool auto_hold_pending;
static uint64_t visual_phase;
static TempoSync tempo;
#ifdef CDJ_LINK_SYNC
static enum { LINK_OFF, LINK_WAIT, LINK_LOCKED, LINK_HOLD, LINK_RANGE } link_mode;
static uint32_t seen_beat;

static void select_link(void)
{
    auto_mode=locked=midi=tempo.have_tap=tempo.have_tick=false;
    link_mode=LINK_WAIT;
    /* Never replay a beat that arrived before the source change. */
    seen_beat=cdj_link.beats;
}

/* Called immediately after the foreground Ethernet poll, not at LCD cadence. */
void club_panel_link_poll(void)
{
    if (link_mode==LINK_OFF) return;
    if (cdj_link.status!=DJ_LIVE) {
        if (link_mode==LINK_LOCKED || link_mode==LINK_RANGE)
            link_mode=fx_series_controls().link_beat?LINK_HOLD:LINK_WAIT;
        return;
    }
    if (seen_beat==cdj_link.beats) return;
    seen_beat=cdj_link.beats;
    /* Delay storage and all tested timing tables cover 60 through 180 BPM. */
    if (cdj_link.bpm100<6000 || cdj_link.bpm100>18000) {
        link_mode=LINK_RANGE;
        return;
    }
    FxSeriesControl pair=fx_series_controls();
    pair.link_reacquire=link_mode!=LINK_LOCKED;
    pair.link_beat=cdj_link.beat;
    ++pair.link_serial;
    if (tempo.bpm100!=cdj_link.bpm100) pad_dirty=true;
    tempo.bpm100=cdj_link.bpm100;
    pair.bank[pair.focus].global_bpm=tempo.bpm100/100.0f;
    fx_series_publish(pair);
    visual_phase=0;
    phase_ms=cdj_link.last_beat_ms;
    link_mode=LINK_LOCKED;
}
#endif
static int wave[PLOT_W];
enum { PEAK_HOLD_MS=400, PEAK_FALL_MS=80 };
typedef struct {
    float body_db;
    int peak;
    uint32_t peak_ms;
    uint8_t drawn[LED_COUNT];
} LedMeter;
static LedMeter meters[2];
static uint32_t meter_ms;
static char fields[4][26], sync_text[28];

static uint32_t splash_start;
static unsigned splash_stage,track_width;
static bool splash;

enum { DIM_TIMEOUT_MS=300000u };
static uint32_t last_activity_ms;
static bool dimmed;

static void display_activity(uint32_t now)
{
    last_activity_ms=now;
    if (dimmed) {
        backlight_dim(false);
        dimmed=false;
    }
}

static void backlight_poll(uint32_t now)
{
#ifdef BACKLIGHT_PREVIEW
    static uint32_t timeout=10000u;
#else
    const uint32_t timeout=DIM_TIMEOUT_MS;
#endif
    if (banks[0].enabled || banks[1].enabled || active || prev_btn_mask || prev_aux_mask) {
        display_activity(now);
    } else if (!dimmed && now-last_activity_ms>=timeout) {
        backlight_dim(true);
        dimmed=true;
#ifdef BACKLIGHT_PREVIEW
        timeout=DIM_TIMEOUT_MS;
#endif
    }
}

static inline int bound(int v,int lo,int hi) { return v<lo?lo:(v>hi?hi:v); }
static inline uint32_t accent(void) { return effects[focus->index].color; }
static bool freeze_effect(void)
{
    FxMode mode=effects[focus->index].mode;
    return mode==FX_TAPE || mode==FX_PLAT || mode==FX_DD7 || mode==FX_BLKH || mode==FX_FRZE;
}
static uint32_t dim(uint32_t c,unsigned strength)
{
    unsigned r=((c>>16)&255)*strength/256,g=((c>>8)&255)*strength/256,b=(c&255)*strength/256;
    return RGB((r<<16)|(g<<8)|b);
}
/* The connector edge faces the rear of the enclosure. Logical coordinates
   start at the upper left as viewed by the player. */
static inline void pixel(int x,int y,uint32_t color)
{
    PIXELS[(HEIGHT-1-y)*WIDTH+(WIDTH-1-x)]=color;
}
static void splash_bitmap(int x,int y,int width,const uint16_t *runs,size_t words,bool caption)
{
    int column=0;
    for (size_t i=0;i<words;i+=2) {
        unsigned code=runs[i+1];
        unsigned r,g,b;
        if (caption) {
            r=2+(237-2)*code/15; g=4+(244-4)*code/15; b=6+(247-6)*code/15;
        } else {
            r=(code>>11)*255/31; g=((code>>5)&63)*255/63; b=(code&31)*255/31;
        }
        uint32_t color=RGB((r<<16)|(g<<8)|b);
        for (unsigned n=0;n<runs[i];++n) {
            pixel(x+column,y,color);
            if (++column==width) { column=0; ++y; }
        }
    }
}
static void fill(int x,int y,int w,int h,uint32_t color)
{
    BSP_LCD_SetTextColor(color);
    BSP_LCD_FillRect(WIDTH-x-w,HEIGHT-y-h,w,h);
}
static void frame(int x,int y,int w,int h,uint32_t color)
{
    fill(x,y,w,1,color); fill(x,y+h-1,w,1,color);
    fill(x,y+1,1,h-2,color); fill(x+w-1,y+1,1,h-2,color);
}
static void text_at(int x,int y,const char *s,uint32_t fg,uint32_t bg,unsigned size)
{
    unsigned scale=size>=16?2:1;
    int left=x;
    for (const char *p=s; *p; ++p,left+=(int)(6*scale)) {
        unsigned ch=(unsigned char)*p;
        if (ch<32 || ch>126) ch='?';
        for (unsigned j=0;j<7*scale;++j) {
            for (unsigned i=0;i<6*scale;++i) {
                unsigned col=i/scale;
                bool lit=col<5 && (club_glyphs[ch-32][col] & (1u<<(j/scale)));
                pixel(left+i,y+j,lit?fg:bg);
            }
        }
    }
#ifndef STM32F746xx
    club_test_text(x,y,s,scale,fg,bg);
#endif
}
static void value(char out[26],const char *prefix,unsigned n,const char *suffix)
{
    char digits[10]; unsigned k=0;
    while (*prefix) *out++=*prefix++;
    do { digits[k++]=(char)('0'+n%10); n/=10; } while(n);
    while(k) *out++=digits[--k];
    while (*suffix) *out++=*suffix++;
    *out=0;
}
static float x_value(void) { return (float)(focus->positions[focus->index].x-LEFT)/(RIGHT-LEFT); }
static float y_value(void) { return (float)(BOTTOM-focus->positions[focus->index].y)/(BOTTOM-TOP); }

static void tab_label(int x,int y,const char *label,uint32_t color)
{
    for (int n=0;label[n];++n) {
        if (label[n]==' ') continue;
        const uint8_t *rows=club_tab_glyph(label[n]);
        for (int j=0;j<12;++j)
            for (int i=0;i<8;++i)
                if (rows[j] & (0x80u>>i)) pixel(x+TAB_ADVANCE*n+i,y+j,color);
    }
#if !defined(STM32F746xx) && !defined(ZED_WIDE_RHYTHM)
    club_test_tab(x,y,label,color);
#endif
}

#ifndef ZED_WIDE_RHYTHM
static void tabs(void)
{
    for (unsigned i=0;i<TAB_COUNT;++i) {
        ButtonRect r=tab_rect(i);
        const Effect *fx=&effects[focus->page_start+i];
        bool chosen=focus->page_start+i==focus->index;
        fill(r.x,r.y,r.w,r.h,panel);
        uint32_t edge=chosen?(focus->enabled?accent():dim(accent(),96)):border;
        frame(r.x,r.y,r.w,r.h,edge);
        int text_w=((int)strlen(fx->tab)-1)*TAB_ADVANCE+8;
        tab_label(r.x+(r.w-text_w)/2,r.y+(r.h-12)/2,fx->tab,chosen?(focus->enabled?accent():ink):muted);
        fill(r.x,r.y+r.h-2,r.w,2,edge);
    }
}
static ButtonRect button_rect(unsigned n)
{
    return (ButtonRect){STRIP_X,PAD_FRAME_TOP+(int)n*(BUTTON_H+GAP),
                        BUTTON_W,BUTTON_H};
}
static int strip_button_at(int x,int y)
{
    for (int n=0;n<STRIP_COUNT;++n) {
        ButtonRect r=button_rect(n);
        if (contains(r,x,y)) return n;
    }
    return -1;
}
#endif
static void indicator_on(int x,int y,uint32_t fg,uint32_t bg);
static void lock_icon(int x,int y,bool closed,uint32_t fg,uint32_t bg)
{
    int left=x+(closed?2:5);
    fill(left+2,y,4,2,fg);
    fill(left+1,y+1,6,2,fg);
    fill(left,y+2,8,closed?6:4,fg);
    fill(left+2,y+2,4,6,bg);
    if (!closed) fill(left,y+6,2,2,fg);
    fill(x+1,y+7,10,8,fg);
    fill(x,y+8,12,6,fg);
    fill(x+5,y+9,2,4,bg);
}
#ifdef ZED_WIDE_RHYTHM
#include "wide_rhythm.h"
#else
/* Both labels report the state of a single full-size touch target. */
static void state_chip(int x,int y,const char *label,bool selected,uint32_t light,bool dot)
{
    const int w=29,h=18;
    uint32_t edge=selected?light:RGB(0x454953);
    uint32_t bg=selected?light:panel;
    uint32_t fg=selected?RGB(0x0B0B0D):muted;
    fill(x+1,y,w-2,h,edge);
    fill(x,y+1,w,h-2,edge);
    fill(x+1,y+1,w-2,h-2,bg);
    int tx=x+(w-6*(int)strlen(label)+1)/2;
    if (dot) {
        uint32_t led=RGB(0x39FF14);
        fill(x+5,y+5,9,9,RGB(0x112018));
        fill(x+6,y+8,7,3,led);
        fill(x+7,y+7,5,5,led);
        fill(x+8,y+6,3,7,led);
        tx+=5;
    }
    text_at(tx,y+6,label,fg,bg,12);
}
static void tap_pulse(bool on)
{
    ButtonRect r=button_rect(2);
    indicator_on(r.x+(r.w-50)/2,r.y+11,on?RGB(0xFFB342):RGB(0x644327),
                 tap_lit?dim(orange,29):panel);
    tap_led=on;
}
static void tap_tempo_value(unsigned bpm)
{
    if (bpm==tap_bpm_drawn) return;
    ButtonRect r=button_rect(2);
    char digits[26];
    value(digits,"",bpm,"");
    int width=12*(int)strlen(digits);
    int x=r.x+(r.w-width-20)/2;
    uint32_t bg=tap_lit?dim(orange,29):panel;
    fill(r.x+5,r.y+28,r.w-10,14,bg);
    text_at(x,r.y+28,digits,RGB(0xFFAB4A),bg,16);
    text_at(x+width+3,r.y+35,"BPM",muted,bg,12);
    tap_bpm_drawn=bpm;
}
static void button(unsigned n)
{
    ButtonRect r=button_rect(n);
    int x=r.x,y=r.y,w=r.w,h=r.h;
    bool on=n==0?focus->held:(n==1 || tap_lit);
    uint32_t light=n==0?RGB(0xFF2A2A):orange;
    uint32_t bg=on?dim(light,29):panel;
    fill(x,y,w,h,bg); frame(x,y,w,h,on?light:border);
    fill(x+2,y+2,w-4,2,on?light:border);
    /* Keep the button contents clear of the top accent and bottom frame. */
    int chips=x+(w-62)/2;
    if (n==0) {
        int group=x+(w-63)/2;
        lock_icon(group,y+14,focus->held,focus->held?light:muted,bg);
        text_at(group+17,y+15,"HOLD",focus->held?light:ink,bg,16);
        state_chip(chips,y+38,"OFF",!focus->held,RGB(0xA8AEB9),false);
        state_chip(chips+33,y+38,"ON",focus->held,light,false);
    } else if (n==1) {
        bool first=focus==&banks[FX_BANK_A];
        state_chip(chips,y+9,"1",first,light,banks[0].enabled);
        state_chip(chips+33,y+9,"2",!first,light,banks[1].enabled);
        fill(x+4,y+h/2,w-8,1,border);
        static const char *const labels[]={"PAGE B","PAGE A","PAGE C","PAGE D"};
        const char *label=labels[focus->page_start/TAB_COUNT];
        text_at(x+(w-70)/2,y+44,label,light,bg,16);
    } else {
        text_at(x+(w-50)/2+16,y+9,"TAP",on?light:ink,bg,16);
        fill(x+(w-68)/2,y+48,68,15,RGB(0x272B34));
        text_at(x+(w-59)/2,y+52,"HOLD: AUTO",RGB(0xBDC3CD),RGB(0x272B34),12);
        tap_led=-1;
        tap_bpm_drawn=0;
    }
}
static void field(unsigned n,const char *s)
{
    if (!strcmp(fields[n],s)) return;
    int y=n<2?FIELD_TOP:FIELD_BOTTOM;
    int mid=PAD_FRAME_X+PAD_W/2;
    fill(n&1?mid:PAD_FRAME_X+1,y,PAD_W/2-1,7,black);
    int x=n&1?PAD_END-6-6*(int)strlen(s):PAD_FRAME_X+7;
    text_at(x,y,s,ink,black,12);
    strcpy(fields[n],s);
}
#endif
static FxControlBus panel_controls(void)
{
    FxControlBus c=fx_engine_controls();
    c.requested_fx=effects[focus->index].mode;
    c.x_norm=x_value(); c.y_norm=y_value();
    c.touch_active=active && focus->enabled; c.hold_active=focus->held;
    c.global_bpm=tempo.bpm100/100.0f;
    c.inline_mode=false; c.free_time=focus->free_time;
    return c;
}
static void readouts(void)
{
    FxControlBus c=panel_controls();
    FxStatusText text;
    fx_table[c.requested_fx].get_status_text(&c,&text);
    for (unsigned i=0;i<3;++i) field(i,text.field[i]);
    field(3,effects[focus->index].name);
}

static bool grid_pixel(int x,int y)
{
    x-=PAD_FRAME_X;
    y-=PAD_FRAME_TOP;
#ifdef ZED_WIDE_RHYTHM
    int dx=(x*32+PAD_W/2)/PAD_W,dy=(y*12+PAD_FRAME_HEIGHT/2)/PAD_FRAME_HEIGHT;
    int a=x-(dx*PAD_W+16)/32,b=y-(dy*PAD_FRAME_HEIGHT+6)/12;
    if (!(dx%8) && !(dy%3)) return (!a && b>=-3 && b<=3) || (!b && a>=-3 && a<=3);
    return !a && !b;
#else
    bool vertical=(x%(PAD_W/4)==0) && (y%10<3);
    bool horizontal=(y%(PAD_FRAME_HEIGHT/4)==0) && (x%10<3);
    return vertical || horizontal;
#endif
}
static uint32_t wave_color,axis_color,core_color;
static inline uint32_t background_pixel(int x,int y)
{
    /* The axes extend through the unmarked margins around the trace. */
    if (x<LEFT || x>RIGHT || y<TOP || y>BOTTOM) return black;
    int i=x-LEFT;
    int a=wave[i?i-1:0],b=wave[i];
    if ((y>=a && y<=b)||(y>=b && y<=a)) return wave_color;
    return grid_pixel(x,y)?grid:black;
}
static inline uint32_t plot_pixel(int x,int y)
{
    /* Waveform deltas can cross a stationary cursor between touch scans. */
    if (cursor.x>=0) {
        int dx=x-cursor.x,dy=y-cursor.y;
        int d2=dx*dx+dy*dy;
        if (d2<=4) return core_color;
        if (!dx || !dy || d2<=DOT_RADIUS*DOT_RADIUS) return axis_color;
    }
    return background_pixel(x,y);
}
#if defined(CDJ_LINK_MONITOR) && !defined(ZED_WIDE_RHYTHM)
/* Read-only network preview. Yield the complete plot to a live or held cursor. */
static void cdj_status(uint32_t now)
{
    enum { X=26, Y=76, W=344, H=30 };
    _Static_assert(Y>FIELD_TOP+7 && Y+H<MID-50 && X+W<=RIGHT,"Keep clear of the scope");
    static bool visible, last_pulse;
    static DjStatus previous;
    static unsigned last_bpm, last_player, last_beat;
    const DjLink *s=&cdj_link;
    const uint32_t cyan=RGB(0x00D1FF);
    if (s->status==DJ_LIVE) display_activity(now);
    if (cursor.x>=0 || s->status==DJ_DISABLED) {
        if (visible) {
            for (int y=Y;y<Y+H;++y) for (int x=X;x<X+W;++x) pixel(x,y,plot_pixel(x,y));
            visible=false;
        }
        return;
    }
    bool pulse=s->status==DJ_LIVE && now-s->last_beat_ms<115u;
    if (!visible) {
        fill(X,Y,W,H,panel);
        frame(X,Y,W,H,border);
        fill(X+97,Y+5,1,20,border);
        text_at(X+189,Y+15,"BPM",muted,panel,12);
    }
    if (!visible || previous!=s->status || last_player!=s->player) {
        char label[26]="PRO DJ LINK";
        const char *state=s->status==DJ_LIVE?"BEAT LIVE":s->status==DJ_WAIT_BEAT?"WAIT BEAT":
                          s->status==DJ_WAIT_PLAYER?"WAIT CDJ":s->status==DJ_NO_CABLE?"NO CABLE":"ETH ERROR";
        fill(X+2,Y+2,94,H-4,panel);
        if (s->player) value(label,"LINK   CDJ ",s->player,"");
        text_at(X+9,Y+5,label,ink,panel,12);
        text_at(X+9,Y+18,state,s->status==DJ_LIVE?green:s->status==DJ_ETH_ERROR?red:orange,panel,12);
        previous=s->status;
        last_player=s->player;
    }
    if (!visible || last_bpm!=s->bpm100) {
        char number[26]=" --.--";
        if (s->bpm100) {
            value(number,s->bpm100<1000?"  ":s->bpm100<10000?" ":"",s->bpm100/100,".00");
            number[4]=(char)('0'+s->bpm100/10%10);
            number[5]=(char)('0'+s->bpm100%10);
        }
        text_at(X+110,Y+8,number,s->bpm100?cyan:muted,panel,16);
        last_bpm=s->bpm100;
    }
    for (unsigned i=1;i<=4;++i) {
        bool selected=s->beat==i;
        if (visible && selected==(last_beat==i) && (!selected || pulse==last_pulse)) continue;
        int x=X+219+30*(int)(i-1);
        uint32_t accent_color=i==1?orange:cyan;
        uint32_t bg=selected && pulse?accent_color:black;
        char digit[]={(char)('0'+i),0};
        fill(x,Y+4,26,22,bg);
        frame(x,Y+4,26,22,selected?accent_color:border);
        text_at(x+8,Y+8,digit,selected?(pulse?black:accent_color):muted,bg,16);
    }
    last_beat=s->beat;
    last_pulse=pulse;
    visible=true;
}
#endif

static void cursor_square(PadPoint p)
{
    for (int y=p.y-DOT_RADIUS;y<=p.y+DOT_RADIUS;++y)
        for (int x=p.x-DOT_RADIUS;x<=p.x+DOT_RADIUS;++x)
            pixel(x,y,plot_pixel(x,y));
}
#ifdef SIGNATURE_BOARD_PROFILE
/* Foreground wall time, including any audio IRQ preemptions. */
volatile uint32_t cursor_updates,cursor_total_cycles,cursor_peak_cycles;
#endif
static void update_cursor(void)
{
    PadPoint old=cursor;
    PadPoint next=(active || focus->held)?focus->positions[focus->index]:(PadPoint){-1,-1};
    uint32_t color=focus->held?RGB(0xFF2A2A):RGB(0x00D0FF);
    bool move_x=old.x!=next.x,move_y=old.y!=next.y,recolor=color!=axis_color;
    if (!move_x && !move_y && !recolor) return;
#ifdef SIGNATURE_BOARD_PROFILE
    uint32_t start=DWT->CYCCNT;
#endif
    cursor=next;
    axis_color=color;
    core_color=focus->held?RGB(0xFFD0C9):RGB(0xC0FAFF);
    if (old.x>=0 && (move_x || move_y)) {
        if (move_y) for (int x=AXIS_LEFT;x<=AXIS_RIGHT;++x)
            pixel(x,old.y,background_pixel(x,old.y));
        if (move_x) for (int y=AXIS_TOP;y<=AXIS_BOTTOM;++y)
            pixel(old.x,y,background_pixel(old.x,y));
        /* Also restores the crossing with a retained row or column. */
        cursor_square(old);
    }
    if (next.x>=0) {
        /* BSP_LCD_FillRect uses DMA2D and fill() handles the 180-degree mount. */
        if (move_y || recolor) fill(AXIS_LEFT,next.y,AXIS_RIGHT-AXIS_LEFT+1,1,color);
        if (move_x || recolor) fill(next.x,AXIS_TOP,1,AXIS_BOTTOM-AXIS_TOP+1,color);
        cursor_square(next);
    }
#ifdef SIGNATURE_BOARD_PROFILE
    uint32_t elapsed=DWT->CYCCNT-start;
    cursor_total_cycles+=elapsed;
    if (elapsed>cursor_peak_cycles) cursor_peak_cycles=elapsed;
    ++cursor_updates;
#endif
}

static bool snapshot(int16_t dst[32])
{
#ifdef STM32F746xx
    /* Read the inactive RX half only. Reject snapshots that span a DMA
       boundary; the audio IRQ always retains ownership of the buffers. */
    if (!processed_blocks || stream_fault!=STREAM_OK) return false;
    unsigned seq=processed_blocks, remain=DMA2_Stream7->NDTR;
    if (!remain || remain>RING_WORDS) return false;
    bool second=remain>BLOCK_WORDS;
    const volatile int16_t *p=(const volatile int16_t *)(uintptr_t)DMA2_Stream7->M0AR;
    p+=second?BLOCK_WORDS:0;
    __DMB();
    int16_t left[32],right[32]; unsigned pl=0,pr=0;
    for (unsigned i=0;i<32;++i) {
        left[i]=p[4*i]; right[i]=p[4*i+1];
        unsigned l=left[i]<0?-(int)left[i]:left[i],r=right[i]<0?-(int)right[i]:right[i];
        if (l>pl) pl=l;
        if (r>pr) pr=r;
    }
    __DMB();
    unsigned after=DMA2_Stream7->NDTR;
    if (!after || seq!=processed_blocks || (after>BLOCK_WORDS)!=second) return false;
    memcpy(dst,pl>=pr?left:right,sizeof left);
    return true;
#else
    return club_test_snapshot(dst);
#endif
}
static void waveform(void)
{
    int16_t pcm[32]; int next[PLOT_W];
    if (!snapshot(pcm)) return;
    for (int i=0;i<PLOT_W;++i) {
        unsigned q=(unsigned)(i*31*256/(PLOT_W-1)), k=q>>8;
        int sample=pcm[k];
        if (k<31) sample+=(pcm[k+1]-sample)*(int)(q&255)/256;
        next[i]=MID-bound(sample*48/16384,-50,50);
    }
    int old_prev=wave[0],new_prev=next[0];
    for (int i=0;i<PLOT_W;++i) {
        int old=wave[i],n=next[i];
        wave[i]=n;
        if (old!=n || old_prev!=new_prev) {
            int x=LEFT+i;
            for (int y=old<old_prev?old:old_prev;y<=(old>old_prev?old:old_prev);++y)
                pixel(x,y,plot_pixel(x,y));
            for (int y=n<new_prev?n:new_prev;y<=(n>new_prev?n:new_prev);++y)
                pixel(x,y,plot_pixel(x,y));
        }
        old_prev=old; new_prev=n;
    }
}

/* Radius 4.0 px, area coverage sampled offline at 128 x 128 per pixel. */
static const uint8_t led_aa_mask_9x9[9][9]={
    {  0,   0,  12,  92, 125,  92,  12,   0,   0},
    {  0,  53, 230, 255, 255, 255, 230,  53,   0},
    { 12, 230, 255, 255, 255, 255, 255, 230,  12},
    { 92, 255, 255, 255, 255, 255, 255, 255,  92},
    {125, 255, 255, 255, 255, 255, 255, 255, 125},
    { 92, 255, 255, 255, 255, 255, 255, 255,  92},
    { 12, 230, 255, 255, 255, 255, 255, 230,  12},
    {  0,  53, 230, 255, 255, 255, 230,  53,   0},
    {  0,   0,  12,  92, 125,  92,  12,   0,   0},
};
static unsigned blend_channel(unsigned bg,unsigned fg,unsigned alpha)
{
    unsigned sum=bg*(255-alpha)+fg*alpha+128;
    return (sum+(sum>>8))>>8;
}
static void indicator_on(int left,int top,uint32_t fg,uint32_t bg)
{
    for (int y=0;y<9;++y) {
        for (int x=0;x<9;++x) {
            unsigned alpha=led_aa_mask_9x9[y][x];
            if (!alpha) continue;
            uint32_t color=fg;
            if (alpha!=255) {
                unsigned r=blend_channel((bg>>16)&255,(fg>>16)&255,alpha);
                unsigned g=blend_channel((bg>>8)&255,(fg>>8)&255,alpha);
                unsigned b=blend_channel(bg&255,fg&255,alpha);
                color=RGB((r<<16)|(g<<8)|b);
            }
            pixel(left+x,top+y,color);
        }
    }
}
static void draw_indicator(int x,int y,uint32_t fg) { indicator_on(x,y,fg,black); }
#ifndef ZED_WIDE_RHYTHM
static void sync_status(uint32_t now)
{
    const uint64_t beat=6000000u;
    visual_phase=(visual_phase+(uint64_t)(uint32_t)(now-phase_ms)*tempo.bpm100)%beat;
    phase_ms=now;
    bool external=midi && now-last_midi_ms<250;
    const char *top=external?"EXT SYNC":(auto_mode?(locked?"AUTO SYNC":"SEEK BPM"):(midi?"INT SYNC":"TAP SYNC"));
    uint32_t source_color=ink;
#ifdef CDJ_LINK_SYNC
    if (link_mode!=LINK_OFF) {
        top=link_mode==LINK_LOCKED?"LINK SYNC":link_mode==LINK_HOLD?"LINK HOLD":
            link_mode==LINK_RANGE?"LINK RANGE":"LINK WAIT";
        source_color=link_mode==LINK_LOCKED?RGB(0x00D1FF):orange;
    }
#endif
    tap_tempo_value((tempo.bpm100+50)/100);
    if (strcmp(sync_text,top)) {
        fill(STATUS_X,BPM_Y,STATUS_W,STATUS_GLYPH_H,black);
        text_at(STATUS_X,BPM_Y,top,source_color,black,12);
        strcpy(sync_text,top);
    }
    static int last_pct=-1;
    static int last_latch=-1;
    int latch=focus->held?(freeze_effect()?2:1):0;
    if (last_latch!=latch) {
        frame(PAD_FRAME_X,PAD_FRAME_TOP,PAD_W,PAD_FRAME_HEIGHT,latch?RGB(0xFF2A2A):border);
    }
    static uint32_t last_cpu_ms;
    int pct=last_pct;
    if (last_pct<0 || now-last_cpu_ms>=250) {
        last_cpu_ms=now;
        pct=bound((int)(dsp_cpu_avg_pct+0.5f),0,99);
    }
    if (pct!=last_pct || latch!=last_latch) {
        char cpu[26]; value(cpu,"CPU ",(unsigned)pct,"%");
        const char *badge=latch==2?"FRZ":"HOLD";
        int cpu_width=6*(int)strlen(cpu);
        fill(STATUS_X,CPU_Y,STATUS_W,STATUS_GLYPH_H,black);
        text_at(STATUS_X,CPU_Y,cpu,pct>=80?red:(pct>=60?orange:green),black,12);
        if (latch) text_at(STATUS_X+cpu_width+1,CPU_Y,badge,RGB(0xFF2A2A),black,12);
        last_pct=pct;
        last_latch=latch;
    }
    bool pulse=visual_phase<700000u;
    if ((int)pulse!=tap_led) tap_pulse(pulse);
}
#endif
static void publish(bool tap)
{
#ifdef SIGNATURE_BOARD_PROFILE
    /* Exercise the UI, but only the profile sequencer may control audio. */
    (void)tap;
#else
    FxSeriesControl pair=fx_series_controls();
    pair.focus=(unsigned)(focus-banks);
    pair.bank[pair.focus]=panel_controls();
    pair.bank[1-pair.focus].touch_active=false;
    for (int i=0;i<FX_BANKS;++i) pair.enabled[i]=banks[i].enabled;
    if (tap) ++pair.bank[pair.focus].tap_sync_flag;
#ifdef CDJ_LINK_SYNC
    if (link_mode==LINK_OFF || link_mode==LINK_WAIT) pair.link_beat=0;
#endif
    fx_series_publish(pair);
#endif
}
static void refresh_effect_details(void)
{
    wave_color=dim(accent(),TRACE_LEVEL);
    update_cursor();
    for (int x=LEFT;x<=RIGHT;++x) {
        int i=x-LEFT,a=wave[i?i-1:0],b=wave[i];
        for (int y=a<b?a:b;y<=(a>b?a:b);++y) pixel(x,y,plot_pixel(x,y));
    }
    if (hold_button_dirty) button(0);
    hold_button_dirty=false;
    readouts();
    effect_details_dirty=false;
}
static void select_effect(int index)
{
    bool same=focus->index==index;
    focus->enabled=!same || !focus->enabled;
    focus->held=false;
    focus->index=index;
    tabs_dirty=hold_button_dirty=bank_button_dirty=effect_details_dirty=true;
}

void input_meter_init(void)
{
    splash=true;
    tap_led=-1;
    splash_start=HAL_GetTick();
    splash_stage=track_width=0;
    BSP_LCD_Clear(RGB(0x020406));
    fill(76,208,328,3,RGB(0x10161B));
    for (unsigned ch=0;ch<2;++ch) {
        meters[ch]=(LedMeter){.body_db=-120,.peak=-1};
        memset(meters[ch].drawn,0xff,sizeof meters[ch].drawn);
    }
    meter_ms=splash_start;
}
/* Panel dB reference: 0 dB = -12 dBFS. PK is the ADC clip warning. */
static float panel_db(float pcm)
{
    return pcm>0 ? 12.0f+20.0f*log10f(pcm/32768.0f) : -120.0f;
}
static int level_segment(float db)
{
    static const int8_t threshold[11]={-24,-20,-16,-12,-9,-6,-3,0,3,6,10};
    int n=0;
    while (n<11 && db>=threshold[n]) ++n;
    return n-1;
}
static void draw_led(unsigned ch,unsigned i,bool lit)
{
    uint32_t fg=lit?(i<7?RGB(0x00D865):(i<10?RGB(0x0099FF):RGB(0xFF2222))):RGB(0x1A1A20);
    draw_indicator(LED_X+LED_W*(int)i,METER_TOP+STATUS_ROW_PITCH*(int)ch,fg);
}
void input_meter_draw(const InputWindow *w,uint32_t now)
{
    if (splash) return;
    /* Keep the panel ready for a live send, ignoring idle codec noise. */
    uint64_t live_energy=(uint64_t)w->frames*164u*164u; /* approximately -46 dBFS RMS */
    if (w->frames && (w->energy[0]>=live_energy || w->energy[1]>=live_energy))
        display_activity(now);
    float decay_db=(now-meter_ms)*0.018f;
    meter_ms=now;
    for (unsigned ch=0;ch<2;++ch) {
        LedMeter *m=&meters[ch];
        float rms=w->frames?sqrtf((float)w->energy[ch]/w->frames):0;
        m->body_db=fmaxf(panel_db(rms),m->body_db-decay_db);
        int body=level_segment(m->body_db);
        int peak=w->peak[ch]>=CLIP_WARNING?11:level_segment(panel_db((float)w->peak[ch]));
        if (peak>=m->peak) {
            m->peak=peak;
            m->peak_ms=now;
        } else if (now-m->peak_ms>=PEAK_HOLD_MS) {
            unsigned steps=1+(now-m->peak_ms-PEAK_HOLD_MS)/PEAK_FALL_MS;
            m->peak=steps>=(unsigned)(m->peak-peak)?peak:m->peak-(int)steps;
            m->peak_ms=now-(PEAK_HOLD_MS-PEAK_FALL_MS);
        }
        for (int i=0;i<LED_COUNT;++i) {
            bool state=i==m->peak || i<=body;
            if (state==m->drawn[i]) continue;
            draw_led(ch,i,state);
            m->drawn[i]=(uint8_t)state;
        }
    }
    waveform();
}
void input_meter_fault(unsigned code)
{
    display_activity(HAL_GetTick());
    char msg[26]; value(msg,"AUDIO STOPPED ",code,"");
    BSP_LCD_Clear(black);
    text_at(32,118,msg,red,black,20);
#ifdef STM32F746xx
    GuardReason reason=audio_fault_snapshot.reason;
    if (reason!=GUARD_OK) {
        text_at(32,149,audio_guard_label(reason),red,black,16);
        if (reason==GUARD_CYCLES) value(msg,"CYCLES ",audio_fault_snapshot.elapsed_cycles,"");
        else value(msg,"BLOCK ",audio_fault_snapshot.completed_blocks,"");
        text_at(32,174,msg,red,black,16);
    }
#endif
}
bool filter_panel_init(void)
{
    if (BSP_TS_Init(480,272)!=TS_OK) {
        text_at(48,120,"TOUCH INIT FAILED",red,black,16); return false;
    }
    for (unsigned b=0;b<FX_BANKS;++b) {
        for (unsigned i=0;i<PANEL_COUNT;++i) banks[b].positions[i]=(PadPoint){(LEFT+RIGHT)/2,BOTTOM};
        banks[b].positions[0].y=(TOP+BOTTOM)/2;
        /* The first audition settings, remembered independently per slot. */
        static const struct { unsigned index;float x,y; } defaults[]={
            {CLASSIC_START+5,.70f,.386f},{HAWTIN_START+5,.375f,.60f},
            {NEW_START+4,.30f,.66f},{DUB_START,.3333f,.42f},{DUB_START+1,.125f,.35f},
            {DUB_START+2,.375f,.67033f},{DUB_START+3,.25f,.42f},
            {DUB_START+4,.25772f,.88f},{DUB_START+5,.375f,.40f}
        };
        for(unsigned j=0;j<sizeof defaults/sizeof defaults[0];j++)
            banks[b].positions[defaults[j].index]=(PadPoint){
                LEFT+(int)(defaults[j].x*(RIGHT-LEFT)+0.5f),
                BOTTOM-(int)(defaults[j].y*(BOTTOM-TOP)+0.5f)};
    }
    cursor=(PadPoint){-1,-1};
    tempo_sync_init(&tempo);
#ifdef CDJ_LINK_SYNC
    if (cdj_link.status!=DJ_DISABLED) select_link();
#endif
    prev_btn_mask=prev_aux_mask=0;
    pad_contacts=primary_contact=0;
    boot_select=true; phase_ms=HAL_GetTick(); visual_phase=0;
    wave_color=dim(accent(),TRACE_LEVEL);
    return true;
}
static void show_panel(uint32_t now)
{
    BSP_LCD_Clear(black);
    frame(PAD_FRAME_X,PAD_FRAME_TOP,PAD_W,PAD_FRAME_HEIGHT,border);
    for (int x=LEFT;x<=RIGHT;++x) {
        wave[x-LEFT]=MID;
        pixel(x,MID,wave_color);
        int tick=x-PAD_FRAME_X;
        if (tick%12==0) {
            for (int n=0;n<(tick%48==0?4:2);++n) {
                pixel(x,PAD_FRAME_TOP+2+n,border); pixel(x,PAD_FRAME_TOP+PAD_FRAME_HEIGHT-3-n,border);
            }
        }
    }
    for (int y=TOP;y<=BOTTOM;++y) for (int x=LEFT;x<=RIGHT;++x)
        if (y!=MID && grid_pixel(x,y)) pixel(x,y,grid);
    tabs();
    text_at(METER_LABEL_X,BPM_Y,"L",muted,black,12);
    text_at(METER_LABEL_X,CPU_Y,"R",muted,black,12);
    for (unsigned n=0;n<3;++n) button(n);
    sync_status(now);
    readouts();
}
static void splash_poll(uint32_t now)
{
    uint32_t age=now-splash_start;
    if (age>=2400) {
        splash=false;
        show_panel(now);
        display_activity(now);
        return;
    }
    static const struct { unsigned ms; int x,y,width; const uint16_t *runs; size_t words; } art[]={
        {80,109,99,82,logo_z,sizeof logo_z/sizeof *logo_z},
        {240,202,99,82,logo_e,sizeof logo_e/sizeof *logo_e},
        {400,291,72,82,logo_d,sizeof logo_d/sizeof *logo_d},
        {920,(WIDTH-CAPTION_WIDTH)/2,230,CAPTION_WIDTH,logo_caption,sizeof logo_caption/sizeof *logo_caption}
    };
    while (splash_stage<sizeof art/sizeof *art && age>=art[splash_stage].ms) {
        unsigned i=splash_stage++;
        splash_bitmap(art[i].x,art[i].y,art[i].width,art[i].runs,art[i].words,art[i].runs==logo_caption);
    }
    unsigned w=age<2200 ? 328*age/2200 : 328;
    if (w>track_width) {
        fill(76+track_width,208,w-track_width,3,RGB(0x35D8F2));
        track_width=w;
    }
}
void filter_panel_midi_byte(uint8_t byte,uint32_t time_us)
{
    if (byte!=0xF8 && byte!=0xFA) return;
#ifdef CDJ_LINK_SYNC
    if (link_mode!=LINK_OFF) return;
#endif
    uint32_t now=HAL_GetTick();
    midi=true; auto_mode=locked=false; last_midi_ms=now;
    bool changed=tempo_sync_midi_byte(&tempo,byte,time_us);
    if (changed) fx_engine_set_bpm(tempo.bpm100/100.0f);
    visual_phase=(byte==0xFA?0:tempo.ticks)*250000u; phase_ms=now;
    if (!splash) {
        sync_status(now);
        if (changed) readouts();
    }
}
enum { BTN_HOLD=1u, BTN_BANK=2u, BTN_TAP=4u, BTN_FX0=8u, BTN_PAGE=512u, BTN_SLOT2=1024u,
       AUX_FREE=1u, AUX_CLOCK=2u };
typedef struct {
    uint16_t buttons;
    uint8_t aux;
    bool touching;
    PadPoint pad;
} TouchScan;

/* Counts and the last multi-contact report remain available to SWD after release. */
static volatile struct {
    uint32_t reads, errors, maximum, multi_with_button;
    uint32_t bus_errors, invalid_counts, startup_errors, first_valid_ms;
    uint32_t streak, max_streak, stale_releases, last_error_ms, invalid_header;
    uint32_t startup_waits, probe_reads, probe_errors;
    uint8_t multi_report[CLUB_REPORT_BYTES], last_report[CLUB_REPORT_BYTES];
} touch_diagnostics;

static TouchScan scan_contacts(const uint8_t report[CLUB_REPORT_BYTES])
{
    TouchScan scan={0};
    uint16_t captured=0,owner=0;
    uint8_t count=report[0]&15u;
    if (count>CLUB_TOUCH_LIMIT) count=CLUB_TOUCH_LIMIT;
    for (uint8_t i=0;i<count;++i) {
        const uint8_t *p=&report[1+6*i];
        if ((p[0]>>6)==1 || (p[2]>>4)==15) continue;
        /* The Discovery BSP swaps controller X/Y; enclosure mounting adds 180 degrees. */
        int raw_y=((p[0]&15u)<<8)|p[1], raw_x=((p[2]&15u)<<8)|p[3];
        if (raw_x>=WIDTH || raw_y>=HEIGHT) continue;
        int x=WIDTH-1-raw_x, y=HEIGHT-1-raw_y;
        /* FT5336 contact IDs survive report reordering. A pad drag owns its
           contact until lift, including motion over the tabs or side strip. */
        uint16_t id=(uint16_t)(1u<<(p[2]>>4));
        if (!(pad_contacts&id)) {
#ifdef ZED_WIDE_RHYTHM
            if (!contains(pad_rect,x,y)) {
                if (contains(tap_rect,x,y)) scan.buttons|=BTN_TAP;
                else if (contains(clock_rect,x,y)) scan.aux|=AUX_CLOCK;
                else if (contains(slot_rects[0],x,y)) scan.buttons|=BTN_BANK;
                else if (contains(slot_rects[1],x,y)) scan.buttons|=BTN_SLOT2;
                else if (contains(hold_rect,x,y)) scan.buttons|=BTN_HOLD;
                else if (contains(page_rect,x,y)) scan.buttons|=BTN_PAGE;
                else if (y>=TAB_Y) for (unsigned n=0;n<TAB_COUNT;++n)
                    if (contains(tab_rect(n),x,y)) scan.buttons|=BTN_FX0<<n;
                continue;
            }
#else
            int strip=strip_button_at(x,y);
            if (strip>=0) {
                ButtonRect r=button_rect(strip);
                scan.buttons|=strip==1 && y>=r.y+r.h/2?BTN_PAGE:(1u<<strip);
                continue;
            }
            if (y<PAD_FRAME_TOP) {
                if (contains(clock_rect,x,y)) scan.aux|=AUX_CLOCK;
                else if (x>=TAB_LEFT && x<TAB_END) {
                    unsigned slot=(x-TAB_LEFT)/TAB_PITCH;
                    if (contains(tab_rect(slot),x,y)) scan.buttons|=BTN_FX0<<slot;
                }
                continue;
            }
            if (!contains(pad_rect,x,y)) continue;
#endif
            if (focus->index==0 && (!active || (prev_aux_mask&AUX_FREE)) &&
                x>=LEFT && x<LEFT+141 && y>=FIELD_TOP-4 && y<TOP) {
                scan.aux|=AUX_FREE;
                continue;
            }
        }
        captured|=id;
        if (!owner || id==primary_contact) {
            owner=id;
            scan.touching=true;
            scan.pad=(PadPoint){bound(x,LEFT,RIGHT),bound(y,TOP,BOTTOM)};
        }
    }
    pad_contacts=captured;
    primary_contact=owner;
    return scan;
}

static void apply_touch_scan(TouchScan scan,uint32_t now)
{
    uint16_t rising=scan.buttons & ~prev_btn_mask;
    uint8_t aux=scan.aux & (uint8_t)~prev_aux_mask;
    prev_btn_mask=scan.buttons;
    prev_aux_mask=scan.aux;
    bool tap=false;
    /* A held tab must not select a different effect while browsing pages. */
    static bool suppress_tabs;
    const uint16_t tabs=BTN_FX0*63u;
    if (!(scan.buttons&tabs)) suppress_tabs=false;
    else if (rising&BTN_PAGE) suppress_tabs=true;
    if (suppress_tabs) rising&=(uint16_t)~tabs;
#ifdef ZED_WIDE_RHYTHM
    PanelBank *target=focus;
    if ((rising&(BTN_BANK|BTN_SLOT2))==BTN_BANK) target=&banks[0];
    if ((rising&(BTN_BANK|BTN_SLOT2))==BTN_SLOT2) target=&banks[1];
#else
    PanelBank *target=(rising&BTN_BANK)?(focus==banks?&banks[1]:&banks[0]):focus;
#endif
    bool slot_changed=target!=focus;
    if (slot_changed) {
        focus=target;
        tabs_dirty=hold_button_dirty=bank_button_dirty=effect_details_dirty=true;
    }
    if (rising&BTN_PAGE) {
        static const int next_page[]={NEW_START,HAWTIN_START,DUB_START,CLASSIC_START};
        focus->page_start=next_page[focus->page_start/TAB_COUNT];
        tabs_dirty=bank_button_dirty=true;
    }
    bool switched=false;
    for (unsigned slot=0;slot<TAB_COUNT;++slot) {
        if (rising&(BTN_FX0<<slot)) {
            select_effect(focus->page_start+(int)slot);
            switched=true;
            break;
        }
    }
    bool latch_changed=!switched && focus->enabled && (rising&BTN_HOLD);
    if (latch_changed) {
        focus->held=!focus->held;
        hold_button_dirty=true;
#ifdef ZED_WIDE_RHYTHM
        bank_button_dirty=true;
#endif
    }
    bool changed=slot_changed || switched || latch_changed || active!=scan.touching;
    active=scan.touching;
    if (active && (scan.pad.x!=focus->positions[focus->index].x || scan.pad.y!=focus->positions[focus->index].y)) {
        focus->positions[focus->index]=scan.pad;
        changed=true;
    }
    if (!switched && (aux&AUX_FREE) && !focus->held) {
        focus->free_time=!focus->free_time;
        changed=true;
    }
    if (aux&AUX_CLOCK) {
#ifdef CDJ_LINK_SYNC
        if (cdj_link.status!=DJ_DISABLED) {
            if (link_mode==LINK_OFF) select_link();
            else {
                link_mode=LINK_OFF;
                auto_mode=true;
                locked=midi=tempo.have_tap=false;
                auto_tempo_reset_tracking();
            }
            changed=true;
        } else
#endif
        {
            auto_mode=!auto_mode; locked=midi=false; tempo.have_tap=false;
        }
    }
    if (rising&BTN_TAP) {
        tap_down_ms=now;
        auto_hold_pending=true;
        if (!tempo.have_tap || now-tempo.last_tap_ms>=200) {
#ifdef CDJ_LINK_SYNC
            link_mode=LINK_OFF;
#endif
            tempo_measure_tap(&tempo,now);
#ifdef ZED_WIDE_RHYTHM
            local_beat=1;
#endif
            tap=true;
            auto_tempo_reset_tracking();
            auto_mode=locked=midi=false;
            visual_phase=0; phase_ms=tap_ms=now; tap_lit=true;
            tap_button_dirty=true;
            changed=true;
        }
    }
    if (!(scan.buttons&BTN_TAP)) auto_hold_pending=false;
    if (auto_hold_pending && now-tap_down_ms>=700) {
        auto_hold_pending=false;
#ifdef CDJ_LINK_SYNC
        link_mode=LINK_OFF;
        changed=true;
#endif
        auto_mode=true;
        locked=midi=false;
        tempo.have_tap=false;
    }
    if (changed) {
        publish(tap);
        pad_dirty=true;
    }
}
void filter_panel_poll(void)
{
    if (boot_select) {
        boot_select=false; publish(false);
    }
    uint32_t now=HAL_GetTick();
    if (auto_mode) {
        unsigned measured=auto_tempo_poll();
        locked=measured!=0;
        if (measured && tempo.bpm100!=measured) {
            tempo.bpm100=measured;
#ifndef SIGNATURE_BOARD_PROFILE
            fx_engine_set_bpm(measured/100.0f);
#endif
            if (!splash) readouts();
        }
    }
    if (splash) {
        splash_poll(now);
        if (splash) return;
    }
    if (tabs_dirty) { tabs(); tabs_dirty=false; }
    if (bank_button_dirty) { button(1); bank_button_dirty=false; }
    if (effect_details_dirty) refresh_effect_details();
    else {
        if (hold_button_dirty) { button(0); hold_button_dirty=false; }
        if (pad_dirty) { update_cursor(); readouts(); }
    }
    pad_dirty=false;
    if (tap_lit && now-tap_ms>=100) { tap_lit=false; tap_button_dirty=true; }
    if (tap_button_dirty) { button(2); tap_button_dirty=false; }
    sync_status(now);
#if defined(CDJ_LINK_MONITOR) && !defined(ZED_WIDE_RHYTHM)
    cdj_status(now);
#endif
    backlight_poll(now);
}

void club_panel_poll_touch(void)
{
    if (splash) return;
    uint32_t now=HAL_GetTick();
    uint8_t report[CLUB_REPORT_BYTES];
    static uint32_t error_start;
    static bool wait_for_lift;
    bool valid_bus=club_read_touch_report(report);
    /* Some FT5336 units report 0xff until the first physical contact.
       Keep waiting visible in diagnostics and verify identity once a second. */
    static uint32_t last_probe;
    static bool identified;
    if (valid_bus && report[0]==0xff && !touch_diagnostics.reads) {
        if (!touch_diagnostics.probe_reads || now-last_probe>=1000u) {
            last_probe=now;
            ++touch_diagnostics.probe_reads;
            identified=club_touch_probe();
            if (!identified) ++touch_diagnostics.probe_errors;
        }
        if (identified) {
            ++touch_diagnostics.startup_waits;
            touch_diagnostics.streak=0;
            return;
        }
    }
    unsigned count=valid_bus?(report[0]&15u):0;
    if (!valid_bus || count>CLUB_TOUCH_LIMIT) {
        ++touch_diagnostics.errors;
        touch_diagnostics.last_error_ms=now;
        if (!touch_diagnostics.reads) ++touch_diagnostics.startup_errors;
        if (!valid_bus) ++touch_diagnostics.bus_errors;
        else {
            ++touch_diagnostics.invalid_counts;
            touch_diagnostics.invalid_header=report[0];
        }
        if (!touch_diagnostics.streak) error_start=now;
        if (++touch_diagnostics.streak>touch_diagnostics.max_streak)
            touch_diagnostics.max_streak=touch_diagnostics.streak;
        /* Preserve a deliberate latch. Release momentary captures only. */
        if (!wait_for_lift && (active || prev_btn_mask || prev_aux_mask) &&
            now-error_start>=50u) {
            pad_contacts=primary_contact=0;
            apply_touch_scan((TouchScan){0},now);
            wait_for_lift=true;
            ++touch_diagnostics.stale_releases;
        }
        return;
    }
    touch_diagnostics.streak=0;
    if (!touch_diagnostics.reads) touch_diagnostics.first_valid_ms=now;
    ++touch_diagnostics.reads;
    /* Swallow the entire wake gesture, even across missing I2C reports. */
    if (count) {
        if (dimmed) wait_for_lift=true;
        display_activity(now);
    }
    if (wait_for_lift && count) return;
    wait_for_lift=false;
    TouchScan scan=scan_contacts(report);
    if (count>touch_diagnostics.maximum) touch_diagnostics.maximum=count;
    if (count) {
        for (unsigned i=0;i<sizeof report;++i) {
            touch_diagnostics.last_report[i]=report[i];
            if (count>=2) touch_diagnostics.multi_report[i]=report[i];
        }
    }
    if (count>=2 && scan.touching && scan.buttons) ++touch_diagnostics.multi_with_button;
    apply_touch_scan(scan,now);
}

#ifdef SIGNATURE_BOARD_PROFILE
void club_profile_gesture(float x,float y,bool pressed)
{
    focus->positions[focus->index]=(PadPoint){LEFT+(int)(x*(RIGHT-LEFT)),BOTTOM-(int)(y*(BOTTOM-TOP))};
    bool physical_active=active;
    active=pressed;
    update_cursor();
    readouts();
    active=physical_active;
}
#endif
