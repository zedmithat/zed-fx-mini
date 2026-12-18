/* Replay the actual board scenario scheduler with ideal foreground polling.
   Capture the PCM before the diagnostic zeroes TX. This does not emulate DWT. */
#include <signature_profile.h>
#include "auto_tempo.h"
#include <assert.h>
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

volatile float dsp_cpu_avg_pct;
void club_profile_gesture(float x,float y,bool pressed)
{
    assert(pressed && x>=0 && x<=1 && y>=0 && y<=1);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    signature_profile_init();
    auto_tempo_init();
    fx_engine_init();
    unsigned count=0;
    for (;count<=2048u*(1+PROFILE_CASES);++count) {
        signature_profile_poll(count);
        if (signature_profile_done) break;
        if (pair_index<PROFILE_CASES) ++pair_blocks[pair_index];
        const int16_t *in=signature_profile_input();
        int16_t out[BLOCK_WORDS];
        InputWindow meter={0};
        auto_tempo_input(in);
        fx_engine_process_metered(in,out,&meter);
        if (fwrite(out,sizeof *out,BLOCK_WORDS,stdout)!=BLOCK_WORDS) return 2;
    }
    assert(signature_profile_done && count==2048u*(1+PROFILE_CASES));
    for (unsigned i=0;i<PROFILE_CASES;++i) assert(pair_blocks[i]==2016);
    return fflush(stdout)!=0;
}
