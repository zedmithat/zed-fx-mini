#pragma once
#include "audio_guard.h"
#include <stdbool.h>

enum { RESYNC_MAX_EVENTS=6, RESYNC_MAX_SKEW=16, RESYNC_FADE=512 };
typedef enum { SYNC_NORMAL, SYNC_SEEK, SYNC_PRIME } SyncPhase;
typedef enum { SYNC_WAIT, SYNC_MUTE, SYNC_READY, SYNC_REJECT, SYNC_LATE } SyncResult;
typedef struct {
    SyncPhase phase;
    AudioGuard pair;
    unsigned events, fade;
    bool attempted;
} AudioRecovery;

/* One attempt per boot. Never reinterpret a duplicate, late block or IO fault. */
static inline bool resync_start(AudioRecovery *r,GuardReason why,bool running)
{
    if (!running || r->attempted || why!=GUARD_WRONG_HALF) return false;
    *r=(AudioRecovery){.phase=SYNC_SEEK,.attempted=true};
    return true;
}

/* Discard the offending IRQ. Reacquire ownership from fresh callbacks only. */
static inline SyncResult resync_step(AudioRecovery *r,unsigned half,unsigned owner,
                                     uint32_t tx,uint32_t rx)
{
    if (r->phase==SYNC_NORMAL || ++r->events>RESYNC_MAX_EVENTS) return SYNC_REJECT;
    if (r->phase==SYNC_SEEK && (!r->pair.owners || half!=r->pair.expected_half)) {
        r->pair=(AudioGuard){half,0};
    }
    if (audio_order(r->pair,half,owner)!=GUARD_OK) return SYNC_REJECT;
    r->pair.owners|=owner;
    if (r->pair.owners!=(OWNER_RX|OWNER_TX))
        return r->events==RESYNC_MAX_EVENTS?SYNC_REJECT:SYNC_WAIT;
    if (audio_slack(half,tx,rx)!=GUARD_OK) return SYNC_LATE;
    if ((tx>rx?tx-rx:rx-tx)>RESYNC_MAX_SKEW) return SYNC_REJECT;
    r->pair=(AudioGuard){half^1u,0};
    if (r->phase==SYNC_SEEK) {
        if (r->events>RESYNC_MAX_EVENTS-2) return SYNC_REJECT;
        r->phase=SYNC_PRIME;
        return SYNC_MUTE;
    }
    r->phase=SYNC_NORMAL;
    r->fade=RESYNC_FADE;
    return SYNC_READY;
}

static inline void resync_fade(AudioRecovery *r,int16_t *pcm)
{
    for (unsigned i=0;i<BLOCK_FRAMES && r->fade;++i) {
        int gain=RESYNC_FADE-(int)--r->fade;
        pcm[2*i]=(int16_t)(pcm[2*i]*gain/RESYNC_FADE);
        pcm[2*i+1]=(int16_t)(pcm[2*i+1]*gain/RESYNC_FADE);
    }
}
