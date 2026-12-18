#include "audio_stream.h"
#include "audio_recovery.h"
#include "line_codec.h"
#include "stm32f7xx_hal.h"
#include <string.h>
#include <stdatomic.h>
#ifdef SIGNATURE_BOARD_PROFILE
#include "signature_profile.h"
#include "latency_probe.h"
#endif
#ifdef XONE_AUTO_TEMPO
#include "auto_tempo.h"
#endif
#ifdef XONE_DUB_DELAY
#include "fx_engine.h"
#endif
#ifdef PHASE1_LATENCY_TEST
#include "latency_probe.h"
#endif

static SAI_HandleTypeDef tx, rx;
static DMA_HandleTypeDef tx_dma, rx_dma;
static int16_t rx_buf[2][BLOCK_WORDS] __attribute__((section(".audio_dma.rx"),aligned(32)));
static int16_t tx_buf[2][BLOCK_WORDS] __attribute__((section(".audio_dma.tx"),aligned(32)));
enum { HALF_BUF_BYTES=sizeof(rx_buf[0]), AUDIO_CYCLE_BUDGET=216000000 / AUDIO_RATE * BLOCK_FRAMES };
_Static_assert(HALF_BUF_BYTES==256 && sizeof(tx_buf)==512, "Unexpected DMA geometry");
volatile float dsp_cpu_avg_pct;
static InputWindow meter_windows[2];
static atomic_uint meter_slot;
static AudioGuard guard;
static AudioRecovery recovery;
static volatile struct {
    uint32_t attempts, muted_halves, successes, at_block, expected, observed, owner, tx_left, rx_left;
} resync_log;
volatile AudioFaultSnapshot audio_fault_snapshot;
_Static_assert(AUDIO_GUARD_CYCLES*2==AUDIO_CYCLE_BUDGET,"Check the DMA reuse deadline");
static volatile bool live;
volatile StreamFault stream_fault;
volatile uint32_t processed_blocks, max_block_cycles;

static void fault(StreamFault reason)
{
    if (stream_fault == STREAM_OK) stream_fault = reason;
    live = false;
    HAL_NVIC_DisableIRQ(SAI2_IRQn);
    HAL_NVIC_DisableIRQ(DMA2_Stream4_IRQn);
    HAL_NVIC_DisableIRQ(DMA2_Stream7_IRQn);
}

static bool sai_config(void)
{
    RCC_PeriphCLKInitTypeDef clock;
    HAL_RCCEx_GetPeriphCLKConfig(&clock);
    clock.PeriphClockSelection = RCC_PERIPHCLK_SAI2;
    clock.Sai2ClockSelection = RCC_SAI2CLKSOURCE_PLLI2S;
    clock.PLLI2S.PLLI2SN = 344;
    clock.PLLI2S.PLLI2SQ = 7;
    clock.PLLI2SDivQ = 1;
    if (HAL_RCCEx_PeriphCLKConfig(&clock) != HAL_OK) {
        fault(STREAM_CLOCK);
        return false;
    }
    __HAL_RCC_SAI2_CLK_ENABLE();
    __HAL_RCC_GPIOI_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    GPIO_InitTypeDef pins = {
        .Pin = GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7,
        .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_VERY_HIGH, .Alternate = GPIO_AF10_SAI2
    };
    HAL_GPIO_Init(GPIOI, &pins);
    pins.Pin = GPIO_PIN_10;
    HAL_GPIO_Init(GPIOG, &pins);
    tx.Instance = SAI2_Block_A;
    tx.Init = (SAI_InitTypeDef){
        .AudioMode = SAI_MODEMASTER_TX, .Synchro = SAI_ASYNCHRONOUS,
        .OutputDrive = SAI_OUTPUTDRIVE_ENABLED, .FIFOThreshold = SAI_FIFOTHRESHOLD_1QF,
        .AudioFrequency = SAI_AUDIO_FREQUENCY_48K, .DataSize = SAI_DATASIZE_16,
        .ClockStrobing = SAI_CLOCKSTROBING_RISINGEDGE, .Protocol = SAI_FREE_PROTOCOL,
        .FirstBit = SAI_FIRSTBIT_MSB, .NoDivider = SAI_MASTERDIVIDER_ENABLED
    };
    tx.FrameInit = (SAI_FrameInitTypeDef){
        .FrameLength = 64, .ActiveFrameLength = 32, .FSDefinition = SAI_FS_CHANNEL_IDENTIFICATION,
        .FSPolarity = SAI_FS_ACTIVE_LOW, .FSOffset = SAI_FS_BEFOREFIRSTBIT
    };
    tx.SlotInit = (SAI_SlotInitTypeDef){
        .SlotSize = SAI_SLOTSIZE_16B, .SlotNumber = 4, .SlotActive = SAI_SLOTACTIVE_0 | SAI_SLOTACTIVE_2
    };
    rx.Instance = SAI2_Block_B;
    rx.Init = tx.Init;
    rx.Init.AudioMode = SAI_MODESLAVE_RX;
    rx.Init.Synchro = SAI_SYNCHRONOUS;
    rx.Init.OutputDrive = SAI_OUTPUTDRIVE_DISABLED;
    rx.FrameInit = tx.FrameInit;
    rx.SlotInit = tx.SlotInit;
    if (HAL_SAI_Init(&tx) != HAL_OK || HAL_SAI_Init(&rx) != HAL_OK) {
        fault(STREAM_SAI);
        return false;
    }
    return true;
}

static bool dma_config(void)
{
    __HAL_RCC_DMA2_CLK_ENABLE();
    tx_dma.Instance = DMA2_Stream4;
    tx_dma.Init = (DMA_InitTypeDef){
        .Channel = DMA_CHANNEL_3, .Direction = DMA_MEMORY_TO_PERIPH, .MemInc = DMA_MINC_ENABLE,
        .PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD, .MemDataAlignment = DMA_MDATAALIGN_HALFWORD,
        .Mode = DMA_CIRCULAR, .Priority = DMA_PRIORITY_VERY_HIGH, .FIFOMode = DMA_FIFOMODE_ENABLE,
        .FIFOThreshold = DMA_FIFO_THRESHOLD_FULL, .MemBurst = DMA_MBURST_SINGLE, .PeriphBurst = DMA_PBURST_SINGLE
    };
    rx_dma.Instance = DMA2_Stream7;
    rx_dma.Init = tx_dma.Init;
    rx_dma.Init.Channel = DMA_CHANNEL_0;
    rx_dma.Init.Direction = DMA_PERIPH_TO_MEMORY;
    __HAL_LINKDMA(&tx, hdmatx, tx_dma);
    __HAL_LINKDMA(&rx, hdmarx, rx_dma);
    if (HAL_DMA_Init(&tx_dma) != HAL_OK || HAL_DMA_Init(&rx_dma) != HAL_OK) return false;
    const IRQn_Type irqs[] = { DMA2_Stream4_IRQn, DMA2_Stream7_IRQn, SAI2_IRQn };
    for (unsigned i = 0; i < sizeof irqs / sizeof *irqs; ++i) {
        HAL_NVIC_SetPriority(irqs[i], 1, 0);
        HAL_NVIC_EnableIRQ(irqs[i]);
    }
    return true;
}

bool audio_stream_start(void)
{
#ifdef SIGNATURE_BOARD_PROFILE
    signature_profile_init();
#endif
#ifdef XONE_AUTO_TEMPO
    auto_tempo_init();
#endif
#ifdef XONE_DUB_DELAY
    fx_engine_init();
#endif
    memset(tx_buf, 0, sizeof tx_buf);
    SCB_CleanDCache_by_Addr((uint32_t *)tx_buf,sizeof tx_buf);
    SCB_InvalidateDCache_by_Addr((uint32_t *)rx_buf,sizeof rx_buf);
    __DSB();
    if (!sai_config()) return false;
    if (!dma_config() ||
        HAL_SAI_Receive_DMA(&rx, (uint8_t *)rx_buf, RING_WORDS) != HAL_OK ||
        HAL_SAI_Transmit_DMA(&tx, (uint8_t *)tx_buf, RING_WORDS) != HAL_OK) {
        fault(STREAM_DMA);
        return false;
    }
    /* MCLK is running; continue sending silence during analog bias startup. */
    if (!line_codec_start()) {
        fault(STREAM_CODEC);
        return false;
    }
    live = true;
    return stream_fault == STREAM_OK;
}

void audio_stream_stop(void)
{
    live = false;
    HAL_NVIC_DisableIRQ(SAI2_IRQn);
    HAL_NVIC_DisableIRQ(DMA2_Stream4_IRQn);
    HAL_NVIC_DisableIRQ(DMA2_Stream7_IRQn);
    /* Soft mute while the master still supplies clocks to the codec. */
    if (tx.Instance && stream_fault != STREAM_CLOCK && stream_fault != STREAM_SAI &&
        stream_fault != STREAM_DMA) line_codec_mute();
    if (tx.hdmatx) HAL_SAI_DMAStop(&tx);
    if (rx.hdmarx) HAL_SAI_DMAStop(&rx);
}

/* Freeze the first error before stopping the stream. No live SWD polling needed. */
static void record_fault(StreamFault code,GuardReason reason,AudioGuard before,
                         unsigned half,unsigned owner,uint32_t tx_left,uint32_t rx_left,
                         uint32_t elapsed)
{
    if (stream_fault!=STREAM_OK) return;
    audio_fault_snapshot=(AudioFaultSnapshot){
        .reason=reason,.expected_half=before.expected_half,.previous_owners=before.owners,
        .observed_half=half,.owner=owner,.tx_ndtr=tx_left,.rx_ndtr=rx_left,
        .elapsed_cycles=elapsed,.completed_blocks=processed_blocks,
        .tx_sr=SAI2_Block_A->SR,.rx_sr=SAI2_Block_B->SR,.dma_hisr=DMA2->HISR,
        .tx_error=tx.ErrorCode,.rx_error=rx.ErrorCode
    };
    fault(code);
}

static uint32_t process_audio_half(int16_t *rx_ptr,int16_t *tx_ptr,uint32_t start);

static bool stream_io_error(void)
{
    return tx.ErrorCode || rx.ErrorCode || tx_dma.ErrorCode || rx_dma.ErrorCode ||
           ((SAI2_Block_A->SR|SAI2_Block_B->SR)&SAI_xSR_OVRUDR) ||
           (DMA2->HISR&(DMA_HISR_TEIF4|DMA_HISR_TEIF7|DMA_HISR_DMEIF4|DMA_HISR_DMEIF7|
                        DMA_HISR_FEIF4|DMA_HISR_FEIF7));
}

static void recover_half(unsigned half,unsigned owner)
{
    uint32_t start=DWT->CYCCNT;
    uint32_t tx_left=DMA2_Stream4->NDTR,rx_left=DMA2_Stream7->NDTR;
    AudioGuard before=recovery.pair;
    if (!live || stream_io_error()) {
        record_fault(STREAM_IO,GUARD_IO,before,half,owner,tx_left,rx_left,0);
        return;
    }
    SyncResult result=resync_step(&recovery,half,owner,tx_left,rx_left);
    if (result==SYNC_WAIT) return;
    if (result==SYNC_REJECT || result==SYNC_LATE) {
        GuardReason why=audio_order(before,half,owner);
        if (why==GUARD_OK) why=GUARD_WRONG_HALF;
        if (result==SYNC_LATE) why=audio_slack(half,tx_left,rx_left);
        record_fault(result==SYNC_LATE?STREAM_LATE:STREAM_ORDER,why,before,half,owner,
                     tx_left,rx_left,0);
        return;
    }
    /* Clear only a proven idle half, never the complete live ring. */
    memset(tx_buf[half],0,HALF_BUF_BYTES);
    SCB_CleanDCache_by_Addr((uint32_t *)tx_buf[half],HALF_BUF_BYTES);
    uint32_t elapsed=DWT->CYCCNT-start;
    if (audio_elapsed(elapsed)!=GUARD_OK) {
        record_fault(STREAM_LATE,GUARD_CYCLES,before,half,owner,tx_left,rx_left,elapsed);
        return;
    }
    ++resync_log.muted_halves;
    if (result==SYNC_READY) {
        guard=recovery.pair;
        ++resync_log.successes;
    }
}

static void half_ready(unsigned half,unsigned owner)
{
    if (stream_fault!=STREAM_OK) return;
    if (recovery.phase!=SYNC_NORMAL) {
        recover_half(half,owner);
        return;
    }
#ifdef TEST_DMA_RESYNC
#if !defined(SIGNATURE_BOARD_PROFILE) || !defined(VECT_TAB_SRAM) || !defined(XONE_CLUB_UI)
#error DMA fault injection is allowed only in the muted SRAM Club profile
#endif
    if (!guard.owners && processed_blocks==256 && !recovery.attempted)
        guard.expected_half^=1u;
#endif
    AudioGuard before=guard;
    GuardReason why=audio_order(before,half,owner);
    if (why!=GUARD_OK) {
        uint32_t t=DMA2_Stream4->NDTR,r=DMA2_Stream7->NDTR;
        if (stream_io_error()) {
            record_fault(STREAM_IO,GUARD_IO,before,half,owner,t,r,0);
        } else if (resync_start(&recovery,why,live)) {
            ++resync_log.attempts;
            resync_log.at_block=processed_blocks;
            resync_log.expected=before.expected_half;
            resync_log.observed=half;
            resync_log.owner=owner;
            resync_log.tx_left=t;
            resync_log.rx_left=r;
        } else {
            record_fault(STREAM_ORDER,why,before,half,owner,t,r,0);
        }
        return;
    }
    guard.owners|=owner;
    if (guard.owners!=(OWNER_RX|OWNER_TX)) return;
    guard.owners=0;
    guard.expected_half^=1;
    if (!live) return;
    /* Capture the two counters once. The deadline includes this preflight. */
    uint32_t start=DWT->CYCCNT;
    uint32_t tx_left=tx_dma.Instance->NDTR,rx_left=rx_dma.Instance->NDTR;
    why=audio_slack(half,tx_left,rx_left);
    if (why!=GUARD_OK) {
        record_fault(STREAM_LATE,why,before,half,owner,tx_left,rx_left,0);
        return;
    }
    uint32_t elapsed=process_audio_half(rx_buf[half],tx_buf[half],start);
    if (audio_elapsed(elapsed)!=GUARD_OK)
        record_fault(STREAM_LATE,GUARD_CYCLES,before,half,owner,tx_left,rx_left,elapsed);
    ++processed_blocks;
}

static uint32_t process_audio_half(int16_t *rx_ptr,int16_t *tx_ptr,uint32_t start)
{
    SCB_InvalidateDCache_by_Addr((uint32_t *)rx_ptr,HALF_BUF_BYTES);
    InputWindow *meter=&meter_windows[atomic_load_explicit(&meter_slot,memory_order_acquire)];
#if defined(SIGNATURE_BOARD_PROFILE) && !defined(TEST_ANALOG_LOOP)
    const int16_t *source=signature_signal;
#else
    const int16_t *source=rx_ptr;
#endif
#ifdef XONE_AUTO_TEMPO
    auto_tempo_input(source);
#endif
#ifdef XONE_DUB_DELAY
    fx_engine_process_metered(source,tx_ptr,meter);
#else
    audio_process_block(source, tx_ptr, meter);
#endif
    if (recovery.fade) resync_fade(&recovery,tx_ptr);
#ifdef PHASE1_LATENCY_TEST
    latency_probe(rx_ptr, tx_ptr);
#endif
#ifdef TEST_ANALOG_LOOP
    analog_probe_block(rx_ptr,tx_ptr);
#elif defined(SIGNATURE_BOARD_PROFILE)
    /* The diagnostic owns TX. Never feed the analog return back to the DAC. */
    latency_probe(rx_ptr,tx_ptr);
#endif
    SCB_CleanDCache_by_Addr((uint32_t *)tx_ptr,HALF_BUF_BYTES);
    uint32_t elapsed = DWT->CYCCNT - start;
    dsp_cpu_avg_pct += 0.05f * (elapsed*(100.0f/AUDIO_CYCLE_BUDGET)-dsp_cpu_avg_pct);
#ifdef SIGNATURE_BOARD_PROFILE
#ifdef XONE_CLUB_UI
    unsigned pair=pair_index;
    if (pair<PROFILE_CASES) {
        if (elapsed>pair_peaks[pair]) pair_peaks[pair]=elapsed;
        ++pair_blocks[pair];
    }
#else
    unsigned mode=fx_engine_audible_mode();
    if (elapsed>signature_peak_cycles[mode]) signature_peak_cycles[mode]=elapsed;
#endif
#endif
    if (elapsed > max_block_cycles) max_block_cycles = elapsed;
    return elapsed;
}

InputWindow audio_take_window(void)
{
    /* Single foreground consumer flips slots. A preempting ISR finishes
       before the foreground can read the detached window. */
    unsigned old=atomic_load_explicit(&meter_slot,memory_order_relaxed);
    meter_windows[old^1u]=(InputWindow){0};
    atomic_store_explicit(&meter_slot,old^1u,memory_order_seq_cst);
    return meter_windows[old];
}

void HAL_SAI_RxHalfCpltCallback(SAI_HandleTypeDef *h) { if (h == &rx) half_ready(0, OWNER_RX); }
void HAL_SAI_RxCpltCallback(SAI_HandleTypeDef *h)     { if (h == &rx) half_ready(1, OWNER_RX); }
void HAL_SAI_TxHalfCpltCallback(SAI_HandleTypeDef *h) { if (h == &tx) half_ready(0, OWNER_TX); }
void HAL_SAI_TxCpltCallback(SAI_HandleTypeDef *h)     { if (h == &tx) half_ready(1, OWNER_TX); }
void HAL_SAI_ErrorCallback(SAI_HandleTypeDef *h)
{
    record_fault(STREAM_IO,GUARD_IO,guard,2,h==&rx?OWNER_RX:OWNER_TX,
                 DMA2_Stream4->NDTR,DMA2_Stream7->NDTR,0);
}
void DMA2_Stream4_IRQHandler(void) { HAL_DMA_IRQHandler(&tx_dma); }
void DMA2_Stream7_IRQHandler(void) { HAL_DMA_IRQHandler(&rx_dma); }
void SAI2_IRQHandler(void)
{
    HAL_SAI_IRQHandler(&tx);
    HAL_SAI_IRQHandler(&rx);
}
