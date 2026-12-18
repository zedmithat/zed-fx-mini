/* Compiled from club_panel_test.c with the same FT5336, DSP and LCD fixtures. */
static void key(int x,int y) { press(x,y,tick+40); }
static void slot_key(unsigned i) { key(i?270:190,30); }
static void page_key(void) { key(435,244); }
static void live_beat(unsigned beat, unsigned bpm100)
{
    cdj_link.status=DJ_LIVE;
    cdj_link.player=1; cdj_link.beat=beat; cdj_link.bpm100=bpm100;
    cdj_link.last_beat_ms=cdj_link.last_seen_ms=tick;
    ++cdj_link.beats;
    club_panel_link_poll();
    filter_panel_poll();
}
static void expect_page(unsigned page)
{
    for(int i=0;i<4;++i)
        assert(viewed_pixel(405+16*i,257)==(i==page?0xffffa049u:0xff414751u));
}
static void exercise_tabs(void)
{
    const FxId all[][6]={
        {FX_TAPE,FX_SPIR,FX_ROLL,FX_PLAT,FX_REVR,FX_GATE},
        {FX_DD7,FX_BLKH,FX_SHIM,FX_COMB,FX_FRZE,FX_DUCK},
        {FX_FSHF,FX_TERA,FX_SPRG,FX_CRYS,FX_PONG,FX_MPTC},
        {FX_PLUK,FX_PHAS,FX_RESO,FX_CHOR,FX_RING,FX_VORT}
    };
    const int start[]={6,71,135,200,265,329},end[]={66,130,195,260,324,389};
    for(unsigned b=0;b<2;b++){
        slot_key(b); slot_key(b);
        assert(fx_series_controls().focus==b);
        for(unsigned i=0;i<4;i++){
            unsigned page=(i+b)%4;
            expect_page(page);
            for(unsigned k=0;k<6;k++){
                key(start[k],222);
                assert(fx_engine_controls().requested_fx==all[page][k]);
                assert(fx_series_controls().enabled[b]);
                key(end[k],265);
                assert(!fx_series_controls().enabled[b]);
                key(end[k]+1,245);key(start[k]-1,240);
                assert(!fx_series_controls().enabled[b]);
                check_margins();
            }
            page_key();
            assert(!fx_series_controls().enabled[b]);
        }
    }
}
static void pad_checks(void)
{
    static uint32_t plot[164][468];
    for(int y=0;y<164;y++) for(int x=0;x<468;x++) plot[y][x]=viewed_pixel(x+6,y+54);
    down(10,210,tick+5);
    assert(fx_engine_controls().x_norm==0 && fx_engine_controls().y_norm==0);
    down(473,54,tick+8);
    assert(fx_engine_controls().x_norm==1 && fx_engine_controls().y_norm==1);
    down(430,244,tick+10);
    down(330,30,tick+15);
    down(35,240,tick+20);
    assert(fx_engine_controls().requested_fx==FX_VORT && !fx_engine_controls().hold_active);
    expect_page(3);
    down(320,109,tick+10);
    assert(viewed_pixel(10,109)==0xff00d0ff && viewed_pixel(320,184)==0xff00d0ff);
    touch=(TS_StateTypeDef){2,{149,159},{246,162}};
    touch_ids[0]=1; touch_ids[1]=0;
    tick+=10; poll_touch_and_panel();
    assert(fx_engine_controls().hold_active && fx_engine_controls().touch_active);
    lift(tick+10);touch_ids[0]=0;touch_ids[1]=1;
    assert(viewed_pixel(10,109)==0xffff2a2a && viewed_pixel(320,184)==0xffff2a2a);
    key(330,30);
    assert(!fx_engine_controls().hold_active);
    for(int y=77;y<=199;y++)for(int x=6;x<474;x++)
        assert(viewed_pixel(x,y)==plot[y-54][x-6]);
    /* Page and a newly touched FX key in the same scan must not switch audio. */
    touch=(TS_StateTypeDef){2,{44,449},{27,27}};
    tick+=10; poll_touch_and_panel(); lift(tick+5);
    expect_page(0);
    assert(fx_engine_controls().requested_fx==FX_VORT && fx_series_controls().enabled[1]);
}
int main(int argc,char **argv)
{
    tick=800;
    fx_engine_init(); auto_tempo_init(); input_meter_init(); dj_link_update(&cdj_link,true,tick);
    assert(filter_panel_init());
    dsp_cpu_avg_pct=28;
    lift(tick+2500);
    lift(tick+15);
    InputWindow w={{29000,18900},{(uint64_t)64*16900000,(uint64_t)64*25000000},64};
    input_meter_draw(&w,tick);
    assert(!strcmp(source,"LNK WAIT"));
    assert(!fx_series_controls().enabled[0] && !fx_series_controls().enabled[1]);
    expect_page(1);check_margins();
    if(argc>1)save_image(argv[1]);
    key(440,150); key(330,28);
    assert(!fx_engine_controls().hold_active && !fx_series_controls().enabled[1]);
    exercise_tabs();
    puts("PASS: 48 slot/FX mappings, corners, gutters, 6 px margins, idle safety");
    slot_key(0); page_key();key(30,240);
    assert(fx_engine_controls().requested_fx==FX_DD7);
    key(32,64);assert(fx_engine_controls().free_time);
    key(32,64);assert(!fx_engine_controls().free_time);
    key(320,109);
    slot_key(1); page_key(); page_key(); key(360,245);key(320,109);
    live_beat(3,13600);
    assert(!strcmp(source,"LINK 1") && !strcmp(bpm,"136") && !strcmp(cdj_digits,".00"));
    assert(!strcmp(shape,"VORTEX") && !strcmp(first_field,"3/32") && !strcmp(second_field,"FB 65%"));
    assert(viewed_pixel(135,9)==0xffffa049);
    FxSeriesControl pair=fx_series_controls();
    assert(pair.enabled[0] && pair.enabled[1] && pair.link_beat==3);
    assert(pair.bank[0].global_bpm==136.0f && pair.bank[1].global_bpm==136.0f);
    slot_key(0);expect_page(1);slot_key(1);expect_page(3);
    live_beat(3,13600);
    if(argc>2)save_image(argv[2]);
    pad_checks();
    slot_key(0);expect_page(1);slot_key(1);expect_page(0);
    puts("PASS: slot recall, DD-7 FREE, pad capture, multi-touch HOLD, cursor restoration");
    live_beat(4,12825);
    assert(!strcmp(bpm,"128") && !strcmp(cdj_digits,".25") && viewed_pixel(155,9)==0xffffa049);
    dj_link_update(&cdj_link,false,tick);club_panel_link_poll();filter_panel_poll();
    assert(!strcmp(source,"LNK HOLD") && fx_engine_controls().global_bpm==128.25f);
    live_beat(1,19300);
    assert(!strcmp(source,"RANGE") && fx_engine_controls().global_bpm==128.25f);
    live_beat(2,9850);
    assert(!strcmp(bpm,"98") && !strcmp(cdj_digits,".50"));
    press(40,25,tick+1600);press(40,25,tick+480);
    assert(!strcmp(source,"MANUAL") && fx_engine_controls().global_bpm==120);
    down(40,25,tick+480);down(40,25,tick+710);lift(tick+10);
    assert(!strcmp(source,"SEEK BPM"));
    key(141,25);assert(!strcmp(source,"LNK WAIT"));
    live_beat(3,13600);assert(!strcmp(source,"LINK 1"));
    check_margins();check_led_meter();
    puts("PASS: LINK holdover, range, BPM hundredths, TAP, AUTO, LINK return and stereo meters");
    return 0;
}
