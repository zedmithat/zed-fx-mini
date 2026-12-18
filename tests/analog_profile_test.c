/* Test the cable fixture in isolation, including invalid and repeated commands. */
#include "analog_profile.c"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    int16_t rx[BLOCK_WORDS],tx[BLOCK_WORDS];
    signature_profile_init();
    for (int j=0;j<BLOCK_WORDS;++j) rx[j]=(int16_t)(30000-j);
    for (unsigned take=0;take<10;++take) {
        unsigned m=take<8?take+1:1;
        unsigned marker=0;
        analog_control.command=key+m;
        for (unsigned block=0;block<128;++block) {
            if (block==9) analog_control.command=key+4;
            for (int j=0;j<BLOCK_WORDS;++j) tx[j]=-28000;
            analog_probe_block(rx,tx);
            for (int i=0;i<BLOCK_FRAMES;++i) {
                int frame=block*BLOCK_FRAMES+i;
                unsigned side=m==1?(frame/1024)%2:(m-3u)&1u;
                const volatile int16_t *row=latency_capture[frame/1024][frame%1024];
                assert(row[1]==rx[2*i] && row[2]==rx[2*i+1]);
                assert(!tx[2*i+1-side] && row[0]==tx[2*i+side]);
                assert(magnitude(row[0])<=8192);
                marker+=row[0]!=0;
            }
        }
        assert((m==1 && marker==8*126) || (m==2 && !marker) || (m>2 && marker>5000));
        assert(!analog_control.busy && analog_control.completed==m && analog_control.frames==8192);
        assert(analog_control.wet_peak==28000 && analog_control.adc_peak==30000);
        assert(analog_control.sequence==take+1);
        for (unsigned bad=0;bad<3;++bad) {
            analog_control.command=bad==0?0:(bad==1?key+9:1);
            memcpy(tx,rx,sizeof tx);
            analog_probe_block(rx,tx);
            for (int j=0;j<BLOCK_WORDS;++j) assert(!tx[j]);
        }
    }
    puts("PASS: isolated output, channel masks, 8 probe modes, rearm and idle mute");
}
