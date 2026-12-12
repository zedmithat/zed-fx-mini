#include "auto_tempo.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int16_t input[BLOCK_WORDS];

static unsigned rhythm(unsigned bpm, unsigned seconds, int strength)
{
    unsigned period=(unsigned)lround(60.0*AUDIO_RATE/bpm), last=0;
    for (unsigned t=0;t<seconds*AUDIO_RATE;t+=BLOCK_FRAMES) {
        for (unsigned i=0;i<BLOCK_FRAMES;++i) {
            unsigned phase=(t+i)%period;
            double kick=strength*exp(-(double)phase/1100.0)*sin(0.009*(t+i));
            input[2*i]=(int16_t)kick;
            input[2*i+1]=(int16_t)-kick;
        }
        auto_tempo_input(input);
        if ((t/BLOCK_FRAMES)%25==0) last=auto_tempo_poll();
    }
    return last;
}

int main(int argc,char **argv)
{
    setvbuf(stdout,NULL,_IONBF,0);
    if (argc==2) {
        FILE *file=fopen(argv[1],"rb");
        if (!file) return 1;
        auto_tempo_init();
        unsigned b=0;
        while (fread(input,sizeof(int16_t),BLOCK_WORDS,file)==BLOCK_WORDS) {
            auto_tempo_input(input);
            unsigned value=auto_tempo_poll();
            if (++b%750==0) printf("%u %.2f\n",b/750,value/100.0);
        }
        fclose(file);
        return 0;
    }
    const unsigned rates[]={95,96,100,110,123,128,145,150,154,155};
    for (unsigned i=0;i<sizeof rates/sizeof rates[0];++i) {
        auto_tempo_init();
        unsigned value=rhythm(rates[i],9,7000);
        printf("%u BPM -> %.2f BPM\n",rates[i],value/100.0);
        assert(abs((int)value-(int)rates[i]*100)<80);
    }
    assert(rhythm(105,12,800)==10500 || abs((int)auto_tempo_poll()-10500)<80);
    assert(rhythm(120,8,0)==0);
    auto_tempo_reset_tracking();
    assert(rhythm(130,3,5000)==0);
    assert(abs((int)rhythm(130,6,5000)-13000)<80);
    for (unsigned b=0;b<7500;++b) {
        for (unsigned i=0;i<BLOCK_FRAMES;++i) {
            unsigned t=b*BLOCK_FRAMES+i;
            float hat=(float)(10000*exp(-(double)(t%11250)/800)*sin(6.2831853*8000*t/48000));
            input[2*i]=input[2*i+1]=(int16_t)hat;
        }
        auto_tempo_input(input);
        unsigned value=auto_tempo_poll();
        if (b>1000) assert(value==0);
    }
    auto_tempo_init();
    for (unsigned b=0;b<7500;++b) {
        for (unsigned i=0;i<BLOCK_FRAMES;++i)
            input[2*i]=input[2*i+1]=(int16_t)(11000*sin(6.2831853*60*(b*64+i)/48000));
        auto_tempo_input(input);
        assert(auto_tempo_poll()==0);
    }
    puts("PASS: inverted stereo, 95..155 BPM, tempo change, reduced gain, reset, silence, hats and steady hum");
}
