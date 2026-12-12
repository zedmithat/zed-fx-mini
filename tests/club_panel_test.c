#include "filter_panel.h"
#include "club_font.h"
#include "club_touch_report.h"
volatile float dsp_cpu_avg_pct;
#include "input_meter.h"
#include "signature_fx.h"
#include "auto_tempo.h"
#include "stm32746g_discovery_lcd.h"
#include "stm32746g_discovery_ts.h"
#include <math.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

uint32_t club_test_pixels[480*272];
static uint32_t tick,fg;
static unsigned fills;
static TS_StateTypeDef touch;
static char source[26],bpm[26],route[26],shape[26],hold[26];
static char tab_names[4][5];
static char first_field[26],second_field[26];
void BSP_LCD_SetTextColor(uint32_t color) { fg=color; }
void BSP_LCD_Clear(uint32_t c) { for (int i=0;i<480*272;++i) club_test_pixels[i]=c; }
void BSP_LCD_FillRect(int x,int y,int w,int h)
{
    assert(x>=0 && y>=0 && x+w<=480 && y+h<=272 && w>0 && h>0);
    ++fills;
    for (int j=y;j<y+h;++j) for (int i=x;i<x+w;++i) club_test_pixels[j*480+i]=fg;
}
static uint32_t viewed_pixel(int x,int y)
{
    return club_test_pixels[(271-y)*480+479-x];
}
void club_test_text(int x,int y,const char *s,unsigned scale,uint32_t fg,uint32_t bg)
{
    assert(x>=0 && y>=0);
    assert(x+(int)(6*scale)*(int)strlen((char *)s)<=480 && y+(int)(7*scale)<=272);
    if (x==288-3*(int)strlen(s) && y==7) strcpy(bpm,(char *)s);
    if (x==288-3*(int)strlen(s) && y==22) strcpy(source,(char *)s);
    if (y==164) strcpy(route,(char *)s);
    if (y==85) strcpy(hold,(char *)s);
    if (y==257 && x>180) strcpy(shape,(char *)s);
    if (y==44 && x==8) strcpy(first_field,s);
    if (y==44 && x>180) strcpy(second_field,s);
    if (y==14 && x<232) strcpy(tab_names[x/58],(char *)s);
    for (;*s;++s,x+=6*scale) {
        for (unsigned j=0;j<7*scale;++j)
            for (unsigned i=0;i<6*scale;++i) {
                unsigned col=i/scale;
                bool bit=col<5 && (club_glyphs[(unsigned char)*s-32][col] & (1u<<(j/scale)));
                assert(viewed_pixel(x+i,y+j)==(bit?fg:bg));
            }
    }
}
int BSP_TS_Init(int w,int h) { assert(w==480 && h==272); return TS_OK; }
int BSP_TS_GetState(TS_StateTypeDef *s) { *s=touch; return TS_OK; }
bool club_read_touch_report(uint8_t report[CLUB_REPORT_BYTES])
{
    memset(report,0xff,CLUB_REPORT_BYTES);
    report[0]=(uint8_t)touch.touchDetected;
    for (int i=0;i<touch.touchDetected && i<CLUB_TOUCH_LIMIT;++i) {
        uint8_t *p=&report[1+6*i];
        p[0]=(uint8_t)((touch.touchEventId[i]<<6)|(touch.touchY[i]>>8));
        p[1]=(uint8_t)touch.touchY[i];
        p[2]=(uint8_t)((i<<4)|(touch.touchX[i]>>8));
        p[3]=(uint8_t)touch.touchX[i];
    }
    return true;
}
uint32_t HAL_GetTick(void) { return tick; }
bool club_test_snapshot(int16_t pcm[32])
{
    for (unsigned i=0;i<32;++i)
        pcm[i]=(int16_t)(6500*sin(0.44*i)+4000*sin(1.5*i));
    return true;
}
static void poll_touch_and_panel(void)
{
    club_panel_poll_touch();
    filter_panel_poll();
}
static void down(int x,int y,unsigned ms)
{
    tick=ms; touch=(TS_StateTypeDef){1,{479-x},{271-y}}; poll_touch_and_panel();
}
static void lift(unsigned ms) { tick=ms; touch.touchDetected=0; poll_touch_and_panel(); }
static void press(int x,int y,unsigned ms) { down(x,y,ms); lift(ms+20); }
static void freeze_bank_test(void)
{
    int16_t input[BLOCK_WORDS],output[BLOCK_WORDS];
    static int16_t reference[45][BLOCK_WORDS];
    InputWindow meter={0};
    press(40,50,825);
    down(6,185,830);
    for (int i=0;i<BLOCK_FRAMES;++i) {
        input[2*i]=(int16_t)(6000*sin(0.2*i));
        input[2*i+1]=(int16_t)(4000*cos(0.3*i));
    }
    for (int i=0;i<128;++i) fx_engine_process_metered(input,output,&meter);
    lift(850); press(422,75,860);
    memset(input,0,sizeof input);
    for (int i=0;i<90;++i) fx_engine_process_metered(input,output,&meter);
    /* 45 blocks span three frozen 20 ms loops. */
    int peak[2]={0};
    for (int i=0;i<45;++i) {
        fx_engine_process_metered(input,reference[i],&meter);
        for (int n=0;n<BLOCK_WORDS;++n)
            if (reference[i][n]>peak[n%2]) peak[n%2]=reference[i][n];
    }
    assert(peak[0]>500 && peak[1]>500);
    for (int i=0;i<45;++i) {
        lift(900+30*i);
        fx_engine_process_metered(input,output,&meter);
        assert(!memcmp(output,reference[i],sizeof output));
    }
    assert(!strcmp(hold,"FROZEN") && !strcmp(shape,"DUB DELAY"));
    assert(!strcmp(tab_names[0],"DD-7") && !strcmp(tab_names[3],"DRIV"));
}
static void save_image(const char *filename)
{
    FILE *f=fopen(filename,"wb"); assert(f);
    fprintf(f,"P6\n480 272\n255\n");
    for (unsigned i=0;i<480*272;++i) {
        uint32_t c=viewed_pixel(i%480,i/480);
        fputc((c>>16)&255,f); fputc((c>>8)&255,f); fputc(c&255,f);
    }
    fclose(f);
}

static void check_led_meter(void)
{
    InputWindow w={0};
    uint32_t now=12000;
    input_meter_draw(&w,now);
    for (int i=0;i<12;++i) {
        int x=352+11*i;
        assert(viewed_pixel(x,10)==0xff1a1a20 && viewed_pixel(x,6)==0xff111115);
    }
    const int db[]={-24,-20,-16,-12,-9,-6,-3,0,3,6,10};
    for (int i=0;i<12;++i) {
        unsigned sample=i==11?CLIP_WARNING:(unsigned)ceil(32768*pow(10,(db[i]-12)/20.0));
        w.peak[0]=sample;
        w.frames=64;
        w.energy[0]=(uint64_t)sample*sample*64;
        input_meter_draw(&w,now+=40);
        uint32_t color=i<7?0xff00d865:(i<10?0xff0099ff:0xffff2222);
        int x=352+11*i;
        uint32_t edge=i<7?0xff046e37:(i<10?0xff044f82:0xff811516);
        assert(viewed_pixel(x,10)==color && viewed_pixel(x,6)==edge);
        assert(viewed_pixel(x-4,6)==0xff08080a && viewed_pixel(x+4,14)==0xff08080a);
        for (int dy=-4;dy<=4;++dy) for (int dx=-4;dx<=4;++dx) {
            assert(viewed_pixel(x+dx,10+dy)==viewed_pixel(x-dx,10+dy));
            assert(viewed_pixel(x+dx,10+dy)==viewed_pixel(x+dy,10+dx));
        }
        assert(viewed_pixel(x,24)==0xff1a1a20);
        if (i<11) assert(viewed_pixel(x+11,10)==0xff1a1a20);
    }
    memset(&w,0,sizeof w);
    input_meter_draw(&w,now+399);
    assert(viewed_pixel(473,6)==0xff811516);
    input_meter_draw(&w,now+400);
    assert(viewed_pixel(473,6)==0xff111115 && viewed_pixel(462,6)==0xff811516);
    input_meter_draw(&w,now+2800);
    assert(viewed_pixel(352,10)==0xff1a1a20);
    w.peak[1]=CLIP_WARNING;
    input_meter_draw(&w,now+2840);
    assert(viewed_pixel(473,24)==0xffff2222 && viewed_pixel(473,10)==0xff1a1a20);
    /* Detect redundant writes even when they would repaint the same color. */
    club_test_pixels[(271-24)*480+479-473]=0xdeadbeef;
    input_meter_draw(&w,now+2880);
    assert(viewed_pixel(473,24)==0xdeadbeef);
}

static void check_beat_light(void)
{
    /* A TAP resets phase. The panel renders only a state change. */
    press(422,230,10000);
    assert(viewed_pixel(243,17)==0xff39ff14);
    assert(viewed_pixel(243,13)==0xff20810f);
    assert(viewed_pixel(239,13)==0xff08080a);
    for (int dy=-4;dy<=4;++dy) for (int dx=-4;dx<=4;++dx) {
        assert(viewed_pixel(243+dx,17+dy)==viewed_pixel(243-dx,17+dy));
        assert(viewed_pixel(243+dx,17+dy)==viewed_pixel(243+dy,17+dx));
    }
    club_test_pixels[(271-17)*480+479-243]=0xdeadbeef;
    lift(10030);
    assert(viewed_pixel(243,17)==0xdeadbeef);
    lift(10200);
    assert(viewed_pixel(243,17)==0xff282c34);
    assert(viewed_pixel(243,13)==0xff181a1f);
}

static void check_strip_bounds(void)
{
    uint32_t now=18000;
    for (int n=0;n<3;++n) {
        int top=37+79*n,bottom=top+75;
        const int points[][2]={{362,top},{477,top},{362,bottom},{477,bottom},
                               {361,top},{478,bottom},{420,top-1},{420,bottom+1}};
        for (unsigned i=0;i<8;++i) {
            FxControlBus before=fx_engine_controls();
            down(points[i][0],points[i][1],now);
            FxControlBus after=fx_engine_controls();
            bool inside=i<4;
            assert(after.hold_active==(inside && n==0?!before.hold_active:before.hold_active));
            assert((after.requested_fx!=before.requested_fx)==(inside && n==1));
            assert(after.tap_sync_flag-before.tap_sync_flag==(unsigned)(inside && n==2));
            down(points[i][0],points[i][1],now+30);
            FxControlBus sustained=fx_engine_controls();
            assert(sustained.hold_active==after.hold_active && sustained.requested_fx==after.requested_fx &&
                   sustained.tap_sync_flag==after.tap_sync_flag);
            lift(now+60);
            now+=300;
        }
    }
}

static void check_multi_touch(void)
{
    lift(30000);
    FxControlBus before=fx_engine_controls();
    /* Five simultaneous contacts, with the playing finger in the last slot. */
    tick=31000;
    touch=(TS_StateTypeDef){5,{59,59,59,479-80,479-203},{271-150,271-230,271-75,271-14,271-118}};
    poll_touch_and_panel();
    FxControlBus first=fx_engine_controls();
    FxId expected=before.requested_fx<FX_DD7?FX_BLKH:FX_FILT;
    assert(first.requested_fx==expected && first.touch_active && !first.hold_active);
    assert(first.tap_sync_flag==before.tap_sync_flag+1);
    assert(fabsf(first.x_norm-(203-6)/347.0f)<0.001f);
    assert(fabsf(first.y_norm-(243-118)/178.0f)<0.001f);
    /* Reverse the contact order, keep the buttons held, advance the pad. */
    touch=(TS_StateTypeDef){5,{479-214,479-80,59,59,59},{271-125,271-14,271-75,271-230,271-150}};
    tick+=33; poll_touch_and_panel();
    FxControlBus moved=fx_engine_controls();
    assert(moved.requested_fx==expected && moved.touch_active && !moved.hold_active);
    assert(moved.tap_sync_flag==first.tap_sync_flag && moved.x_norm>first.x_norm);
    /* Release only HOLD, then re-press while the original playing finger stays down. */
    touch=(TS_StateTypeDef){2,{479-214,59},{271-125,271-75},{0,TOUCH_EVENT_LIFT_UP}};
    tick+=33; poll_touch_and_panel();
    touch.touchEventId[1]=0; tick+=33; poll_touch_and_panel();
    assert(fx_engine_controls().touch_active && fx_engine_controls().hold_active);
    /* The stationary button must never take over the pad after the playing finger lifts. */
    touch=(TS_StateTypeDef){1,{59},{271-75}}; tick+=33; poll_touch_and_panel();
    assert(!fx_engine_controls().touch_active && fx_engine_controls().hold_active);
    assert(fx_engine_controls().x_norm==moved.x_norm);
    lift(tick+33);
}

int main(int argc,char **argv)
{
    tick=UINT32_MAX-2499;
    fx_engine_init(); auto_tempo_init(); input_meter_init(); assert(filter_panel_init());
    lift(tick+2200);
    assert(viewed_pixel(403,208)==0xff35d8f2 && shape[0]==0);
    if (argc>2) save_image(argv[2]);
    lift(10);
    assert(!strcmp(shape,"DUB DELAY") && !strcmp(bpm,"SEEK 120 BPM"));
    assert(!strcmp(route,"[ BANK B ]"));
    assert(!strcmp(first_field,"SYNC 1/8") && !strcmp(second_field,"FB 53%"));
    press(422,231,100); press(422,231,700);
    assert(!strcmp(bpm,"TAP 100 BPM") && !strcmp(source,"CPU: 0%"));
    filter_panel_midi_byte(0xFA,0);
    for (unsigned i=0;i<=24;++i) filter_panel_midi_byte(0xF8,i*20000);
    assert(!strcmp(bpm,"EXT 125 BPM"));
    InputWindow window={{29000,18900},{(uint64_t)64*16900000,(uint64_t)64*25000000},64};
    down(239,103,800);
    input_meter_draw(&window,tick);
    if (argc>1) save_image(argv[1]);
    unsigned prior=fills;
    input_meter_draw(&window,tick);
    assert(fills==prior);
    lift(820); freeze_bank_test();
    down(418,143,2350);
    assert(!strcmp(route,"[ BANK A ]") && !strcmp(tab_names[0],"TAPE"));
    FxControlBus c=fx_engine_controls();
    assert(c.requested_fx==FX_TAPE && !c.hold_active && !c.touch_active);
    down(418,143,2370);
    assert(fx_engine_controls().requested_fx==FX_TAPE);
    lift(2390);
    fx_engine_set_inline(true);
    c.inline_mode=true;
    fx_engine_publish(c);
    assert(!fx_engine_controls().inline_mode);
    const char *names[]={"TAPE DELAY","DJ FILTER","BEAT ROLL","STEREO VERB",
                         "DUB DELAY","BLACKHOLE","SYNC GATER","DRIVE FILTER"};
    for (int i=0;i<8;++i) {
        if (i==4) press(418,143,2700);
        press(29+58*(i%4),18,2400+i*90);
        assert(!strcmp(shape,names[i]));
    }
    down(190,140,3200);
    touch=(TS_StateTypeDef){2,{461,289},{253,131}}; poll_touch_and_panel();
    assert(!strcmp(tab_names[0],"DD-7") && !strcmp(shape,"DUB DELAY"));
    assert(viewed_pixel(190,140)==0xffff7a00);
    lift(3300);
    press(418,143,3330);
    down(185,20,3400); tick=4200; poll_touch_and_panel(); lift(4250);
    assert(!strcmp(shape,"STEREO VERB") && !strcmp(tab_names[0],"TAPE"));
    const int corners[][4]={{0,36,6,65},{359,36,353,65},
                            {0,271,6,243},{359,271,353,243}};
    for (int i=0;i<4;++i) {
        down(corners[i][0],corners[i][1],4300+30*i);
        assert(viewed_pixel(corners[i][2],corners[i][3])==0xffba9cff);
        lift(4320+30*i);
    }
    press(144,18,4600);
    down(359,240,4660);
    lift(4700);
    press(422,75,4750);
    lift(4800);
    assert(fx_engine_controls().hold_active && !strcmp(first_field,"LOOP 1/64"));
    press(422,75,4850);
    lift(4900);
    assert(!fx_engine_controls().hold_active);
    press(418,143,4950);
    press(185,18,5010);
    down(179,65,5070);
    poll_touch_and_panel();
    assert(!strcmp(second_field,"DRIVE 100%") && !strcmp(first_field,"OPEN"));
    lift(5100);
    for (int slot=0;slot<4;++slot) {
        unsigned now=5200+150*slot;
        press(29+58*slot,18,now);
        press(418,143,now+40);
        assert((int)fx_engine_controls().requested_fx==slot);
        press(418,143,now+80);
        assert((int)fx_engine_controls().requested_fx==slot+4);
    }
    dsp_cpu_avg_pct=60; lift(7000);
    assert(!strcmp(source,"CPU: 60%") && viewed_pixel(265,22)==0xffff7a00);
    dsp_cpu_avg_pct=100; lift(7249); assert(!strcmp(source,"CPU: 60%"));
    lift(7250); assert(!strcmp(source,"CPU: 99%") && viewed_pixel(265,22)==0xffff2a4b);
    check_beat_light();
    check_led_meter();
    check_strip_bounds();
    check_multi_touch();
    /* A 5 ms bank press entirely between redraws must still reach the control bus. */
    FxId previous=fx_engine_controls().requested_fx;
    touch=(TS_StateTypeDef){1,{59},{121}}; tick+=5; club_panel_poll_touch();
    touch.touchDetected=0; tick+=5; club_panel_poll_touch();
    assert(fx_engine_controls().requested_fx!=previous);
    filter_panel_poll();
    down(422,231,tick+1000);
    assert(strncmp(bpm,"TAP ",4)==0);
    tick+=710; poll_touch_and_panel();
    assert(strncmp(bpm,"SEEK ",5)==0);
    lift(tick+10);
    puts("PASS: banks, wet-only, freeze, pad, TAP, MIDI, CPU badge, 12 LED thresholds, stereo isolation and peak hold");
}
