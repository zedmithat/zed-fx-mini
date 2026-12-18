#include "filter_panel.h"
#ifdef CDJ_LINK_MONITOR
#include "cdj_ethernet.h"
DjLink cdj_link;
static char cdj_digits[26],cdj_state[26];
#endif
#include "tempo_sync.h"
#include "club_font.h"
#include "club_touch_report.h"
#include "backlight.h"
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
static bool backlight_low;
void backlight_dim(bool dim)
{
    assert(dim!=backlight_low);
    backlight_low=dim;
}
static uint32_t tick,fg;
static unsigned fills;
static int trace_sign=1;
static TS_StateTypeDef touch;
static bool bus_error, startup_pending, probe_ok;
static unsigned probes;
bool club_touch_probe(void) { ++probes; return probe_ok; }
static uint8_t touch_ids[CLUB_TOUCH_LIMIT]={0,1,2,3,4};
static char source[26],bpm[26],route[26],shape[26],hold[26],tap_value[26];
static int cpu_left;
static char tab_names[6][5];
static const FxId bank_a[]={FX_TAPE,FX_SPIR,FX_ROLL,FX_PLAT,FX_REVR,FX_GATE};
static const FxId bank_b[]={FX_DD7,FX_BLKH,FX_SHIM,FX_COMB,FX_FRZE,FX_DUCK};
static char first_field[26],second_field[26];
void BSP_LCD_SetTextColor(uint32_t color) { fg=color; }
void BSP_LCD_Clear(uint32_t c) { for (int i=0;i<480*272;++i) club_test_pixels[i]=c; }
void BSP_LCD_FillRect(int x,int y,int w,int h)
{
    assert(x>=6 && y>=6 && x+w<=474 && y+h<=266 && w>0 && h>0);
    ++fills;
    for (int j=y;j<y+h;++j) for (int i=x;i<x+w;++i) club_test_pixels[j*480+i]=fg;
}
static uint32_t viewed_pixel(int x,int y)
{
    return club_test_pixels[(271-y)*480+479-x];
}
/* Independent framebuffer checks in logical coordinates, including the gutters. */
static void check_margins(void)
{
    for (int y=0;y<272;++y) for (int x=0;x<480;++x) {
        bool outer=x<6 || x>=474 || y<6 || y>=266;
#ifdef ZED_WIDE_RHYTHM
        static const int gaps[]={67,131,196,261,325,390};
        bool gap=(y>=50 && y<54)||(y>=218 && y<222);
        if (y>=222) for(int i=0;i<6;i++) gap|=x>=gaps[i] && x<gaps[i]+4;
        if (outer || gap) assert(viewed_pixel(x,y)==0xff08080a);
#else
        bool horizontal=y>=50 && y<54;
        bool vertical=y>=54 && x>=390 && x<394;
        bool strip_gap=x>=394 && ((y>=122 && y<126)||(y>=194 && y<198));
        bool tab_gap=y<50 && x>=73 && x<359 && (x-73)%47<4;
        if (outer || horizontal || vertical || strip_gap || tab_gap)
            assert(viewed_pixel(x,y)==0xff08080a);
#endif
    }
}
void club_test_text(int x,int y,const char *s,unsigned scale,uint32_t fg,uint32_t bg)
{
#ifdef ZED_WIDE_RHYTHM
    assert(x>=6 && y>=6 && x+6*scale*strlen(s)<=474 && y+7*scale<=266);
    if (x==21 && y==35) strcpy(source,s);
    if (x==48 && y==19) strcpy(cdj_digits,s);
    if (y==12 && x<48) strcpy(bpm,s);
    if (y==62 && x==15) strcpy(first_field,s);
    if (y==62 && x>=288) strcpy(second_field,s);
    if (y==201 && x>=240) strcpy(shape,s);
#else
#ifdef CDJ_LINK_MONITOR
    if (x==136 && y==84) strcpy(cdj_digits,s);
    if (x==35 && y==94) strcpy(cdj_state,s);
#endif
    assert(x>=6 && y>=6);
    assert(x+(int)(6*scale)*(int)strlen((char *)s)<=474 && y+(int)(7*scale)<=266);
    if (x==6 && y==17) strcpy(bpm,(char *)s);
    if (y==226 && x>=394 && scale==2) strcpy(tap_value,s);
    if (y==32 && x<73 && !strncmp(s,"CPU ",4)) {
        cpu_left=x;
        strcpy(source,s);
        assert(x==6);
    }
    if (y==141 && bg==0xffff7a00) strcpy(route,s[0]=='1'?"A":"B");
    if (y==32 && x<73 && (!strcmp(s,"FRZ") || !strcmp(s,"HOLD"))) {
        assert(x==cpu_left+6*(int)strlen(source)+1);
        assert(x+6*(int)strlen(s)<=73);
        strcpy(hold,s);
    }
    if (y==252 && x>180) strcpy(shape,(char *)s);
    if (y==61 && x==13) strcpy(first_field,s);
    if (y==61 && x>180) strcpy(second_field,s);
    if (y<50 && (!strcmp(s,"L") || !strcmp(s,"R"))) assert(x==359 && y==(*s=='L'?17:32));
#endif
    for (;*s;++s,x+=6*scale) {
        for (unsigned j=0;j<7*scale;++j)
            for (unsigned i=0;i<6*scale;++i) {
                unsigned col=i/scale;
                bool bit=col<5 && (club_glyphs[(unsigned char)*s-32][col] & (1u<<(j/scale)));
                assert(viewed_pixel(x+i,y+j)==(bit?fg:bg));
            }
    }
}
void club_test_tab(int x,int y,const char *s,uint32_t color)
{
    int slot=-1;
    const int count=6;
    for (int i=0;i<count;++i) {
        int left=77+47*i;
        if (x==left+4) slot=i;
    }
    assert(slot>=0 && y==22 && strlen(s)==4);
    strcpy(tab_names[slot],s);
    for (int n=0;n<4;++n) {
        const uint8_t *rows=club_tab_glyph(s[n]);
        assert(s[n]=='-' || rows!=club_tab_glyph('-'));
        for (int j=0;j<12;++j) for (int i=0;i<9;++i)
            assert(viewed_pixel(x+n*9+i,y+j)==((rows[j]&(0x80u>>i))?color:0xff13151a));
    }
}
int BSP_TS_Init(int w,int h) { assert(w==480 && h==272); return TS_OK; }
int BSP_TS_GetState(TS_StateTypeDef *s) { *s=touch; return TS_OK; }
bool club_read_touch_report(uint8_t report[CLUB_REPORT_BYTES])
{
    if (bus_error) return false;
    memset(report,0xff,CLUB_REPORT_BYTES);
    if (startup_pending) return true;
    report[0]=(uint8_t)touch.touchDetected;
    for (int i=0;i<touch.touchDetected && i<CLUB_TOUCH_LIMIT;++i) {
        uint8_t *p=&report[1+6*i];
        p[0]=(uint8_t)((touch.touchEventId[i]<<6)|(touch.touchY[i]>>8));
        p[1]=(uint8_t)touch.touchY[i];
        p[2]=(uint8_t)((touch_ids[i]<<4)|(touch.touchX[i]>>8));
        p[3]=(uint8_t)touch.touchX[i];
    }
    return true;
}
uint32_t HAL_GetTick(void) { return tick; }
bool club_test_snapshot(int16_t pcm[32])
{
    for (unsigned i=0;i<32;++i)
        pcm[i]=(int16_t)(trace_sign*(6500*sin(0.44*i)+4000*sin(1.5*i)));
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
#ifndef ZED_WIDE_RHYTHM
static void freeze_bank_test(void)
{
    int16_t input[BLOCK_WORDS],output[BLOCK_WORDS];
    static int16_t reference[45][BLOCK_WORDS];
    InputWindow meter={0};
    press(40,58,825);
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
    /* Browsing in either direction must preserve every frozen PCM sample. */
    for (int i=0;i<45;++i) {
        if (i==5 || i==35) press(420,150,900+30*i);
        else lift(900+30*i);
        bool browsing=i>=5 && i<35;
        assert(route[0]==(browsing?'A':'B'));
        FxControlBus b=fx_series_controls().bank[FX_BANK_B];
        assert(b.requested_fx==FX_DD7 && b.hold_active);
        assert(viewed_pixel(102,49)==(browsing?0xff5f461e:0xffff7a00));
        fx_engine_process_metered(input,output,&meter);
        assert(!memcmp(output,reference[i],sizeof output));
    }
    assert(!strcmp(hold,"FRZ") && !strcmp(shape,"DUB DELAY"));
    assert(viewed_pixel(439,95)==0xffff2a2a && viewed_pixel(389,120)==0xffff2a2a);
    assert(!strcmp(tab_names[0],"DD-7") && !strcmp(tab_names[4],"FRZE"));
}
#endif
static void save_image(const char *filename)
{
    if (shape[0]) check_margins();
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
        int x=370+9*i;
        assert(viewed_pixel(x,20)==0xff1a1a20 && viewed_pixel(x,16)==0xff111115);
    }
    const int db[]={-24,-20,-16,-12,-9,-6,-3,0,3,6,10};
    for (int i=0;i<12;++i) {
        unsigned sample=i==11?CLIP_WARNING:(unsigned)ceil(32768*pow(10,(db[i]-12)/20.0));
        w.peak[0]=sample;
        w.frames=64;
        w.energy[0]=(uint64_t)sample*sample*64;
        input_meter_draw(&w,now+=40);
        uint32_t color=i<7?0xff00d865:(i<10?0xff0099ff:0xffff2222);
        int x=370+9*i;
        uint32_t edge=i<7?0xff046e37:(i<10?0xff044f82:0xff811516);
        assert(viewed_pixel(x,20)==color && viewed_pixel(x,16)==edge);
        assert(viewed_pixel(x-4,16)==0xff08080a && viewed_pixel(x+4,24)==0xff08080a);
        for (int dy=-4;dy<=4;++dy) for (int dx=-4;dx<=4;++dx) {
            assert(viewed_pixel(x+dx,20+dy)==viewed_pixel(x-dx,20+dy));
            assert(viewed_pixel(x+dx,20+dy)==viewed_pixel(x+dy,20+dx));
        }
        assert(viewed_pixel(x,35)==0xff1a1a20);
        if (i<11) assert(viewed_pixel(x+9,20)==0xff1a1a20);
    }
    memset(&w,0,sizeof w);
    input_meter_draw(&w,now+399);
    assert(viewed_pixel(469,16)==0xff811516);
    input_meter_draw(&w,now+400);
    assert(viewed_pixel(469,16)==0xff111115 && viewed_pixel(460,16)==0xff811516);
    input_meter_draw(&w,now+2800);
    assert(viewed_pixel(370,20)==0xff1a1a20);
    w.peak[1]=CLIP_WARNING;
    input_meter_draw(&w,now+2840);
    assert(viewed_pixel(469,35)==0xffff2222 && viewed_pixel(469,20)==0xff1a1a20);
    /* Detect redundant writes even when they would repaint the same color. */
    club_test_pixels[(271-35)*480+479-469]=0xdeadbeef;
    input_meter_draw(&w,now+2880);
    assert(viewed_pixel(469,35)==0xdeadbeef);
}

#ifdef ZED_WIDE_RHYTHM
#include "wide_rhythm_checks.h"
#else
static void check_beat_light(void)
{
    /* A TAP resets phase. The panel renders only a state change. */
    press(422,230,10000);
    assert(viewed_pixel(413,213)==0xffffb342);
    for (int dy=-4;dy<=4;++dy) for (int dx=-4;dx<=4;++dx) {
        if (dy<4) assert(viewed_pixel(14+dx,28+dy)==0xff08080a);
        assert(viewed_pixel(413+dx,213+dy)==viewed_pixel(413-dx,213+dy));
        assert(viewed_pixel(413+dx,213+dy)==viewed_pixel(413+dy,213+dx));
    }
    club_test_pixels[(271-213)*480+479-413]=0xdeadbeef;
    lift(10030);
    assert(viewed_pixel(413,213)==0xdeadbeef);
    lift(10200);
    assert(viewed_pixel(413,213)==0xff644327);
    assert(viewed_pixel(14,28)==0xff08080a);
}

static void check_strip_bounds(void)
{
    uint32_t now=18000;
    for (int n=0;n<3;++n) {
        int top=54+72*n,bottom=top+67;
        const int points[][2]={{394,top},{473,top},{394,bottom},{473,bottom},
                               {393,top},{474,bottom},{420,top-1},{420,bottom+1}};
        for (unsigned i=0;i<8;++i) {
            FxControlBus before=fx_engine_controls();
            char page=route[0];
            down(points[i][0],points[i][1],now);
            FxControlBus after=fx_engine_controls();
            bool inside=i<4;
            assert(after.hold_active==(inside && n==0?!before.hold_active:before.hold_active));
            assert(after.requested_fx==(i<2 && n==1?(page=='B'?FX_REVR:FX_FRZE):before.requested_fx));
            assert((route[0]!=page)==(i<2 && n==1));
            page=route[0];
            assert(after.tap_sync_flag-before.tap_sync_flag==(unsigned)(inside && n==2));
            down(points[i][0],points[i][1],now+30);
            FxControlBus sustained=fx_engine_controls();
            assert(route[0]==page);
            assert(sustained.hold_active==after.hold_active && sustained.requested_fx==after.requested_fx &&
                   sustained.tap_sync_flag==after.tap_sync_flag);
            lift(now+60);
            now+=300;
        }
    }
}

static void check_top_bounds(void)
{
    unsigned now=26000;
    const FxId *bank=route[0]=='A'?bank_a:bank_b;
    press(72,49,now);
    assert(strncmp(bpm,"SEEK ",5)==0);
    press(0,0,now+=50);
    assert(strncmp(bpm,"SEEK ",5)==0);
    press(6,6,now+=50);
    assert(strncmp(bpm,"SEEK ",5)!=0);
    for (int i=0;i<6;++i) {
        press(77+47*i,6,now+=100);
        assert(fx_engine_controls().requested_fx==bank[i]);
    }
    press(355,49,now+=100);
    assert((int)fx_engine_controls().requested_fx==bank[5]);
    for (int i=4;i>=0;--i) {
        press(119+47*i,49,now+=100);
        assert(fx_engine_controls().requested_fx==bank[i]);
    }
    press(354,49,now+=100);
    assert((int)fx_engine_controls().requested_fx==bank[5]);
    /* The first pad row must not trigger the tab above it. */
    down(120,54,now+=100);
    assert(fx_engine_controls().requested_fx==bank[5] && fx_engine_controls().touch_active);
    assert(fx_engine_controls().y_norm==1.0f);
    for (int y=74;y<=246;++y) {
        down(120,y,++now);
        assert(fabsf(fx_engine_controls().y_norm-(246-y)/172.0f)<.00001f);
    }
    down(120,271,++now);
    assert(fx_engine_controls().y_norm==0.0f);
    lift(++now);
    down(379,100,now+100);
    assert(fx_engine_controls().touch_active && !fx_engine_controls().hold_active);
    lift(now+130);
}

static void check_inactive_zones(void)
{
    const int gaps[][2]={{5,24},{6,5},{6,50},{98,5},{98,50},{354,53},
        {5,100},{390,80},{393,159},{26,266},{403,53},{474,80},{474,159},
        {474,160},{474,230},{472,266},{403,123},{410,196},{470,20}};
    FxSeriesControl before=fx_series_controls();
    char source_before[26]; strcpy(source_before,bpm);
    char label[5]; strcpy(label,tab_names[0]);
    const unsigned count=sizeof gaps/sizeof *gaps;
    for (unsigned i=0;i<count+7*4;++i) {
        if (i<count) down(gaps[i][0],gaps[i][1],tick+2);
        else down(73+(int)((i-count)/4)*47+(i-count)%4,24,tick+2);
        FxSeriesControl current=fx_series_controls();
        assert(current.focus==before.focus && !strcmp(source_before,bpm) && !strcmp(label,tab_names[0]));
        for (unsigned b=0;b<2;++b) {
            assert(current.enabled[b]==before.enabled[b]);
            assert(!current.bank[b].touch_active);
            assert(current.bank[b].hold_active==before.bank[b].hold_active);
            assert(current.bank[b].tap_sync_flag==before.bank[b].tap_sync_flag);
            assert(current.bank[b].requested_fx==before.bank[b].requested_fx);
        }
        lift(tick+2);
    }
    check_margins();
}

static void check_multi_touch(void)
{
    lift(30000);
    FxControlBus before=fx_engine_controls();
    /* Five simultaneous contacts, with the playing finger in the last slot. */
    tick=31000;
    touch=(TS_StateTypeDef){5,{59,59,59,479-145,479-203},{271-150,271-230,271-75,271-14,271-118}};
    poll_touch_and_panel();
    FxControlBus first=fx_engine_controls();
    FxId expected=before.requested_fx==FX_GATE?FX_BLKH:FX_SPIR;
    assert(first.requested_fx==expected && first.touch_active && !first.hold_active);
    assert(first.tap_sync_flag==before.tap_sync_flag+1);
    assert(fabsf(first.x_norm-(203-12)/371.0f)<0.001f);
    assert(fabsf(first.y_norm-(246-118)/172.0f)<0.001f);
    /* Reverse the contact order, keep the buttons held, advance the pad. */
    for (int i=0;i<5;++i) touch_ids[i]=(uint8_t)(4-i);
    touch=(TS_StateTypeDef){5,{479-214,479-145,59,59,59},{271-125,271-14,271-75,271-230,271-150}};
    tick+=33; poll_touch_and_panel();
    FxControlBus moved=fx_engine_controls();
    assert(moved.requested_fx==expected && moved.touch_active && !moved.hold_active);
    assert(moved.tap_sync_flag==first.tap_sync_flag && moved.x_norm>first.x_norm);
    /* Release only HOLD, then re-press while the original playing finger stays down. */
    touch_ids[1]=2;
    touch=(TS_StateTypeDef){2,{479-214,59},{271-125,271-75},{0,TOUCH_EVENT_LIFT_UP}};
    tick+=33; poll_touch_and_panel();
    touch.touchEventId[1]=0; tick+=33; poll_touch_and_panel();
    assert(fx_engine_controls().touch_active && fx_engine_controls().hold_active);
    /* The stationary button must never take over the pad after the playing finger lifts. */
    touch_ids[0]=2;
    touch=(TS_StateTypeDef){1,{59},{271-75}}; tick+=33; poll_touch_and_panel();
    assert(!fx_engine_controls().touch_active && fx_engine_controls().hold_active);
    assert(fx_engine_controls().x_norm==moved.x_norm);
    lift(tick+33);
    for (int i=0;i<5;++i) touch_ids[i]=(uint8_t)i;
}

static void check_pad_capture(void)
{
    /* Starting on DD-7 also exercises the SYNC/FREE field and clock toggle. */
    if (route[0]=='A') press(420,150,tick+100);
    press(119,20,tick+100);
    if (fx_engine_controls().hold_active) press(420,75,tick+100);
    down(210,135,tick+100);
    FxControlBus initial=fx_engine_controls();
    char clock[26]; strcpy(clock,bpm);
    const int path[][2]={{10,10},{102,20},{160,20},{218,20},{276,20},{334,20},
                         {479,0},{420,75},{420,150},{420,230},{40,58},{0,271},{210,135}};
    for (unsigned i=0;i<sizeof path/sizeof path[0];++i) {
        int x=path[i][0],y=path[i][1];
        down(x,y,tick+300);
        FxControlBus c=fx_engine_controls();
        assert(c.touch_active && !c.hold_active && c.requested_fx==FX_DD7);
        assert(c.tap_sync_flag==initial.tap_sync_flag && !strcmp(clock,bpm));
        assert(c.free_time==initial.free_time);
        if (x>=390) assert(c.x_norm==1.0f);
        if (y<54) assert(c.y_norm==1.0f);
    }
    /* A second finger can still press HOLD while the first is over BANK. */
    touch_ids[0]=3; touch_ids[1]=0;
    touch=(TS_StateTypeDef){2,{59,59},{271-75,271-150}};
    tick+=5; poll_touch_and_panel();
    assert(fx_engine_controls().hold_active && fx_engine_controls().touch_active);
    assert(fx_engine_controls().requested_fx==FX_DD7);
    lift(tick+10);
    touch_ids[0]=0; touch_ids[1]=1;
    /* Browse with the second finger while the first plays a latched delay. */
    down(210,135,tick+30);
    FxControlBus playing=fx_engine_controls();
    touch=(TS_StateTypeDef){2,{479-210,59},{271-135,271-150}};
    tick+=5; poll_touch_and_panel();
    FxControlBus browsing=fx_series_controls().bank[FX_BANK_B];
    assert(route[0]=='A' && browsing.requested_fx==FX_DD7 && browsing.hold_active);
    assert(!browsing.touch_active && browsing.x_norm==playing.x_norm && browsing.y_norm==playing.y_norm);
    down(270,120,tick+15);
    assert(fx_engine_controls().x_norm>playing.x_norm && fx_engine_controls().y_norm>playing.y_norm);
    lift(tick+20);
    press(420,150,tick+50);
    assert(route[0]=='B' && fx_engine_controls().hold_active);
    press(145,20,tick+50);
    assert(fx_engine_controls().requested_fx==FX_BLKH && !fx_engine_controls().hold_active);
}

static uint32_t clean_plot[2][182][382];

static void check_plot(int trace,int cx,int cy,bool latched)
{
    for (int y=69;y<=250;++y) for (int x=7;x<=388;++x) {
        uint32_t expected=clean_plot[trace][y-69][x-7];
        int d=(x-cx)*(x-cx)+(y-cy)*(y-cy);
        if (cx>=0 && (x==cx || y==cy || d<=16))
            expected=latched?0xffff2a2a:0xff00d0ff;
        if (cx>=0 && d<=4) expected=latched?0xffffd0c9:0xffc0faff;
        assert(viewed_pixel(x,y)==expected);
    }
}

static void check_cursor(void)
{
    InputWindow silence={0};
    /* Capture two real renderer backgrounds without a cursor. */
    for (int t=0;t<2;++t) {
        trace_sign=t?-1:1;
        tick+=40;
        input_meter_draw(&silence,tick);
        for (int y=69;y<=250;++y) for (int x=7;x<=388;++x)
            clean_plot[t][y-69][x-7]=viewed_pixel(x,y);
    }
    assert(memcmp(clean_plot[0],clean_plot[1],sizeof clean_plot[0]));
    const int path[][2]={{12,74},{383,74},{383,246},{12,246},{200,160},
                         {200,161},{201,161},{203,163},{209,160},{300,104}};
    int trace=1;
    for (int i=0;i<100;++i) {
        int x=i<10?path[i][0]:12+(i*137)%372;
        int y=i<10?path[i][1]:74+(i*97)%173;
        down(x,y,tick+5);
        check_plot(trace,x,y,false);
        trace^=1;
        trace_sign=trace?-1:1;
        tick+=40;
        input_meter_draw(&silence,tick);
        check_plot(trace,x,y,false);
        assert(viewed_pixel(6,y)==0xff282c34 && viewed_pixel(389,y)==0xff282c34);
        assert(viewed_pixel(x,54)==0xff282c34 && viewed_pixel(x,265)==0xff282c34);
    }
    lift(tick+5);
    check_plot(trace,-1,-1,false);
    down(200,160,tick+5);
    touch=(TS_StateTypeDef){2,{279,59},{111,196}};
    tick+=5; poll_touch_and_panel();
    check_plot(trace,200,160,true);
    lift(tick+5);
    check_plot(trace,200,160,true);
    press(420,75,tick+5);
    check_plot(trace,-1,-1,false);
}

static void check_backlight(void)
{
#ifdef BACKLIGHT_PREVIEW
    const uint32_t first=10000u;
#else
    const uint32_t first=300000u;
#endif
    /* Both slots are running. Leave one on, then turn the last one off. */
    lift(tick+900000u);
    assert(!backlight_low);
    press(338,20,tick+50);
    lift(tick+900000u);
    assert(!backlight_low && fx_series_controls().enabled[0]);
    press(420,150,tick+50);
    press(338,20,tick+50);
    assert(!fx_series_controls().enabled[0] && !fx_series_controls().enabled[1]);
    uint32_t start=UINT32_MAX-first/2;
    down(2,2,start);
    lift(start+1);
    lift(start+first-1);
    assert(!backlight_low);
    lift(start+first);
    assert(backlight_low);
    lift(tick+900000u);
    assert(backlight_low && viewed_pixel(394,54)!=0xff020406);
    check_margins();
    /* A multi-touch wake, an I2C gap and a drag consume one gesture. */
    FxSeriesControl before=fx_series_controls();
    touch=(TS_StateTypeDef){2,{59,141},{41,251}};
    tick+=5;
    poll_touch_and_panel();
    assert(!backlight_low);
    bus_error=true;
    down(420,150,tick+80);
    bus_error=false;
    down(420,150,tick+5);
    down(420,180,tick+5);
    down(420,230,tick+900);
    down(338,20,tick+5);
    down(180,142,tick+5);
    lift(tick+5);
    FxSeriesControl after=fx_series_controls();
    assert(before.focus==after.focus && !after.enabled[0] && !after.enabled[1]);
    assert(before.bank[0].tap_sync_flag==after.bank[0].tap_sync_flag);
    assert(before.bank[0].x_norm==after.bank[0].x_norm && !strcmp(tab_names[5],"DUCK"));
    press(338,20,tick+50);
    assert(fx_series_controls().enabled[0]);
    press(338,20,tick+50);
    start=tick-20;
    lift(start+299999u);
    assert(!backlight_low);
    lift(start+300000u);
    assert(backlight_low);
    InputWindow w={.frames=64,.energy={0,64u*200*200}};
    input_meter_draw(&w,tick);
    assert(!backlight_low);
    for (int i=0;i<4;++i) {
        tick+=299999;
        input_meter_draw(&w,tick);
        filter_panel_poll();
        assert(!backlight_low);
    }
    w.energy[1]=64u*40*40;
    input_meter_draw(&w,tick+100);
    lift(tick+300000u);
    assert(backlight_low);
    input_meter_fault(5);
    assert(!backlight_low);
    printf("PASS: backlight %u/300000 ms, rollover, wake capture, music and fault priority\n",
           (unsigned)first);
}

int main(int argc,char **argv)
{
    tick=UINT32_MAX-2499;
    fx_engine_init(); auto_tempo_init(); input_meter_init(); assert(filter_panel_init());
    lift(tick+2200);
    assert(viewed_pixel(403,208)==0xff35d8f2 && shape[0]==0);
    if (argc>2) save_image(argv[2]);
    startup_pending=true;
    lift(10);
    club_panel_poll_touch();
    assert(probes==1);
    /* Only the touch poll observes the simulated probe interval. */
    uint32_t resume=tick;
    tick+=999; club_panel_poll_touch();
    assert(probes==1);
    probe_ok=true;
    ++tick; club_panel_poll_touch();
    tick=resume;
    assert(probes==2 && !fx_engine_controls().touch_active);
    startup_pending=false;
    lift(10);
    assert(!fx_series_controls().enabled[0] && !fx_series_controls().enabled[1]);
    down(199,160,14);
    assert(!fx_series_controls().enabled[1] && !fx_engine_controls().touch_active);
    lift(20);
    press(420,75,25);
    assert(!fx_engine_controls().hold_active && !fx_series_controls().enabled[1]);
    press(102,20,35);
    assert(fx_series_controls().enabled[1]);
    assert(!strcmp(shape,"DUB DELAY") && !strcmp(bpm,"SEEK BPM") && !strcmp(tap_value,"120"));
    assert(!strcmp(route,"B") && viewed_pixel(439,137)==0xffff7a00);
    assert(viewed_pixel(405,95)==0xffa8aeb9);
    assert(!strcmp(first_field,"SYNC 1/8") && !strcmp(second_field,"FB 53%"));
    press(422,231,100);
    assert(!strcmp(source,"CPU 0%"));
    /* The preview uses a two-digit fixture after one full badge interval. */
    dsp_cpu_avg_pct=28;
    press(422,231,700);
    assert(!strcmp(bpm,"TAP SYNC") && !strcmp(tap_value,"100"));
    filter_panel_midi_byte(0xFA,0);
    for (unsigned i=0;i<=24;++i) filter_panel_midi_byte(0xF8,i*20000);
    assert(!strcmp(bpm,"EXT SYNC") && !strcmp(tap_value,"125"));
    InputWindow window={{29000,18900},{(uint64_t)64*16900000,(uint64_t)64*25000000},64};
    down(266,103,800);
    assert(!strcmp(source,"CPU 28%"));
    input_meter_draw(&window,tick);
    if (argc>1) save_image(argv[1]);
    unsigned prior=fills;
    input_meter_draw(&window,tick);
    assert(fills==prior);
    lift(820); freeze_bank_test();
    down(418,143,2350);
    assert(!strcmp(route,"A") && !strcmp(tab_names[0],"TAPE"));
    assert(viewed_pixel(405,137)==0xffff7a00 && viewed_pixel(405,95)==0xffa8aeb9);
    FxControlBus c=fx_engine_controls();
    assert(c.requested_fx==FX_TAPE && !c.hold_active && !c.touch_active);
    assert(fx_series_controls().bank[1].hold_active);
    down(418,143,2370);
    assert(fx_engine_controls().requested_fx==FX_TAPE && route[0]=='A');
    lift(2390);
    fx_engine_set_inline(true);
    c.inline_mode=true;
    fx_engine_publish(c);
    assert(!fx_engine_controls().inline_mode);
    const char *names[]={"TAPE DELAY","SPIRAL DLY","BEAT ROLL","STEREO VERB","REVERSE DLY",
                         "DUB DELAY","BLACKHOLE","SHIMMER","COMB RESON","GRAN FREEZE"};
    for (int i=0;i<10;++i) {
        if (i==5) press(418,143,2760);
        press(98+47*(i%5),18,2400+i*80);
        assert(!strcmp(shape,names[i]));
        assert(!fx_engine_controls().hold_active);
    }
    down(190,140,3200);
    touch=(TS_StateTypeDef){2,{289,381},{131,253}}; poll_touch_and_panel();
    assert(!strcmp(tab_names[0],"DD-7") && !strcmp(shape,"DUB DELAY"));
    assert(viewed_pixel(190,140)==0xffc0faff);
    lift(3300);
    press(418,143,3330);
    down(242,20,3400); tick=4200; poll_touch_and_panel(); lift(4250);
    assert(!strcmp(shape,"STEREO VERB") && !strcmp(tab_names[0],"TAPE"));
    const int corners[][4]={{6,54,12,74},{389,54,383,74},
                            {6,265,12,246},{389,265,383,246}};
    for (int i=0;i<4;++i) {
        down(corners[i][0],corners[i][1],4300+30*i);
        assert(viewed_pixel(corners[i][2],corners[i][3])==0xffc0faff);
        lift(4320+30*i);
    }
    press(193,18,4600);
    down(389,240,4660);
    lift(4700);
    press(422,75,4750);
    lift(4800);
    assert(fx_engine_controls().hold_active && !strcmp(first_field,"LOOP 1/64") && !strcmp(hold,"HOLD"));
    press(422,75,4850);
    lift(4900);
    assert(!fx_engine_controls().hold_active);
    press(418,143,4950);
    press(242,18,5010);
    down(383,65,5070);
    poll_touch_and_panel();
    assert(!strcmp(second_field,"RES 93%") && !strcmp(first_field,"FREQ 650 Hz"));
    lift(5100);
    for (int slot=0;slot<5;++slot) {
        unsigned now=5200+250*slot;
        press(98+47*slot,18,now);
        press(418,143,now+40);
        assert(route[0]=='A' && fx_series_controls().bank[1].requested_fx==bank_b[slot]);
        press(98+47*slot,18,now+80);
        assert(fx_engine_controls().requested_fx==bank_a[slot]);
        press(418,143,now+120);
        assert(route[0]=='B' && fx_series_controls().bank[0].requested_fx==bank_a[slot]);
        assert(fx_series_controls().enabled[0] && fx_series_controls().enabled[1]);
        press(98+47*slot,18,now+160);
        assert(fx_series_controls().enabled[0] && !fx_series_controls().enabled[1]);
        press(98+47*slot,18,now+200);
        assert(fx_series_controls().enabled[1]);
        assert(fx_engine_controls().requested_fx==bank_b[slot]);
    }
    dsp_cpu_avg_pct=60; lift(7000);
    assert(!strcmp(source,"CPU 60%") && viewed_pixel(7,32)==0xffff7a00);
    dsp_cpu_avg_pct=100; lift(7249); assert(!strcmp(source,"CPU 60%"));
    lift(7250); assert(!strcmp(source,"CPU 99%") && viewed_pixel(7,32)==0xffff2a4b);
    check_beat_light();
    check_led_meter();
    check_strip_bounds();
    press(420,180,tick+100);
    press(420,180,tick+100);
    check_top_bounds();
    check_inactive_zones();
    check_multi_touch();
    check_pad_capture();
    /* The fifth button uses the high bit of the contact mask. */
    press(290,20,tick+100);
    assert(!strcmp(shape,"GRAN FREEZE") && !strcmp(tab_names[4],"FRZE"));
    down(383,74,tick+50);
    assert(!strcmp(first_field,"2.00x") && !strcmp(second_field,"LPF 10000 Hz"));
    lift(tick+20);
    press(420,150,tick+50);
    assert(!strcmp(tab_names[4],"REVR"));
    press(290,20,tick+50);
    assert(!strcmp(shape,"REVERSE DLY") && !strcmp(tab_names[4],"REVR"));
    down(383,74,tick+50);
    assert(!strcmp(first_field,"SYNC 1/2") && !strcmp(second_field,"FB 85%"));
    if (argc>3) save_image(argv[3]);
    lift(tick+20);
    /* A 5 ms bank press between redraws changes the page only. */
    FxId previous=fx_engine_controls().requested_fx;
    touch=(TS_StateTypeDef){1,{59},{121}}; tick+=5; club_panel_poll_touch();
    touch.touchDetected=0; tick+=5; club_panel_poll_touch();
    assert(fx_series_controls().bank[0].requested_fx==previous && fx_engine_controls().requested_fx==FX_FRZE);
    filter_panel_poll();
    assert(route[0]=='B' && !strcmp(shape,"GRAN FREEZE"));
    down(422,231,tick+1000);
    assert(strncmp(bpm,"TAP ",4)==0);
    tick+=710; poll_touch_and_panel();
    assert(strncmp(bpm,"SEEK ",5)==0);
    lift(tick+10);
    check_cursor();
    FxSeriesControl before=fx_series_controls();
    press(420,180,tick+100);
    const char *new_names[]={"FSHF","TERA","SPRG","CRYS","PONG","MPTC"};
    for (int i=0;i<6;++i) {
        assert(!strcmp(tab_names[i],new_names[i]));
        press(i==5?354:77+i*47,16,tick+50);
        FxSeriesControl p=fx_series_controls();
        assert(p.bank[1].requested_fx==FX_FSHF+i && p.enabled[1]);
        assert(p.bank[0].requested_fx==before.bank[0].requested_fx && p.enabled[0]==before.enabled[0]);
    }
    press(420,150,tick+50);
    press(420,180,tick+50);
    press(420,180,tick+50);
    press(350,16,tick+50);
    down(260,147,tick+50);
    FxSeriesControl pair=fx_series_controls();
    assert(pair.enabled[0] && pair.enabled[1]);
    assert(pair.bank[0].requested_fx==FX_MPTC && pair.bank[1].requested_fx==FX_MPTC);
    assert(pair.bank[0].touch_active && !pair.bank[1].touch_active);
    lift(tick+100);
    dsp_cpu_avg_pct=28;
    press(136,20,tick+300);
    down(260,147,tick+100);
    assert(!strcmp(shape,"TERA ECHO"));
    if (argc>4) save_image(argv[4]);
    lift(tick+100);
    /* Browse without selecting. Both slots still play Page C effects. */
    press(420,180,tick+50);
    assert(!strcmp(tab_names[0],"PLUK"));
    press(420,180,tick+50);
    assert(!strcmp(tab_names[0],"TAPE"));
    press(420,150,tick+50);
    assert(!strcmp(tab_names[0],"FSHF"));
    press(420,180,tick+50);
    press(420,180,tick+50);
    press(420,180,tick+50);
    for (int i=0;i<4;++i) {
        press(420,150,tick+50);
        assert(!strcmp(tab_names[0],i%2?"DD-7":"TAPE"));
        pair=fx_series_controls();
        assert(pair.enabled[0] && pair.enabled[1]);
        assert(pair.bank[0].requested_fx==FX_TERA && pair.bank[1].requested_fx==FX_MPTC);
    }
    /* A lost release must not strand a capture. One bad scan is harmless. */
    down(220,142,tick+100);
    assert(fx_engine_controls().touch_active);
    bus_error=true;
    tick+=5; club_panel_poll_touch();
    assert(fx_engine_controls().touch_active);
    bus_error=false;
    touch.touchDetected=15;
    tick+=40; club_panel_poll_touch();
    assert(fx_engine_controls().touch_active);
    startup_pending=true;
    tick+=10; club_panel_poll_touch();
    assert(probes==2);
    startup_pending=false;
    assert(!fx_engine_controls().touch_active);
    /* Do not replay a held button after the bus recovers. */
    down(420,75,tick+5);
    assert(!fx_engine_controls().hold_active);
    lift(tick+5);
    down(420,75,tick+5);
    assert(fx_engine_controls().hold_active);
    bus_error=true;
    tick+=5; club_panel_poll_touch();
    tick+=55; club_panel_poll_touch();
    bus_error=false;
    tick+=5; club_panel_poll_touch();
    assert(fx_engine_controls().hold_active);
    lift(tick+5);
    press(420,75,tick+10);
    assert(!fx_engine_controls().hold_active);
    /* A page change and a held tab must not trigger the new occupant. */
    FxId before_page=fx_engine_controls().requested_fx;
    assert(before_page==FX_MPTC && fx_series_controls().enabled[1]);
    touch_ids[0]=0; touch_ids[1]=1;
    touch=(TS_StateTypeDef){2,{59,140},{91,251}};
    tick+=5; club_panel_poll_touch();
    assert(fx_engine_controls().requested_fx==before_page && fx_series_controls().enabled[1]);
    touch_ids[0]=1;
    touch=(TS_StateTypeDef){1,{140},{251}};
    tick+=5; club_panel_poll_touch();
    assert(fx_engine_controls().requested_fx==before_page && fx_series_controls().enabled[1]);
    lift(tick+10);
    int16_t in_pcm[BLOCK_WORDS]={0},out_pcm[BLOCK_WORDS];
    fx_engine_process_block(in_pcm,out_pcm,BLOCK_FRAMES);
    unsigned start_phase=tempo_phase_revision();
    press(425,230,tick+2000);
    fx_engine_process_block(in_pcm,out_pcm,BLOCK_FRAMES);
    assert(tempo_phase_revision()==start_phase+1);
    press(425,230,tick+50);
    fx_engine_process_block(in_pcm,out_pcm,BLOCK_FRAMES);
    assert(tempo_phase_revision()==start_phase+1);
    /* The page collision left slot 2 browsing C. Reach D without changing sound. */
    assert(!strcmp(tab_names[0],"FSHF"));
    press(420,180,tick+100);
    assert(fx_engine_controls().requested_fx==FX_MPTC);
    const char *page_d[]={"PLUK","PHAS","RESO","CHOR","RING","VORT"};
    for(int i=0;i<6;++i) {
        assert(!strcmp(tab_names[i],page_d[i]));
        press(77+47*i,6,tick+50);
        assert(fx_engine_controls().requested_fx==FX_PLUK+i && fx_series_controls().enabled[1]);
        press(119+47*i,49,tick+50);
        assert(!fx_series_controls().enabled[1]);
    }
    press(338,20,tick+50);
    assert(fx_engine_controls().requested_fx==FX_VORT && fx_series_controls().enabled[1]);
    if(argc>5)save_image(argv[5]);
    press(420,150,tick+50);
    assert(!strcmp(tab_names[5],"GATE"));
    press(354,49,tick+50);
    assert(fx_engine_controls().requested_fx==FX_GATE && fx_series_controls().enabled[0]);
    press(420,180,tick+50);
    assert(!strcmp(tab_names[5],"DUCK"));
    press(354,49,tick+50);
    assert(fx_engine_controls().requested_fx==FX_DUCK && fx_series_controls().enabled[0]);
    press(420,150,tick+50);
    assert(!strcmp(tab_names[5],"VORT") && fx_engine_controls().requested_fx==FX_VORT);
    check_margins();
    puts("PASS: 6 px safe area, 4 px gutters and inactive touch zones");
    puts("PASS: 24 tabs, sixth-column toggles, independent D/B recall");
#ifdef CDJ_LINK_MONITOR
    const float prior_bpm=fx_engine_controls().global_bpm;
    dj_link_update(&cdj_link,false,tick);
    filter_panel_poll();
    assert(!strcmp(cdj_state,"NO CABLE") && !strcmp(cdj_digits," --.--"));
    dj_link_update(&cdj_link,true,tick);
    filter_panel_poll();
    assert(!strcmp(cdj_state,"WAIT CDJ"));
    cdj_link=(DjLink){.status=DJ_LIVE,.player=1,.beat=1,.bpm100=12825,
                      .last_beat_ms=tick,.last_seen_ms=tick};
    filter_panel_poll();
    assert(!strcmp(cdj_digits,"128.25") && !strcmp(cdj_state,"BEAT LIVE"));
    assert(viewed_pixel(246,81)==0xffff7a00);
    check_margins();
    if(argc>6)save_image(argv[6]);
    tick+=120; filter_panel_poll();
    assert(viewed_pixel(246,81)==0xff08080a);
    cdj_link.last_beat_ms=tick;
    cdj_link.beat=2;
    filter_panel_poll();
    assert(viewed_pixel(276,81)==0xff00d1ff);
    down(180,91,tick+5);
    assert(viewed_pixel(246,91)==0xff00d0ff);
    lift(tick+10);
    assert(viewed_pixel(276,81)==0xff00d1ff);
    tick+=1600; dj_link_update(&cdj_link,true,tick); filter_panel_poll();
    assert(!strcmp(cdj_state,"WAIT BEAT") && !strcmp(cdj_digits," --.--"));
    assert(fx_engine_controls().global_bpm==prior_bpm);
    puts("PASS: network monitor, pulse, cursor restore, timeouts, local tempo isolation");
#ifdef CDJ_LINK_SYNC
    /* The monitor just expired. Select LINK, then receive a real packet shape
       before any LCD work. Both slots must see the same event on the next block. */
    press(36,19,tick+50);
    assert(!strcmp(bpm,"LINK WAIT"));
    cdj_link=(DjLink){0};
    dj_link_update(&cdj_link,true,tick);
    uint8_t beat[138]={0};
    beat[12]=8; beat[14]=0x45; beat[17]=124; beat[23]=17;
    beat[36]=0xc3; beat[37]=0x51; beat[39]=104;
    memcpy(beat+42,"Qspt1WmJOL",10);
    beat[52]=0x28; beat[42+0x21]=2; beat[42+0x55]=0x11;
    beat[42+0x5a]=0x32; beat[42+0x5c]=3;
    assert(dj_link_receive(&cdj_link,beat,sizeof beat,tick));
    club_panel_link_poll();
    pair=fx_series_controls();
    assert(pair.bank[0].global_bpm==136 && pair.bank[1].global_bpm==136);
    assert(pair.link_beat==3 && pair.link_reacquire);
    assert(pair.enabled[0] && pair.enabled[1] && pair.bank[1].requested_fx==FX_VORT);
    fx_engine_process_block(in_pcm,out_pcm,BLOCK_FRAMES);
    assert(tempo_link_active() && tempo_link_cycle(4)==0x80000000u);
    club_panel_link_poll();
    assert(pair.link_serial==fx_series_controls().link_serial);
    filter_panel_poll();
    assert(!strcmp(bpm,"LINK SYNC") && !strcmp(tap_value,"136"));
    if(argc>7)save_image(argv[7]);
    dj_link_update(&cdj_link,false,tick+150);
    club_panel_link_poll(); lift(tick+150);
    assert(!strcmp(bpm,"LINK HOLD") && fx_engine_controls().global_bpm==136);
    dj_link_update(&cdj_link,true,tick);
    beat[42+0x55]=0x20;
    assert(dj_link_receive(&cdj_link,beat,sizeof beat,tick));
    club_panel_link_poll(); filter_panel_poll();
    assert(!strcmp(bpm,"LINK RANGE") && fx_engine_controls().global_bpm==136);
    beat[42+0x55]=0x10;
    assert(dj_link_receive(&cdj_link,beat,sizeof beat,tick));
    club_panel_link_poll(); filter_panel_poll();
    assert(!strcmp(bpm,"LINK SYNC") && fx_engine_controls().global_bpm==128);
    press(423,222,tick+1600);
    press(423,222,tick+480);
    fx_engine_process_block(in_pcm,out_pcm,BLOCK_FRAMES);
    assert(!tempo_link_active() && !strcmp(bpm,"TAP SYNC") && fx_engine_controls().global_bpm==120);
    assert(dj_link_receive(&cdj_link,beat,sizeof beat,tick));
    club_panel_link_poll();
    assert(fx_engine_controls().global_bpm==120);
    press(36,19,tick+50);
    club_panel_link_poll(); filter_panel_poll();
    assert(!strcmp(bpm,"LINK WAIT") && fx_engine_controls().global_bpm==120);
    assert(dj_link_receive(&cdj_link,beat,sizeof beat,tick));
    club_panel_link_poll(); filter_panel_poll();
    assert(!strcmp(bpm,"LINK SYNC") && fx_engine_controls().global_bpm==128);
    press(36,19,tick+50);
    assert(!strcmp(bpm,"SEEK BPM") && !fx_series_controls().link_beat);
    dj_link_update(&cdj_link,false,tick);
    puts("PASS: Ethernet -> both slots before refresh, bar phase, holdover, range, reacquisition, TAP and AUTO");
#endif
#endif
    check_backlight();
    puts("PASS: touch loss, held button recovery, page collision, single TAP reset");
    puts("PASS: independent page recall, banks, wet-only, freeze, full-axis cursor, TAP, MIDI, CPU badge, 12 LED thresholds, stereo isolation and peak hold");
}
#endif
