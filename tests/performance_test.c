#include "filter_panel.h"
#include "tempo_sync.h"
#ifdef XONE_AUTO_TEMPO
#include "auto_tempo.h"
#endif
#include "fx_engine.h"
#include "stm32746g_discovery_lcd.h"
#include "stm32746g_discovery_ts.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int Font16;
static TS_StateTypeDef touch;
static uint32_t tick;
static char visible_bpm[12];
#ifdef XONE_SIGNATURE
static char effect_name[48];
#endif

void BSP_LCD_SetTextColor(uint32_t color) { (void)color; }
void BSP_LCD_SetBackColor(uint32_t color) { (void)color; }
void BSP_LCD_SetFont(int *font) { assert(font == &Font16); }
void BSP_LCD_FillRect(int x,int y,int w,int h)
{
    assert(x>=0 && y>=0 && x+w<=480 && y+h<=272);
}
void BSP_LCD_DisplayStringAt(int x,int y,uint8_t *text,int alignment)
{
    assert(alignment==LEFT_MODE && x+11*(int)strlen((const char *)text)<=480 && y+16<=272);
    if (x==9 && (y==60 || y==46)) {
        assert(strlen((const char *)text)<sizeof visible_bpm);
        memcpy(visible_bpm,text,strlen((const char *)text)+1);
    }
#ifdef XONE_SIGNATURE
    if (x==12 && y==244) {
        assert(strlen((const char *)text)<sizeof effect_name);
        memcpy(effect_name,text,strlen((const char *)text)+1);
    }
#endif
}
int BSP_TS_Init(int w,int h) { assert(w==480 && h==272); return TS_OK; }
int BSP_TS_GetState(TS_StateTypeDef *state) { *state=touch; return TS_OK; }
uint32_t HAL_GetTick(void) { return tick; }

static void press(int x,int y,uint32_t ms)
{
    tick=ms;
    touch=(TS_StateTypeDef){1,{x},{y}};
    filter_panel_poll();
    filter_panel_poll(); /* A held finger counts as one tap. */
    touch.touchDetected=0;
    filter_panel_poll();
}

static void check_clock(void)
{
    TempoSync c;
    tempo_sync_init(&c);
    uint32_t t=UINT32_MAX-100;
    assert(!tempo_sync_tap(&c,t));
    assert(tempo_sync_tap(&c,t+=1000) && c.bpm100==6000);
    assert(!tempo_sync_tap(&c,t+25));
    assert(tempo_sync_tap(&c,t+=333) && c.bpm100==9002);
    assert(!tempo_sync_tap(&c,t+=2300) && c.bpm100==9002);
    assert(tempo_sync_tap(&c,t+=505));
    tempo_sync_tap(&c,t+=495);
    assert(c.bpm100==12000);
    t=UINT32_MAX-5000;
    assert(!tempo_sync_midi_byte(&c,0xF8,t));
    for (unsigned i=1;i<=24;++i) {
        t+=25000;
        assert(!tempo_sync_midi_byte(&c,0x90,t));
        bool changed=tempo_sync_midi_byte(&c,0xF8,t);
        assert(changed==(i==24));
    }
    assert(c.bpm100==10000);
    assert(!tempo_sync_midi_byte(&c,0xF8,t+150000));
}

static void check_echo(unsigned expected_frame)
{
    int16_t in[BLOCK_WORDS]={0},out[BLOCK_WORDS];
    InputWindow meter={0};
    for(unsigned i=0;i<64;++i) fx_engine_process_metered(in,out,&meter);
    for(unsigned pos=0;pos<36000;pos+=BLOCK_FRAMES) {
        in[0]=pos==0?8000:0;
        fx_engine_process_metered(in,out,&meter);
        for(unsigned i=0;i<BLOCK_FRAMES;++i) {
            assert(out[2*i]==(pos+i==expected_frame?8000:0));
            assert(out[2*i+1]==0);
        }
    }
}

static void check_tapped_roll(void)
{
    InputWindow meter={0};
    int16_t in[BLOCK_WORDS]={0},out[BLOCK_WORDS];
    for (unsigned b=0; b<128; ++b) {
        memset(in,0,sizeof in);
        for (unsigned i=0; i<BLOCK_FRAMES; ++i)
            if (b*BLOCK_FRAMES+i==8192-1800+512) in[2*i+1]=6000;
        fx_engine_process_metered(in,out,&meter);
    }
    press(205,65,3100);
    press(467,231,3200);
    memset(in,0,sizeof in);
    for (unsigned b=0; b<225; ++b) {
        fx_engine_process_metered(in,out,&meter);
        for (unsigned i=0; i<BLOCK_FRAMES; ++i) {
            unsigned phase=(b*BLOCK_FRAMES+i)%1800;
            assert(out[2*i]==0);
            if (phase==512) assert(out[2*i+1]>5900 && out[2*i+1]<=6000);
            else assert(abs(out[2*i+1])<100);
        }
    }
}

int main(void)
{
    check_clock();
    fx_engine_init();
#ifdef XONE_AUTO_TEMPO
    auto_tempo_init();
#endif
    assert(filter_panel_init());
    assert(strcmp(visible_bpm,"120.0 BPM")==0);
    press(125,20,100); /* Delay */
    check_echo(UINT32_MAX);
    press(205,65,200); /* Arm Hold, then touch and release the pad. */
    press(240,231,300);
    press(140,63,1000); press(140,63,1600);
    assert(strcmp(visible_bpm,"100.0 BPM")==0);
    check_echo(28800); /* Same latched quarter-note after tapping elsewhere. */
    press(205,65,2300);
    check_echo(UINT32_MAX);
    press(205,65,2500);
    press(150,231,2600);
    check_echo(21600); /* Dotted eighth at 100 BPM. */
    press(210,20,2700); press(125,20,2800);
    check_echo(UINT32_MAX);
    press(210,20,3000);
    check_tapped_roll();
#ifdef XONE_AUTO_TEMPO
    /* The previous tap selected manual. Feed 125 BPM through the same
       producer and panel poll used on the board while Hold is latched. */
    int16_t kick[BLOCK_WORDS];
    for (unsigned b=0;b<6000;++b) {
        for (unsigned i=0;i<BLOCK_FRAMES;++i) {
            unsigned phase=(b*BLOCK_FRAMES+i)%23040;
            kick[2*i]=kick[2*i+1]=(phase<2400 && phase%800<400)?8000:0;
        }
        auto_tempo_input(kick);
        if (b%8==0) filter_panel_poll();
    }
    assert(strcmp(visible_bpm,"100.0 BPM")==0);
    press(50,68,12000);
    assert(strcmp(visible_bpm,"125.0 BPM")==0);
    memset(kick,0,sizeof kick);
    for (unsigned b=0;b<3000;++b) {
        auto_tempo_input(kick);
        if (b%8==0) filter_panel_poll();
    }
    assert(strcmp(visible_bpm,"125.0 BPM")==0);
#endif
#ifdef XONE_SIGNATURE
    press(341,22,13000);
    press(38,22,13100);
    press(467,231,13200);
    press(201,62,13300);
    assert(strstr(effect_name,"FROZEN"));
    press(201,62,13400);
    assert(strstr(effect_name,"HOLD TO FREEZE"));
    press(116,22,13500);
    press(12,132,13600);
    assert(strcmp(effect_name,"BLACKHOLE DARK REVERB")==0);
    press(196,22,13700);
    press(467,131,13800);
    assert(strcmp(effect_name,"SYNC GATER")==0);
    press(280,22,13900);
    press(466,131,14000);
    assert(strcmp(effect_name,"DRIVE + SCULPT")==0);
    filter_panel_midi_byte(0xFA,0);
    for (unsigned k=0;k<=24;++k) filter_panel_midi_byte(0xF8,25000*k);
    assert(strcmp(visible_bpm,"100.0 BPM")==0);
    press(340,20,15000);
    press(125,20,15100);
    assert(strcmp(effect_name,"1/4")==0 || strcmp(effect_name,"3/16")==0);
#endif
    puts("PASS: tap, clock wrap, MIDI beat, LCD bounds, Hold, release, FX switching, tapped stereo PCM timing");
}
