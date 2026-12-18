#include "audio_recovery.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void recovery_test(void)
{
    AudioRecovery r={0};
    for (unsigned why=GUARD_OK;why<=GUARD_IO;++why)
        if (why!=GUARD_WRONG_HALF) assert(!resync_start(&r,(GuardReason)why,true));
    assert(!resync_start(&r,GUARD_WRONG_HALF,false));
    for (unsigned half=0;half<2;++half) for (unsigned owner=1;owner<=2;++owner) {
        r=(AudioRecovery){0};
        assert(resync_start(&r,GUARD_WRONG_HALF,true));
        /* Replay the other IRQ from the interrupted pair, with insufficient slack. */
        assert(resync_step(&r,half^1u,owner,30,34)==SYNC_WAIT);
        unsigned first=120+128*half,second=120+128*(half^1u);
        assert(resync_step(&r,half,owner,first,first+4)==SYNC_WAIT);
        assert(resync_step(&r,half,3-owner,first,first+4)==SYNC_MUTE);
        assert(resync_step(&r,half^1u,3-owner,second,second+4)==SYNC_WAIT);
        assert(resync_step(&r,half^1u,owner,second,second+4)==SYNC_READY);
        assert(r.pair.expected_half==half && !r.pair.owners && r.fade==512);
        assert(!resync_start(&r,GUARD_WRONG_HALF,true));
        int16_t pcm[BLOCK_WORDS];
        for (int block=0;block<8;++block) {
            for (int i=0;i<BLOCK_WORDS;i+=2) { pcm[i]=16384; pcm[i+1]=-16384; }
            resync_fade(&r,pcm);
            for (int i=0;i<BLOCK_FRAMES;++i) {
                int want=32*(block*BLOCK_FRAMES+i+1);
                assert(pcm[i*2]==want && pcm[i*2+1]==-want);
            }
        }
        assert(!r.fade);
    }
    AudioRecovery base={0};
    assert(resync_start(&base,GUARD_WRONG_HALF,true));
    assert(resync_step(&base,0,OWNER_TX,120,124)==SYNC_WAIT);
    r=base;
    assert(resync_step(&r,0,OWNER_TX,120,124)==SYNC_REJECT);
    r=base;
    assert(resync_step(&r,0,OWNER_RX,63,64)==SYNC_LATE);
    r=base;
    assert(resync_step(&r,0,OWNER_RX,80,97)==SYNC_REJECT);
    r=base;
    assert(resync_step(&r,0,OWNER_RX,80,96)==SYNC_MUTE);
    assert(resync_step(&r,0,OWNER_RX,80,96)==SYNC_REJECT);
    r=base;
    for (unsigned i=1;i<6;++i)
        assert(resync_step(&r,i%2,OWNER_RX,120,120)==(i==5?SYNC_REJECT:SYNC_WAIT));
}

int main(void)
{
    for (unsigned half=0;half<2;++half) {
        for (unsigned owner=OWNER_RX;owner<=OWNER_TX;++owner) {
            AudioGuard g={half,0};
            assert(audio_order(g,half,owner)==GUARD_OK);
            g.owners=owner;
            assert(audio_order(g,half,owner)==GUARD_DUPLICATE);
            assert(audio_order(g,half,3u-owner)==GUARD_OK);
            assert(audio_order(g,1u-half,3u-owner)==GUARD_WRONG_HALF);
        }
        unsigned lo=64+half*128,hi=128+half*128;
        for (unsigned t=0;t<=257;++t) for (unsigned r=0;r<=257;++r) {
            int tx=t>=lo && t<=hi,rx=r>=lo && r<=hi;
            GuardReason expect=tx?(rx?GUARD_OK:GUARD_RX_SLACK):(rx?GUARD_TX_SLACK:GUARD_BOTH_SLACK);
            assert(audio_slack(half,t,r)==expect);
        }
    }
    assert(audio_elapsed(143999)==GUARD_OK);
    assert(audio_elapsed(144000)==GUARD_CYCLES);
    assert(audio_elapsed(288000)==GUARD_CYCLES);
    for (unsigned i=GUARD_WRONG_HALF;i<=GUARD_IO;++i)
        assert(strlen(audio_guard_label((GuardReason)i))<=20);
    recovery_test();
    puts("PASS: bounded resync, two-half priming and fade");
    puts("PASS: DMA ownership, 133128 NDTR cases and 144000-cycle guard");
}
