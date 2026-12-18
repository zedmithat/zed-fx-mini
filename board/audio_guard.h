#pragma once
#include "audio_block.h"

/* Ownership is serialized by the equal-priority RX and TX interrupts. */
enum { OWNER_RX=1, OWNER_TX=2, AUDIO_GUARD_CYCLES=144000 };
typedef enum {
    GUARD_OK, GUARD_WRONG_HALF, GUARD_DUPLICATE,
    GUARD_TX_SLACK, GUARD_RX_SLACK, GUARD_BOTH_SLACK, GUARD_CYCLES, GUARD_IO
} GuardReason;
typedef struct { unsigned expected_half, owners; } AudioGuard;

static inline GuardReason audio_order(AudioGuard guard,unsigned half,unsigned owner)
{
    if (half!=guard.expected_half) return GUARD_WRONG_HALF;
    return (guard.owners&owner)?GUARD_DUPLICATE:GUARD_OK;
}

static inline unsigned words_until_reuse(unsigned half,uint32_t remaining)
{
    if (remaining>RING_WORDS) return 0;
    if (!half) return remaining<=BLOCK_WORDS?remaining:0;
    return remaining>BLOCK_WORDS?remaining-BLOCK_WORDS:0;
}

static inline GuardReason audio_slack(unsigned half,uint32_t tx,uint32_t rx)
{
    unsigned late_tx=words_until_reuse(half,tx)<BLOCK_WORDS/2;
    unsigned late_rx=words_until_reuse(half,rx)<BLOCK_WORDS/2;
    if (late_tx) return late_rx?GUARD_BOTH_SLACK:GUARD_TX_SLACK;
    return late_rx?GUARD_RX_SLACK:GUARD_OK;
}

static inline GuardReason audio_elapsed(uint32_t cycles)
{
    return cycles>=AUDIO_GUARD_CYCLES?GUARD_CYCLES:GUARD_OK;
}

static inline const char *audio_guard_label(GuardReason why)
{
    switch (why) {
    case GUARD_WRONG_HALF: return "UNEXPECTED DMA HALF";
    case GUARD_DUPLICATE: return "DUPLICATE DMA EVENT";
    case GUARD_TX_SLACK: return "TX REUSE TOO SOON";
    case GUARD_RX_SLACK: return "RX REUSE TOO SOON";
    case GUARD_BOTH_SLACK: return "RX TX REUSE TOO SOON";
    case GUARD_CYCLES: return "BLOCK CYCLE LIMIT";
    case GUARD_IO: return "SAI OR DMA ERROR";
    default: return "";
    }
}
