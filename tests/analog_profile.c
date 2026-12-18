/* Cable-only diagnostics. The DSP receives real ADC data but never drives TX. */
#include "signature_profile.h"
#include "latency_probe.h"
#include <math.h>
#include <string.h>

#if !defined(TEST_ANALOG_LOOP) || !defined(SIGNATURE_BOARD_PROFILE) || !defined(VECT_TAB_SRAM) || !defined(XONE_CLUB_UI) || defined(TEST_DMA_RESYNC)
#error This test is restricted to an isolated Club SRAM build
#endif

extern volatile uint32_t latency_state;
extern volatile int16_t latency_capture[8][1024][3];
volatile unsigned pair_index=PROFILE_CASES,pair_peaks[PROFILE_CASES],pair_blocks[PROFILE_CASES],pair_cpu[PROFILE_CASES];
enum { PERIOD=1536, LENGTH=8192, RAMP=256 };
_Static_assert(LENGTH%BLOCK_FRAMES==0 && BLOCK_FRAMES==64,"Check DMA capture geometry");
static int16_t sine_wave[48],multi_wave[PERIOD];
static unsigned mode,position;
static const uint32_t key=0xA17E0000u;

/* Only the command word is writable by the host. Finish each take before rearming. */
volatile struct {
    uint32_t magic,command,busy,completed,sequence,frames,wet_peak,adc_peak,tx_peak;
} analog_control;

void signature_profile_init(void)
{
    static const unsigned bins[]={1,2,4,8,16,32,64,128,256,384,512,576};
    const float tau=6.28318530718f;
    for (unsigned n=0;n<48;++n)
        sine_wave[n]=(int16_t)lroundf(8192*sinf(tau*n/48));
    for (unsigned n=0;n<PERIOD;++n) {
        float v=0;
        for (unsigned j=0;j<sizeof bins/sizeof *bins;++j)
            v+=512*sinf(tau*((n*bins[j])%PERIOD)/PERIOD);
        multi_wave[n]=(int16_t)lroundf(v);
    }
    analog_control.magic=0x5A454432u;
}

/* Leave both slots at the production start state. */
void signature_profile_poll(unsigned blocks) { (void)blocks; }

static unsigned magnitude(int x) { return (unsigned)(x<0?-x:x); }

void analog_probe_block(const int16_t *input,int16_t *output)
{
    uint32_t request=analog_control.command;
    if (request) {
        analog_control.command=0;
        if (!mode && request>key && request<=key+8) {
            mode=request-key;
            position=0;
            analog_control.busy=mode;
            analog_control.completed=0;
            analog_control.frames=analog_control.wet_peak=0;
            analog_control.adc_peak=analog_control.tx_peak=0;
            if (mode==1) latency_state=1;
        }
    }
    if (!mode) {
        memset(output,0,BLOCK_WORDS*sizeof *output);
        return;
    }
    unsigned wet=analog_control.wet_peak,adc=analog_control.adc_peak;
    for (unsigned i=0;i<BLOCK_WORDS;++i) {
        unsigned w=magnitude(output[i]),a=magnitude(input[i]);
        if (w>wet) wet=w;
        if (a>adc) adc=a;
    }
    analog_control.wet_peak=wet;
    analog_control.adc_peak=adc;

    if (mode==1) {
        /* Same eight bipolar markers, frame phases and record format as V1. */
        latency_probe(input,output);
    } else {
        /* 2 silence, 3/4 left/right sine, 5/6 +6 dB, 7/8 multitone. */
        unsigned channel=(mode-3u)&1u;
        for (unsigned n=0;n<BLOCK_FRAMES;++n) {
            unsigned i=position+n;
            int sample=0;
            if (mode>=7) sample=multi_wave[i%PERIOD];
            else if (mode>=3) sample=sine_wave[i%48]/(mode<5?2:1);
            unsigned gain=i<RAMP?i:(i>=LENGTH-RAMP?LENGTH-1-i:RAMP);
            sample=sample*(int)gain/RAMP;
            output[2*n]=channel?0:(int16_t)sample;
            output[2*n+1]=channel?(int16_t)sample:0;
            volatile int16_t *row=latency_capture[i/1024][i%1024];
            row[0]=(int16_t)sample;
            row[1]=input[2*n];
            row[2]=input[2*n+1];
        }
    }
    unsigned peak=analog_control.tx_peak;
    for (unsigned i=0;i<BLOCK_WORDS;++i)
        if (magnitude(output[i])>peak) peak=magnitude(output[i]);
    analog_control.tx_peak=peak;
    position+=BLOCK_FRAMES;
    analog_control.frames=position;
    if (position==LENGTH) {
        analog_control.completed=mode;
        mode=0;
        ++analog_control.sequence;
        analog_control.busy=0;
    }
}
