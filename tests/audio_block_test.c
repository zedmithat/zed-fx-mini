#include "audio_block.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* Run the production block routine against an independent scalar reference.
   Sweep every PCM code in opposite directions on the two channels. */
int main(void)
{
    int16_t input[BLOCK_WORDS], output[BLOCK_WORDS];
    int previous = -32768;
    InputWindow sweep = {0};
    for (int base = -32768; base < 32768; base += BLOCK_FRAMES) {
        for (int i = 0; i < BLOCK_FRAMES; ++i) {
            input[2*i] = (int16_t)(base + i);
            input[2*i+1] = (int16_t)(-1 - (base + i));
        }
        audio_process_block(input, output, &sweep);
        for (int i = 0; i < BLOCK_WORDS; ++i) {
            int sample = input[i], value = output[i];
            if (abs(sample) <= 24576) assert(value == sample);
            else {
                double x = (abs(sample) - 24576) / 8192.0;
                double ref = 24576 + 8192 * tanh(x);
                assert(fabs(abs(value) - ref) < 135);
                assert((sample < 0) == (value < 0));
            }
            if (!(i % 2)) {
                assert(value >= previous);
                previous = value;
            }
        }
    }
    for (int ch = 0; ch < CHANNELS; ++ch) {
        assert(sweep.peak[ch] == 32768);
        assert(sweep.energy[ch] == 23456248070144ULL);
    }
    assert(sweep.frames == 65536);
    InputWindow window = {0};
    for (int i = 0; i < BLOCK_FRAMES; ++i) {
        input[2*i] = 0;
        input[2*i+1] = 16384;
    }
    audio_process_block(input, output, &window);
    assert(window.peak[0] == 0 && window.energy[0] == 0);
    assert(window.peak[1] == 16384 && window.energy[1] == 64ULL * 16384 * 16384);
    puts("PASS: stereo PCM sweep, unity range, soft knee, channel isolation, peak and RMS energy");
    return 0;
}
