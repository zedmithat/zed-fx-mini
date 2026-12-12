#include "fx_engine.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void check_echo(float bpm, unsigned division, unsigned expected)
{
    InputWindow meter = {0};
    int16_t input[BLOCK_WORDS] = {0}, output[BLOCK_WORDS];
    fx_engine_init();
    fx_engine_set_bpm(bpm);
    fx_engine_set_xy(((float)division + 0.5f) / 5, 0);
    /* Finish the time crossfade and cross the physical ring wrap. */
    for (unsigned i = 0; i < 192000; i += BLOCK_FRAMES)
        fx_engine_process_metered(input, output, &meter);
    for (unsigned pos = 0; pos <= 2 * expected + BLOCK_FRAMES; pos += BLOCK_FRAMES) {
        input[0] = pos == 0 ? 16384 : 0;
        input[3] = pos == 0 ? -8192 : 0;
        fx_engine_process_metered(input, output, &meter);
        for (unsigned i = 0; i < BLOCK_FRAMES; ++i) {
            assert(output[2*i] == (pos+i == expected ? 16384 : 0));
            assert(output[2*i+1] == (pos+i == expected+1 ? -8192 : 0));
        }
    }
    assert(meter.energy[0] == 16384u*16384u && meter.energy[1] == 8192u*8192u);
    assert(meter.peak[0] == 16384 && meter.peak[1] == 8192);
}

int main(void)
{
    const unsigned sixteenths[] = {2,3,4,8,16};
    const unsigned tempos[] = {60,90,120,137,180};
    for (unsigned t=0; t<5; ++t)
        for (unsigned d=0; d<5; ++d) {
            double quarter_seconds = 60.0 / tempos[t];
            unsigned frames = (unsigned)(48000 * quarter_seconds * sixteenths[d]/4 + 0.5);
            check_echo((float)tempos[t], d, frames);
        }

    InputWindow meter = {0};
    int16_t input[BLOCK_WORDS] = {0}, output[BLOCK_WORDS];
    fx_engine_init();
    fx_engine_set_xy(0.5f, 1);
    int second_peak = 0;
    for (unsigned pos = 0; pos < 49024; pos += BLOCK_FRAMES) {
        input[0] = pos == 0 ? 16000 : 0;
        fx_engine_process_metered(input, output, &meter);
        for (unsigned i=0; i<BLOCK_FRAMES; ++i) {
            assert(output[2*i+1] == 0);
            if (pos+i == 24000) assert(output[2*i] == 16000);
            if (pos+i >= 48000 && output[2*i] > second_peak) second_peak = output[2*i];
        }
    }
    assert(second_peak > 100 && second_peak < 16000);
    fx_engine_init();
    fx_engine_set_inline(true);
    for (unsigned i=0; i<BLOCK_WORDS; ++i) input[i] = 8000;
    for (unsigned i=0; i<64; ++i) fx_engine_process_metered(input, output, &meter);
    assert(output[0] >= 3999 && output[0] <= 4001);
    fx_engine_set_inline(false);
    for (unsigned i=0; i<64; ++i) fx_engine_process_metered(input, output, &meter);
    assert(output[0] == 0);
    puts("PASS: 25 stereo echo timings, kill-dry, one repeat, ring wrap, meters, feedback, routing");
}
