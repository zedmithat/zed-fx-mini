#include "fx_engine.h"
#include "tempo_sync.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int16_t in[BLOCK_WORDS],out[BLOCK_WORDS];

static void clock_event(unsigned beat, unsigned bpm100, bool restart)
{
    FxSeriesControl p=fx_series_controls();
    p.link_beat=(uint8_t)beat;
    p.link_reacquire=restart;
    ++p.link_serial;
    p.bank[p.focus].global_bpm=bpm100/100.0f;
    fx_series_publish(p);
}

static void silence(unsigned frames)
{
    memset(in,0,sizeof in);
    while (frames) {
        unsigned n=frames>BLOCK_FRAMES?BLOCK_FRAMES:frames;
        fx_engine_process_block(in,out,n);
        frames-=n;
    }
}

static void grid(unsigned bpm100)
{
    fx_engine_init();
    unsigned now=0;
    for (unsigned k=0;k<48;++k) {
        unsigned frame=(unsigned)((288000000ull*k+bpm100/2)/bpm100);
        if (k) frame+=(k%2?72:-72);
        silence(frame-now);
        if (k!=14 && k!=27) clock_event(1+k%4,bpm100,k==0);
        silence(1); now=frame+1;
        assert(tempo_phase_revision()==1);
        /* Arrival jitter must not hard-retrigger the gate. */
        int32_t d=(int32_t)(tempo_link_cycle(4)-k*0x40000000u);
        assert(abs(d)<12000000);
        assert(abs((int32_t)(tempo_link_cycle(16)-k*0x10000000u))<3000000);
        assert(!out[0] && !out[1]);
    }
    silence(240000);
    clock_event(2,bpm100,true);
    silence(64);
    assert(tempo_phase_revision()==2 && tempo_link_cycle(4)==0x40000000u);
    clock_event(0,bpm100,false);
    silence(1);
    assert(!tempo_link_active());
}

static void enable(unsigned slot,FxId fx,float x)
{
    FxSeriesControl p=fx_series_controls();
    p.enabled[slot]=true;
    p.bank[slot].requested_fx=fx;
    p.bank[slot].x_norm=x;
    p.bank[slot].y_norm=0;
    fx_series_publish(p);
}

static void delay(unsigned slot,FxId fx,unsigned bpm100)
{
    fx_engine_init();
    clock_event(1,bpm100,true);
    enable(slot,fx,fx==FX_DD7?0.5f:0.0f);
    silence(52000);
    unsigned expected=tempo_frames(bpm100,2);
    int first=-1;
    for (unsigned offset=0;offset<expected+128;offset+=BLOCK_FRAMES) {
        memset(in,0,sizeof in);
        if (!offset) in[0]=in[1]=12000;
        fx_engine_process_block(in,out,BLOCK_FRAMES);
        for (unsigned i=0;i<BLOCK_WORDS;++i)
            if (first<0 && abs(out[i])>8) first=(int)(offset+i/2);
    }
    assert(first>=0 && abs(first-(int)expected)<=16);
}

static void gate(unsigned slot)
{
    fx_engine_init();
    clock_event(1,12000,true);
    silence(12000);
    enable(slot,FX_GATE,0);
    /* Enter halfway through the closed portion, then cross a real downbeat. */
    for (unsigned i=0;i<BLOCK_FRAMES;++i) in[2*i]=in[2*i+1]=(i&8)?6000:-6000;
    for (unsigned j=0;j<187;++j) {
        fx_engine_process_block(in,out,BLOCK_FRAMES);
        for (unsigned i=0;i<BLOCK_WORDS;++i) assert(out[i]==0);
    }
    fx_engine_process_block(in,out,32);
    clock_event(2,12000,false);
    for (unsigned j=0;j<8;++j) fx_engine_process_block(in,out,BLOCK_FRAMES);
    assert(abs(out[60])>500);
}

static void roll(unsigned slot)
{
    fx_engine_init();
    clock_event(1,12000,true);
    enable(slot,FX_ROLL,0);
    silence(24000);
    clock_event(2,12000,false);
    in[0]=in[1]=16000;
    fx_engine_process_block(in,out,BLOCK_FRAMES);
    silence(36000-BLOCK_FRAMES);
    FxSeriesControl p=fx_series_controls();
    p.bank[slot].hold_active=true;
    fx_series_publish(p);
    silence(12000);
    clock_event(4,12000,false);
    fx_engine_process_block(in,out,BLOCK_FRAMES);
    assert(abs(out[0])>500);
}

int main(void)
{
    unsigned tempos[]={6000,9500,12000,12825,15500,18000};
    for (unsigned i=0;i<sizeof tempos/sizeof *tempos;++i) {
        grid(tempos[i]);
        for (unsigned slot=0;slot<2;++slot) {
            delay(slot,FX_DD7,tempos[i]);
            delay(slot,FX_TAPE,tempos[i]);
        }
    }
    for (unsigned slot=0;slot<2;++slot) {
        gate(slot);
        roll(slot);
    }
    puts("PASS: six clocks, jitter, missed beats, bars, reacquire, 24 delay arrivals, mid-beat GATE and ROLL in each slot");
}
