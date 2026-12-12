#include "filter_panel.h"
#include "input_meter.h"
#include "signature_fx.h"
#include "tempo_sync.h"
#include "auto_tempo.h"
#include "zed_art.h"
#include "club_font.h"
#include "club_touch_report.h"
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
#define PIXELS club_test_pixels
#endif

#define RGB(v) (0xff000000u | (v))
static const uint32_t black=RGB(0x08080A), panel=RGB(0x13151A), border=RGB(0x282C34);
static const uint32_t grid=RGB(0x1C1F26), ink=RGB(0xEEEEF1), muted=RGB(0x838894);
static const uint32_t green=RGB(0x39FF14), orange=RGB(0xFF7A00), red=RGB(0xFF2A4B);
typedef struct { FxMode mode; const char *tab,*name; uint32_t color; } Effect;
static const Effect effects[8]={
    {FX_DD7_DUB,"DD-7","DUB DELAY",RGB(0xFF7A00)}, {FX_BLACKHOLE,"BLKH","BLACKHOLE",RGB(0x00D1FF)},
    {FX_GATER,"GATE","SYNC GATER",RGB(0x39FF14)}, {FX_DRIVE_FILTER,"DRIV","DRIVE FILTER",RGB(0xFF2A4B)},
    {FX_DELAY,"TAPE","TAPE DELAY",RGB(0xFFBD52)}, {FX_FILTER,"FILT","DJ FILTER",RGB(0x26D5AD)},
    {FX_ROLL,"ROLL","BEAT ROLL",RGB(0xD4E853)}, {FX_REVERB,"PLAT","STEREO VERB",RGB(0xBA9CFF)}
};
enum { HAWTIN_START=0, CLASSIC_START=4, TAB_COUNT=4, TAB_PITCH=58,
       STATUS_LEFT=TAB_COUNT*TAB_PITCH, BEAT_X=STATUS_LEFT+11,
       STATUS_END=338, LATCH_X=STATUS_END-24, STATUS_CENTER=LATCH_X-26 };
enum { WIDTH=480, HEIGHT=272, PAD_W=360, PAD_Y=36, LEFT=6, RIGHT=353, TOP=65, BOTTOM=243,
       PLOT_W=RIGHT-LEFT+1, MID=154, RAD=18 };
typedef struct { int x,y; } PadPoint;
static PadPoint positions[8], cursor;
static int current;
static int visible_start=HAWTIN_START;
static bool held,active,boot_select;
static bool effect_details_dirty,hold_button_dirty,tabs_dirty,bank_button_dirty,tap_button_dirty,pad_dirty;
static bool auto_mode=true,locked,midi,tap_lit;
static int beat_led=-1;
static uint8_t prev_btn_mask,prev_aux_mask;
static uint32_t tap_ms,phase_ms,last_midi_ms;
static uint32_t tap_down_ms;
static bool auto_hold_pending;
static uint64_t visual_phase;
static TempoSync tempo;
static int wave[PLOT_W];
enum { LED_COUNT=12, PEAK_HOLD_MS=400, PEAK_FALL_MS=80 };
typedef struct {
    float body_db;
    int peak;
    uint32_t peak_ms;
    uint8_t drawn[LED_COUNT];
} LedMeter;
static LedMeter meters[2];
static uint32_t meter_ms;
static char fields[4][26], sync_text[28];
static bool free_time;
static uint32_t splash_start;
static unsigned splash_stage,track_width;
static bool splash;

static inline int bound(int v,int lo,int hi) { return v<lo?lo:(v>hi?hi:v); }
static inline uint32_t accent(void) { return effects[current].color; }
static bool freeze_effect(void)
{
    FxMode mode=effects[current].mode;
    return mode==FX_TAPE || mode==FX_PLAT || mode==FX_DD7 || mode==FX_BLKH;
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
static float x_value(void) { return (float)(positions[current].x-LEFT)/(RIGHT-LEFT); }
static float y_value(void) { return (float)(BOTTOM-positions[current].y)/(BOTTOM-TOP); }

static void tabs(void)
{
    for (int i=0;i<TAB_COUNT;++i) {
        int x=TAB_PITCH*i+1, w=TAB_PITCH-2;
        const Effect *fx=&effects[visible_start+i];
        bool chosen=visible_start+i==current;
        fill(x,3,w,29,panel);
        frame(x,3,w,29,chosen?accent():border);
        text_at(x+(w-(int)strlen(fx->tab)*6)/2,14,fx->tab,chosen?accent():muted,panel,12);
        fill(x,33,w,2,chosen?accent():border);
    }
}
enum { PAD_FRAME_TOP=PAD_Y+1, PAD_FRAME_HEIGHT=HEIGHT-PAD_Y-2,
       STRIP_SIDE_MARGIN=2, STRIP_ROW_GAP=3, STRIP_COUNT=3,
       BUTTON_W=WIDTH-PAD_W-2*STRIP_SIDE_MARGIN,
       BUTTON_H=(PAD_FRAME_HEIGHT-(STRIP_COUNT-1)*STRIP_ROW_GAP)/STRIP_COUNT };
_Static_assert(STRIP_COUNT*BUTTON_H+(STRIP_COUNT-1)*STRIP_ROW_GAP==PAD_FRAME_HEIGHT,
               "Control strip must fit three equal rows");
typedef struct { int x,y,w,h; } ButtonRect;
static ButtonRect button_rect(unsigned n)
{
    return (ButtonRect){PAD_W+STRIP_SIDE_MARGIN,PAD_FRAME_TOP+(int)n*(BUTTON_H+STRIP_ROW_GAP),
                        BUTTON_W,BUTTON_H};
}
static int strip_button_at(int x,int y)
{
    for (int n=0;n<STRIP_COUNT;++n) {
        ButtonRect r=button_rect(n);
        if (x>=r.x && x<r.x+r.w && y>=r.y && y<r.y+r.h) return n;
    }
    return -1;
}
static void button(unsigned n)
{
    ButtonRect r=button_rect(n);
    int x=r.x,y=r.y,w=r.w,h=r.h;
    bool on=n==0?held:(n==1 || tap_lit);
    uint32_t light=orange;
    bool latch=n==0 && held;
    if (latch) light=RGB(0xFF2A2A);
    uint32_t bg=latch?light:(on?dim(light,29):panel);
    fill(x,y,w,h,bg); frame(x,y,w,h,on?light:border);
    fill(x+2,y+2,w-4,2,on?light:border);
    const char *title=n==0?"HOLD":(n==1?"BANK A/B":"TAP");
    const char *sub=n==0?(held?(freeze_effect()?"FROZEN":"ACTIVE"):"OFF"):
        (n==1?(current>=CLASSIC_START?"[ BANK A ]":"[ BANK B ]"):"HOLD FOR AUTO");
    int title_y=y+(h-35)/2;
    text_at(x+(w-(int)strlen(title)*12)/2,title_y,title,latch?RGB(0x0B0B0D):(on?light:ink),bg,16);
    text_at(x+(w-(int)strlen(sub)*6)/2,title_y+28,sub,latch?RGB(0x0B0B0D):(on?light:muted),bg,12);
}
static void field(unsigned n,const char *s)
{
    if (!strcmp(fields[n],s)) return;
    int y=n<2?44:257;
    fill(n&1?181:7,y,171,7,black);
    int x=n&1?352-6*(int)strlen(s):8;
    text_at(x,y,s,ink,black,12);
    strcpy(fields[n],s);
}
static FxControlBus panel_controls(void)
{
    FxControlBus c=fx_engine_controls();
    c.requested_fx=effects[current].mode;
    c.x_norm=x_value(); c.y_norm=y_value();
    c.touch_active=active; c.hold_active=held;
    c.global_bpm=tempo.bpm100/100.0f;
    c.inline_mode=false; c.free_time=free_time;
    return c;
}
static void readouts(void)
{
    FxControlBus c=panel_controls();
    FxStatusText text;
    fx_table[c.requested_fx].get_status_text(&c,&text);
    for (unsigned i=0;i<3;++i) field(i,text.field[i]);
    field(3,effects[current].name);
}

static bool grid_pixel(int x,int y)
{
    bool vertical=(x==90 || x==180 || x==270) && ((y-PAD_Y)%10<3);
    bool horizontal=(y==95 || y==154 || y==213) && (x%10<3);
    return vertical || horizontal;
}
static uint32_t wave_color,glow_color;
static uint32_t plot_pixel(int x,int y)
{
    uint32_t color=grid_pixel(x,y)?grid:black;
    int i=x-LEFT;
    int a=wave[i?i-1:0],b=wave[i];
    if ((y>=a && y<=b)||(y>=b && y<=a)) color=wave_color;
    if (cursor.x>=0) {
        int dx=x-cursor.x,dy=y-cursor.y;
        int d=dx*dx+dy*dy;
        if ((d>=108 && d<=149)||(d>=33 && d<=52)||
           ((dx>=-1&&dx<=1&&dy>=-RAD&&dy<=RAD)||(dy>=-1&&dy<=1&&dx>=-RAD&&dx<=RAD)))
            color=held?RGB(0x642020):glow_color;
        if ((d>=117 && d<=130)||(d>=37 && d<=45)||d<=5||
            (dx==0&&dy>=-RAD&&dy<=RAD)||(dy==0&&dx>=-RAD&&dx<=RAD)) color=held?RGB(0xFF2A2A):accent();
    }
    return color;
}
static void paint_cursor(PadPoint p)
{
    if (p.x<0) return;
    for (int y=bound(p.y-RAD,TOP,BOTTOM);y<=bound(p.y+RAD,TOP,BOTTOM);++y)
        for (int x=bound(p.x-RAD,LEFT,RIGHT);x<=bound(p.x+RAD,LEFT,RIGHT);++x)
            pixel(x,y,plot_pixel(x,y));
}
static void update_cursor(void)
{
    PadPoint old=cursor;
    cursor=(active || held)?positions[current]:(PadPoint){-1,-1};
    if (old.x==cursor.x && old.y==cursor.y) return;
    paint_cursor(old); paint_cursor(cursor);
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
static void draw_indicator(int left,int top,uint32_t fg)
{
    for (int y=0;y<9;++y) {
        for (int x=0;x<9;++x) {
            unsigned alpha=led_aa_mask_9x9[y][x];
            if (!alpha) continue;
            uint32_t color=fg;
            if (alpha!=255) {
                unsigned r=blend_channel((black>>16)&255,(fg>>16)&255,alpha);
                unsigned g=blend_channel((black>>8)&255,(fg>>8)&255,alpha);
                unsigned b=blend_channel(black&255,fg&255,alpha);
                color=RGB((r<<16)|(g<<8)|b);
            }
            pixel(left+x,top+y,color);
        }
    }
}
enum { STATUS_GLYPH_H=7, STATUS_ROW_PITCH=15,
       BPM_Y=(PAD_Y-STATUS_ROW_PITCH-STATUS_GLYPH_H)/2, CPU_Y=BPM_Y+STATUS_ROW_PITCH };
static void sync_status(uint32_t now)
{
    const uint64_t beat=6000000u;
    visual_phase=(visual_phase+(uint64_t)(uint32_t)(now-phase_ms)*tempo.bpm100)%beat;
    phase_ms=now;
    bool external=midi && now-last_midi_ms<250;
    const char *clock_source=external?"EXT ":(auto_mode?(locked?"AUTO ":"SEEK "):(midi?"INT ":"TAP "));
    char top[26]; value(top,clock_source,(tempo.bpm100+50)/100," BPM");
    if (strcmp(sync_text,top)) {
        fill(STATUS_CENTER-36,BPM_Y,72,STATUS_GLYPH_H,black);
        text_at(STATUS_CENTER-3*(int)strlen(top),BPM_Y,top,ink,black,12);
        strcpy(sync_text,top);
    }
    static int last_pct=-1;
    static int last_latch=-1;
    int latch=held?(freeze_effect()?2:1):0;
    if (last_latch!=latch) {
        frame(1,PAD_FRAME_TOP,358,PAD_FRAME_HEIGHT,latch?RGB(0xFF2A2A):border);
        fill(LATCH_X,CPU_Y,24,STATUS_GLYPH_H,black);
        if (latch) text_at(LATCH_X,CPU_Y,latch==2?"FRZ":"HOLD",RGB(0xFF2A2A),black,12);
        paint_cursor(cursor);
        last_latch=latch;
    }
    static uint32_t last_cpu_ms;
    if (last_pct<0 || now-last_cpu_ms>=250) {
        last_cpu_ms=now;
        int pct=bound((int)(dsp_cpu_avg_pct+0.5f),0,99);
        if (pct!=last_pct) {
            char cpu[26]; value(cpu,"CPU: ",(unsigned)pct,"%");
            fill(STATUS_CENTER-24,CPU_Y,48,STATUS_GLYPH_H,black);
            text_at(STATUS_CENTER-3*(int)strlen(cpu),CPU_Y,cpu,pct>=80?red:(pct>=60?orange:green),black,12);
            last_pct=pct;
        }
    }
    bool on=effects[current].mode==FX_GATE ? gater_level()>100 : visual_phase<700000u;
    if ((int)on!=beat_led) {
        beat_led=on;
        draw_indicator(BEAT_X-4,13,on?green:border);
    }
}
static void publish(void)
{
    fx_engine_publish(panel_controls());
}
static void refresh_effect_details(void)
{
    wave_color=dim(accent(),62); glow_color=dim(accent(),96);
    update_cursor();
    paint_cursor(cursor);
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
    if (current==index) return;
    bool bank_changed=(index/TAB_COUNT)!=(current/TAB_COUNT);
    hold_button_dirty|=held;
    held=active=false;
    current=index;
    tabs_dirty=true;
    bank_button_dirty|=bank_changed;
    effect_details_dirty=true;
}

void input_meter_init(void)
{
    splash=true;
    beat_led=-1;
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
    int last_left=WIDTH-STRIP_SIDE_MARGIN-9;
    draw_indicator(last_left-11*(LED_COUNT-1-(int)i),6+14*(int)ch,fg);
}
void input_meter_draw(const InputWindow *w,uint32_t now)
{
    if (splash) return;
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
    char msg[26]; value(msg,"AUDIO STOPPED ",code,"");
    BSP_LCD_Clear(black);
    text_at(32,118,msg,red,black,20);
}
bool filter_panel_init(void)
{
    if (BSP_TS_Init(480,272)!=TS_OK) {
        text_at(48,120,"TOUCH INIT FAILED",red,black,16); return false;
    }
    for (unsigned i=0;i<8;++i) positions[i]=(PadPoint){(LEFT+RIGHT)/2,BOTTOM};
    positions[0].y=(TOP+BOTTOM)/2;
    cursor=(PadPoint){-1,-1};
    tempo_sync_init(&tempo);
    prev_btn_mask=prev_aux_mask=0;
    boot_select=true; phase_ms=HAL_GetTick(); visual_phase=0;
    wave_color=dim(accent(),62); glow_color=dim(accent(),96);
    return true;
}
static void show_panel(uint32_t now)
{
    BSP_LCD_Clear(black);
    frame(1,PAD_FRAME_TOP,358,PAD_FRAME_HEIGHT,border);
    for (int x=LEFT;x<=RIGHT;++x) {
        wave[x-LEFT]=MID;
        pixel(x,MID,wave_color);
        if ((x-LEFT)%11==0) {
            for (int n=0;n<((x-LEFT)%44==0?5:2);++n) {
                pixel(x,39+n,border); pixel(x,268-n,border);
            }
        }
    }
    for (int y=TOP;y<=BOTTOM;++y) for (int x=LEFT;x<=RIGHT;++x)
        if (y!=MID && grid_pixel(x,y)) pixel(x,y,grid);
    tabs(); sync_status(now);
    text_at(340,7,"L",muted,black,12); text_at(340,21,"R",muted,black,12);
    for (unsigned n=0;n<3;++n) button(n);
    readouts();
}
static void splash_poll(uint32_t now)
{
    uint32_t age=now-splash_start;
    if (age>=2400) {
        splash=false;
        show_panel(now);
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
enum { BTN_HOLD=1u, BTN_BANK=2u, BTN_TAP=4u, BTN_FX0=8u,
       AUX_FREE=1u, AUX_CLOCK=2u };
typedef struct {
    uint8_t buttons,aux;
    bool touching;
    PadPoint pad;
} TouchScan;

/* Counts and the last multi-contact report remain available to SWD after release. */
static volatile struct {
    uint32_t reads, errors, maximum, multi_with_button;
    uint8_t multi_report[CLUB_REPORT_BYTES], last_report[CLUB_REPORT_BYTES];
} touch_diagnostics;

static TouchScan scan_contacts(const uint8_t report[CLUB_REPORT_BYTES])
{
    TouchScan scan={0};
    uint8_t count=report[0]&15u;
    if (count>CLUB_TOUCH_LIMIT) count=CLUB_TOUCH_LIMIT;
    for (uint8_t i=0;i<count;++i) {
        const uint8_t *p=&report[1+6*i];
        if ((p[0]>>6)==1 || (p[2]>>4)==15) continue;
        /* The Discovery BSP swaps controller X/Y; enclosure mounting adds 180 degrees. */
        int raw_y=((p[0]&15u)<<8)|p[1], raw_x=((p[2]&15u)<<8)|p[3];
        if (raw_x>=WIDTH || raw_y>=HEIGHT) continue;
        int x=WIDTH-1-raw_x, y=HEIGHT-1-raw_y;
        int strip=strip_button_at(x,y);
        if (strip>=0) scan.buttons|=(uint8_t)(1u<<strip);
        else if (y<PAD_Y && x<TAB_COUNT*TAB_PITCH) scan.buttons|=(uint8_t)(BTN_FX0<<(x/TAB_PITCH));
        else if (y<PAD_Y && x>=STATUS_LEFT && x<STATUS_END) scan.aux|=AUX_CLOCK;
        else if (current==0 && (!active || (prev_aux_mask&AUX_FREE)) &&
                 x>=7 && x<148 && y>=40 && y<62) scan.aux|=AUX_FREE;
        else if (!scan.touching && y>=PAD_Y && x<PAD_W) {
            scan.touching=true;
            scan.pad=(PadPoint){bound(x,LEFT,RIGHT),bound(y,TOP,BOTTOM)};
        }
    }
    return scan;
}

static void apply_touch_scan(TouchScan scan,uint32_t now)
{
    uint8_t rising=scan.buttons & (uint8_t)~prev_btn_mask;
    uint8_t aux=scan.aux & (uint8_t)~prev_aux_mask;
    prev_btn_mask=scan.buttons;
    prev_aux_mask=scan.aux;
    int target=current;
    if (rising&BTN_BANK) {
        visible_start=current>=CLASSIC_START?HAWTIN_START:CLASSIC_START;
        target=visible_start+current%TAB_COUNT;
    }
    /* Resolve simultaneous controls once: bank, lowest pressed slot, then pad. */
    for (unsigned slot=0;slot<TAB_COUNT;++slot) {
        if (rising&(BTN_FX0<<slot)) {
            target=visible_start+(int)slot;
            break;
        }
    }
    bool switched=target!=current;
    if (switched) select_effect(target);
    bool latch_changed=!switched && (rising&BTN_HOLD);
    if (latch_changed) {
        held=!held;
        hold_button_dirty=true;
    }
    bool changed=switched || latch_changed || active!=scan.touching;
    active=scan.touching;
    if (active && (scan.pad.x!=positions[current].x || scan.pad.y!=positions[current].y)) {
        positions[current]=scan.pad;
        changed=true;
    }
    if (!switched && (aux&AUX_FREE) && !held) {
        free_time=!free_time;
        changed=true;
    }
    if (aux&AUX_CLOCK) {
        auto_mode=!auto_mode; locked=midi=false; tempo.have_tap=false;
    }
    if (rising&BTN_TAP) {
        tap_down_ms=now;
        auto_hold_pending=true;
        if (!tempo.have_tap || now-tempo.last_tap_ms>=200) {
            tempo_sync_tap(&tempo,now);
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
        auto_mode=true;
        locked=midi=false;
        tempo.have_tap=false;
    }
    if (changed) {
        publish();
        pad_dirty=true;
    }
}
void filter_panel_poll(void)
{
    if (boot_select) {
        boot_select=false; publish();
    }
    uint32_t now=HAL_GetTick();
    if (auto_mode) {
        unsigned measured=auto_tempo_poll();
        locked=measured!=0;
        if (measured && tempo.bpm100!=measured) {
            tempo.bpm100=measured;
            fx_engine_set_bpm(measured/100.0f);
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
}

void club_panel_poll_touch(void)
{
    if (splash) return;
    uint32_t now=HAL_GetTick();
    uint8_t report[CLUB_REPORT_BYTES];
    if (!club_read_touch_report(report)) {
        ++touch_diagnostics.errors;
        return;
    }
    unsigned count=report[0]&15u;
    if (count>CLUB_TOUCH_LIMIT) { ++touch_diagnostics.errors; return; }
    TouchScan scan=scan_contacts(report);
    ++touch_diagnostics.reads;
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
    if (current!=1) select_effect(1);
    positions[current]=(PadPoint){LEFT+(int)(x*(RIGHT-LEFT)),BOTTOM-(int)(y*(BOTTOM-TOP))};
    held=((int)(x*100)%8)==0; active=pressed; publish(); update_cursor(); readouts();
}
#endif
