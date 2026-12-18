#pragma once
#include "audio_guard.h"
#include <stdbool.h>

typedef enum {
    STREAM_OK, STREAM_CLOCK, STREAM_SAI, STREAM_DMA, STREAM_CODEC,
    STREAM_ORDER, STREAM_LATE, STREAM_IO, STREAM_STALLED
} StreamFault;

typedef struct {
    GuardReason reason;
    unsigned expected_half, previous_owners, observed_half, owner;
    uint32_t tx_ndtr, rx_ndtr, elapsed_cycles, completed_blocks;
    uint32_t tx_sr, rx_sr, dma_hisr, tx_error, rx_error;
} AudioFaultSnapshot;
extern volatile AudioFaultSnapshot audio_fault_snapshot;
extern volatile StreamFault stream_fault;
extern volatile uint32_t processed_blocks, max_block_cycles;
extern volatile float dsp_cpu_avg_pct;
bool audio_stream_start(void);
void audio_stream_stop(void);
InputWindow audio_take_window(void);
