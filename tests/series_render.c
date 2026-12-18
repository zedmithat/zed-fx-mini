/* Offline only. Share the exact release render adapter and effect order. */
#include "level_render.c"

EXPORT int play_pair(const int16_t *in,int16_t *out,unsigned frames,int first,int second,
                     float x1,float y1,float x2,float y2,float bpm,unsigned enable_b,
                     unsigned touch_a,unsigned touch_b)
{
    if (first<0 || first>=24 || second < -1 || second>=24 || frames%BLOCK_FRAMES)
        return 0;
    fx_engine_init();
    FxSeriesControl p=fx_series_controls();
    p.enabled[0]=true;
    p.bank[0].requested_fx=modes[first];
    if(second>=0) p.bank[1].requested_fx=modes[second];
    p.bank[0].x_norm=x1;
    p.bank[0].y_norm=y1;
    p.bank[1].x_norm=x2;
    p.bank[1].y_norm=y2;
    p.bank[0].global_bpm=p.bank[1].global_bpm=bpm;
    for(unsigned i=0;i<frames;i+=BLOCK_FRAMES) {
        if (!i || i==enable_b || i==touch_a || i==touch_b) {
            p.enabled[1]=second>=0 && i>=enable_b;
            p.bank[0].touch_active=i>=touch_a;
            p.bank[1].touch_active=p.enabled[1] && i>=touch_b;
            fx_series_publish(p);
        }
        fx_engine_process_block(in+i*2,out+i*2,BLOCK_FRAMES);
    }
    return 1;
}
