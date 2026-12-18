/* Host-only adapter for offline measurements of the actual two-slot renderer. */
#include "fx_engine.h"
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif

static const FxId modes[]={
    FX_TAPE, FX_SPIR, FX_ROLL, FX_PLAT, FX_REVR, FX_DD7, FX_BLKH, FX_SHIM,
    FX_COMB, FX_FRZE, FX_FSHF, FX_TERA, FX_SPRG, FX_CRYS, FX_PONG, FX_MPTC,
    FX_GATE, FX_DUCK, FX_PLUK, FX_PHAS, FX_RESO, FX_CHOR, FX_RING, FX_VORT
};

EXPORT int render_levels(const int16_t *input, int16_t *output, unsigned frames,
                         int first, int second, float x, float y, float bpm,
                         unsigned capture_at, unsigned bypass_at)
{
    if (frames%BLOCK_FRAMES || first < -1 || first>=24 || second < -1 || second>=24)
        return 0;
    fx_engine_init();
    FxSeriesControl p=fx_series_controls();
    for (unsigned i=0;i<2;++i) {
        int index=i?second:first;
        p.enabled[i]=index>=0;
        if (index>=0) p.bank[i].requested_fx=modes[index];
        p.bank[i].x_norm=x;
        p.bank[i].y_norm=y;
        p.bank[i].global_bpm=bpm;
    }
    fx_series_publish(p);
    for (unsigned pos=0;pos<frames;pos+=BLOCK_FRAMES) {
        if (pos==capture_at || pos==bypass_at) {
            for (unsigned i=0;i<2;++i) {
                if (pos==bypass_at) p.enabled[i]=false;
                p.bank[i].touch_active=p.enabled[i] && pos>=capture_at;
            }
            fx_series_publish(p);
        }
        fx_engine_process_block(input+2*pos,output+2*pos,BLOCK_FRAMES);
    }
    return 1;
}

/* One time/feedback pair per DMA block. Route through the real series mixer. */
EXPORT int render_delay(const int16_t *input, int16_t *output, unsigned frames,
                        int index, const float *xy, float bpm, int free_time,
                        unsigned latch, unsigned release, unsigned bypass)
{
    if (frames%BLOCK_FRAMES || (index!=0 && index!=5)) return 0;
    fx_engine_init();
    FxSeriesControl p=fx_series_controls();
    p.enabled[1]=false;
    p.bank[0].requested_fx=modes[index];
    p.bank[0].global_bpm=bpm;
    p.bank[0].free_time=free_time!=0;
    for (unsigned pos=0;pos<frames;pos+=BLOCK_FRAMES) {
        unsigned at=2*(pos/BLOCK_FRAMES);
        p.bank[0].x_norm=xy[at];
        p.bank[0].y_norm=xy[at+1];
        p.enabled[0]=pos<bypass;
        p.bank[0].hold_active=p.enabled[0] && pos>=latch && pos<release;
        p.bank[0].touch_active=p.enabled[0] && !p.bank[0].hold_active;
        fx_series_publish(p);
        fx_engine_process_block(input+2*pos,output+2*pos,BLOCK_FRAMES);
    }
    return 1;
}

/* Switch TAPE into an already audible DD-7 return without touching the pad. */
EXPORT void render_chain(const int16_t *input, int16_t *output, unsigned frames,
                         unsigned enable_at, unsigned disable_at)
{
    fx_engine_init();
    FxSeriesControl p=fx_series_controls();
    p.bank[0].requested_fx=FX_DD7;
    p.bank[1].requested_fx=FX_TAPE;
    for (unsigned i=0;i<2;++i) {
        p.bank[i].global_bpm=128;
        p.bank[i].x_norm=0.5f;
        p.bank[i].y_norm=0.75f;
    }
    for (unsigned pos=0;pos<frames;pos+=BLOCK_FRAMES) {
        if (!pos || pos==enable_at || pos==disable_at) {
            p.enabled[0]=true;
            p.enabled[1]=pos>=enable_at && pos<disable_at;
            fx_series_publish(p);
        }
        unsigned n=frames-pos;
        fx_engine_process_block(input+2*pos,output+2*pos,n<BLOCK_FRAMES?n:BLOCK_FRAMES);
    }
}
