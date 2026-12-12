#include "audio_stream.h"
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
static unsigned expected_half, owners;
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

static unsigned words_until_reuse(unsigned half, uint32_t remaining)
{
    if (half == 0) return remaining <= BLOCK_WORDS ? remaining : 0;
    return remaining > BLOCK_WORDS ? remaining - BLOCK_WORDS : 0;
}

static void process_audio_half(int16_t *rx_ptr,int16_t *tx_ptr);

static void half_ready(unsigned half, unsigned owner)
{
    if (half != expected_half || (owners & owner)) {
        fault(STREAM_ORDER);
        return;
    }
    owners |= owner;
    if (owners != 3) return;
    owners = 0;
    expected_half ^= 1;
    if (!live) return;
    /* With both halves released and at least 32 frames of slack, neither
       DMA can touch this pair during the bounded block routine. */
    if (words_until_reuse(half, tx_dma.Instance->NDTR) < BLOCK_WORDS / 2 ||
        words_until_reuse(half, rx_dma.Instance->NDTR) < BLOCK_WORDS / 2) {
        fault(STREAM_LATE);
        return;
    }
    process_audio_half(rx_buf[half],tx_buf[half]);
}

static void process_audio_half(int16_t *rx_ptr,int16_t *tx_ptr)
{
    uint32_t start = DWT->CYCCNT;
    SCB_InvalidateDCache_by_Addr((uint32_t *)rx_ptr,HALF_BUF_BYTES);
    InputWindow *meter=&meter_windows[atomic_load_explicit(&meter_slot,memory_order_acquire)];
#ifdef SIGNATURE_BOARD_PROFILE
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
#ifdef PHASE1_LATENCY_TEST
    latency_probe(rx_ptr, tx_ptr);
#endif
#ifdef SIGNATURE_BOARD_PROFILE
    /* The diagnostic owns TX. Never feed the analog return back to the DAC. */
    latency_probe(rx_ptr,tx_ptr);
#endif
    SCB_CleanDCache_by_Addr((uint32_t *)tx_ptr,HALF_BUF_BYTES);
    uint32_t elapsed = DWT->CYCCNT - start;
    dsp_cpu_avg_pct += 0.05f * (elapsed*(100.0f/AUDIO_CYCLE_BUDGET)-dsp_cpu_avg_pct);
#ifdef SIGNATURE_BOARD_PROFILE
    unsigned mode=fx_engine_audible_mode();
    if (elapsed>signature_peak_cycles[mode]) signature_peak_cycles[mode]=elapsed;
#endif
    if (elapsed > max_block_cycles) max_block_cycles = elapsed;
    if (elapsed >= 144000U) fault(STREAM_LATE);
    ++processed_blocks;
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

void HAL_SAI_RxHalfCpltCallback(SAI_HandleTypeDef *h) { if (h == &rx) half_ready(0, 1); }
void HAL_SAI_RxCpltCallback(SAI_HandleTypeDef *h)     { if (h == &rx) half_ready(1, 1); }
void HAL_SAI_TxHalfCpltCallback(SAI_HandleTypeDef *h) { if (h == &tx) half_ready(0, 2); }
void HAL_SAI_TxCpltCallback(SAI_HandleTypeDef *h)     { if (h == &tx) half_ready(1, 2); }
void HAL_SAI_ErrorCallback(SAI_HandleTypeDef *h)      { (void)h; fault(STREAM_IO); }
void DMA2_Stream4_IRQHandler(void) { HAL_DMA_IRQHandler(&tx_dma); }
void DMA2_Stream7_IRQHandler(void) { HAL_DMA_IRQHandler(&rx_dma); }
void SAI2_IRQHandler(void)
{
    HAL_SAI_IRQHandler(&tx);
    HAL_SAI_IRQHandler(&rx);
}
