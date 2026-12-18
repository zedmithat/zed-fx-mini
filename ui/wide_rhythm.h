#pragma once
/* Private renderer for club_panel.c, using the same rectangles as the FT5336. */
static const uint32_t amber=RGB(0xFFA049), cyan=RGB(0x72DDFF), off_key=RGB(0x151A20);

static void tile(ButtonRect r,uint32_t bg,uint32_t edge)
{
    fill(r.x,r.y,r.w,r.h,bg);
    frame(r.x,r.y,r.w,r.h,edge);
    for (int i=0;i<4;i++) {
        int dx=(i&1)?-1:1,dy=(i&2)?-1:1;
        int x=r.x+(dx<0?r.w-1:0),y=r.y+(dy<0?r.h-1:0);
        pixel(x,y,black);
        pixel(x+dx,y,black); pixel(x,y+dy,black);
        pixel(x+dx,y+dy,edge);
    }
}
static void tabs(void)
{
    for (unsigned i=0;i<TAB_COUNT;i++) {
        ButtonRect r=tab_rect(i);
        bool selected=(int)(focus->page_start+i)==focus->index;
        bool on=selected && focus->enabled;
        uint32_t edge=on?accent():selected?dim(accent(),113):border;
        tile(r,on?accent():off_key,edge);
        tab_label(r.x+(r.w-35)/2,r.y+15,effects[focus->page_start+i].tab,
                  on?black:selected?accent():RGB(0xC8CED6));
        fill(r.x+10,r.y+r.h-6,r.w-20,2,on?dim(accent(),65):selected?edge:RGB(0x30363D));
    }
    const ButtonRect r=page_rect;
    static const unsigned order[]={1,0,2,3};
    unsigned n=order[focus->page_start/TAB_COUNT];
    char label[]="PAGE A";
    label[5]=(char)('A'+n);
    tile(r,RGB(0x1C1D22),border);
    tab_label(r.x+14,r.y+12,label,ink);
    for (unsigned i=0;i<4;i++) fill(r.x+10+16*i,r.y+34,12,3,i==n?amber:RGB(0x414751));
}
static void draw_slot(unsigned i)
{
    const ButtonRect r=slot_rects[i];
    const PanelBank *bank=&banks[i];
    bool selected=bank==focus;
    uint32_t c=bank->enabled?effects[bank->index].color:muted;
    uint32_t bg=selected?dim(c,34):panel;
    tile(r,bg,selected?c:border);
    fill(r.x+6,r.y+4,16,14,selected?c:border);
    text_at(r.x+11,r.y+8,i?"2":"1",selected?black:ink,selected?c:border,12);
    indicator_on(r.x+45,r.y+7,bank->held?red:bank->enabled?green:RGB(0x444B56),bg);
    tab_label(r.x+12,r.y+23,effects[bank->index].tab,c);
    if (selected) fill(r.x+5,r.y+r.h-3,r.w-10,3,c);
}
static void button(unsigned n)
{
    if (!n) {
        const ButtonRect r=hold_rect;
        uint32_t bg=focus->held?RGB(0xFF414F):off_key,fg=focus->held?black:ink;
        tile(r,bg,focus->held?bg:border);
        lock_icon(r.x+18,r.y+5,focus->held,fg,bg);
        bool frozen=focus->held && freeze_effect();
        tab_label(r.x+(frozen?12:7),r.y+25,frozen?"FRZ":"HOLD",fg);
    } else if (n==1) {
        draw_slot(0); draw_slot(1);
        fill(229,27,10,2,muted);
        for (int k=0;k<5;k++) {
            pixel(238-k,27-k,muted); pixel(238-k,28+k,muted);
        }
    } else {
        uint32_t bg=tap_lit?dim(orange,45):off_key;
        tile(tap_rect,bg,tap_lit?amber:border);
        text_at(74,35,"TAP",amber,bg,12);
        tap_led=-1; tap_bpm_drawn=0; sync_text[0]=0;
    }
}
static void field(unsigned n,const char *s)
{
    if (!strcmp(fields[n],s)) return;
    int y=n<2?FIELD_TOP:FIELD_BOTTOM;
    int advance=n<2 && strlen(s)<=14?12:6;
    int x=n&1?PAD_END-8-advance*(int)strlen(s):PAD_FRAME_X+9;
    int width=n<2?185:PAD_W/2-1;
    fill(n&1?PAD_END-1-width:PAD_FRAME_X+1,y,width,n<2?14:7,black);
    text_at(x,y,s,n==3?accent():n==2?RGB(0xB4BFCA):ink,black,advance==12?16:12);
    strcpy(fields[n],s);
}
static void timing_keys(uint32_t now,unsigned step,bool pulse)
{
    /* Dedicated beat digits, 8 x 12. Stay legible inside each 12 px cell. */
    static const uint8_t digits[4][12]={
        {0x18,0x38,0x78,0x58,0x18,0x18,0x18,0x18,0x18,0x18,0x7e,0x7e},
        {0x3c,0x7e,0xc3,0xc3,0x03,0x06,0x0c,0x18,0x30,0x60,0xff,0xff},
        {0x7e,0xff,0x03,0x03,0x06,0x3c,0x3e,0x03,0x03,0x03,0xff,0x7e},
        {0x06,0x0e,0x1e,0x36,0x66,0xc6,0xc6,0xff,0xff,0x06,0x06,0x06}
    };
    static int drawn[4]={-1,-1,-1,-1};
    static int last_cpu=-1;
    static uint32_t last_ms;
    for (int i=0;i<4;i++) {
        int state=(step==(unsigned)i+1)?(pulse?2:1):0;
        if (drawn[i]==state) continue;
        int x=clock_rect.x+i*16;
        uint32_t bg=state==2?amber:state==1?RGB(0xA75B20):RGB(0x20252B);
        fill(x,BAR_Y,12,24,bg);
        for (int row=0;row<12;row++) for (int col=0;col<8;col++)
            if (digits[i][row]&(0x80u>>col))
                pixel(x+2+col,BAR_Y+6+row,state==2?black:ink);
        drawn[i]=state;
    }
    if (last_cpu<0 || now-last_ms>=250u) {
        last_ms=now;
        int pct=bound((int)(dsp_cpu_avg_pct+0.5f),0,99);
        if (last_cpu!=pct) {
            char cpu[26]; value(cpu,"CPU ",(unsigned)pct,"%");
            fill(clock_rect.x,37,clock_rect.w,7,black);
            text_at(clock_rect.x+(clock_rect.w-6*(int)strlen(cpu))/2,37,cpu,
                    pct>=80?red:pct>=60?orange:RGB(0x60DE9C),black,12);
            last_cpu=pct;
        }
    }
}
static void tempo_tile(const char *source,uint32_t fg,bool pulse)
{
    uint32_t bg=tap_lit?dim(orange,45):off_key;
    if (tap_bpm_drawn!=tempo.bpm100) {
        char whole[26];
        char fraction[]={'.',(char)('0'+tempo.bpm100/10%10),(char)('0'+tempo.bpm100%10),0};
        value(whole,"",tempo.bpm100/100,"");
        fill(10,12,84,14,bg);
        text_at(12+(3-(int)strlen(whole))*12,12,whole,ink,bg,16);
        text_at(48,19,fraction,ink,bg,12);
        text_at(72,19,"BPM",RGB(0xB8C4C9),bg,12);
        tap_bpm_drawn=tempo.bpm100;
    }
    if (strcmp(sync_text,source)) {
        fill(21,35,52,7,bg);
        text_at(21,35,source,fg,bg,12);
        strcpy(sync_text,source);
        tap_led=-1;
    }
    if ((int)pulse!=tap_led) {
        indicator_on(10,34,pulse?fg:dim(fg,100),bg);
        tap_led=pulse;
    }
}
/* Only non-synced or unavailable players need a secondary readout.
   Leave the central scope free even when no pad contact is present. */
static void monitor_label(void)
{
    static char last[26];
    char s[26]="";
    if (link_mode!=LINK_LOCKED && cdj_link.status!=DJ_DISABLED) {
        if (cdj_link.status==DJ_LIVE) {
            char prefix[26];
            value(prefix,"CDJ ",cdj_link.player,"  ");
            value(s,prefix,cdj_link.bpm100/100,".00");
            unsigned len=(unsigned)strlen(s);
            s[len-2]=(char)('0'+cdj_link.bpm100/10%10);
            s[len-1]=(char)('0'+cdj_link.bpm100%10);
        } else if (link_mode!=LINK_OFF || cdj_link.status==DJ_ETH_ERROR) {
            strcpy(s,cdj_link.status==DJ_NO_CABLE?"NO CABLE":cdj_link.status==DJ_ETH_ERROR?
                     "ETH ERROR":cdj_link.status==DJ_WAIT_BEAT?"WAIT BEAT":"WAIT CDJ");
        }
    }
    if (strcmp(last,s)) {
        fill(192,FIELD_TOP,96,14,black);
        if (*s) text_at(240-3*(int)strlen(s),FIELD_TOP+4,s,muted,black,12);
        strcpy(last,s);
    }
}

static void sync_status(uint32_t now)
{
    const uint64_t period=6000000u;
    visual_phase+=(uint64_t)(uint32_t)(now-phase_ms)*tempo.bpm100;
    phase_ms=now;
    if (visual_phase>=period) {
        local_beat=1+(local_beat-1+(unsigned)(visual_phase/period))%4;
        visual_phase%=period;
    }
    if (cdj_link.status==DJ_LIVE) display_activity(now);
    bool external=midi && now-last_midi_ms<250;
    const char *source=external?"EXT":auto_mode?(locked?"AUTO":"SEEK BPM"):midi?"INT":"MANUAL";
    char player[26];
    uint32_t fg=ink;
    unsigned step=local_beat;
    bool pulse=visual_phase<700000u;
    if (link_mode==LINK_LOCKED) {
        value(player,"LINK ",cdj_link.player,"");
        source=player; fg=cyan;
        step=local_beat=cdj_link.beat;
        pulse=now-cdj_link.last_beat_ms<115u;
    } else if (link_mode!=LINK_OFF) {
        source=link_mode==LINK_HOLD?"LNK HOLD":link_mode==LINK_RANGE?"RANGE":"LNK WAIT";
        fg=amber;
        if (link_mode==LINK_WAIT) { step=0; pulse=false; }
    }
    timing_keys(now,step,pulse);
    tempo_tile(source,fg,pulse);
    monitor_label();
    static int last_latch=-1;
    if (last_latch!=(int)focus->held) {
        frame(PAD_FRAME_X,PAD_FRAME_TOP,PAD_W,PAD_FRAME_HEIGHT,focus->held?RGB(0xFF2A2A):border);
        last_latch=focus->held;
    }
}
