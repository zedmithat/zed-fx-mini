/* Host-only deterministic stimulus. stdout is raw little-endian stereo PCM. */
#include "fx_engine.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static const FxId ids[]={
    FX_TAPE,FX_SPIR,FX_ROLL,FX_PLAT,FX_REVR,FX_DD7,FX_BLKH,FX_SHIM,
    FX_COMB,FX_FRZE,FX_FSHF,FX_TERA,FX_SPRG,FX_CRYS,FX_PONG,FX_MPTC
};

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    int16_t in[BLOCK_WORDS],out[BLOCK_WORDS];
    for (unsigned a=0;a<16;++a) for (unsigned b=0;b<16;++b) {
        uint32_t rng=0x5ed01u;
        fx_engine_init();
        FxSeriesControl p=fx_series_controls();
        p.bank[0].requested_fx=ids[a];
        p.bank[1].requested_fx=ids[b];
        for (unsigned k=0;k<1250;++k) {
            p.enabled[0]=k>=6 && k<942;
            p.enabled[1]=k>=20 && k<1060;
            p.focus=(k/100)%2;
            for (unsigned i=0;i<2;++i) {
                FxControlBus *c=&p.bank[i];
                c->global_bpm=k<690?131.0f:145.0f;
                c->tap_sync_flag=k>=690;
                c->touch_active=k>=450 && k<860;
                c->hold_active=k>=700 && k<805;
                c->free_time=i==0;
                if (i==p.focus && !(k%16)) {
                    c->x_norm=((k*17u)%101)*0.01f;
                    c->y_norm=((k*23u)%101)*0.01f;
                }
            }
            fx_series_publish(p);
            for (unsigned j=0;j<BLOCK_WORDS;++j) {
                rng=1664525u*rng+1013904223u;
                in[j]=(int16_t)((int32_t)(rng>>17)-16384);
            }
            if (!(k%53)) in[0]=30000;
            fx_engine_process_block(in,out,BLOCK_FRAMES);
            if (fwrite(out,sizeof *out,BLOCK_WORDS,stdout)!=BLOCK_WORDS) return 2;
        }
    }
    return fflush(stdout)!=0;
}
