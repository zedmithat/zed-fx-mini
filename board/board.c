#include "board.h"
#include "stm32746g_discovery_lcd.h"
#include <string.h>

extern SDRAM_HandleTypeDef sdramHandle;
extern LTDC_HandleTypeDef hLtdcHandler;
extern char __sdram_bss_start[], __sdram_bss_end[];
static volatile uint32_t sdram_probe[256] __attribute__((section(".sdram_bss"), aligned(32)));
volatile uint32_t board_stage;

void SysTick_Handler(void) { HAL_IncTick(); }

static bool clock_init(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 25;
    osc.PLL.PLLN = 432;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = 9;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK || HAL_PWREx_ActivateOverDrive() != HAL_OK)
        return false;
    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV4;
    clk.APB2CLKDivider = RCC_HCLK_DIV2;
    return HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_7) == HAL_OK && SystemCoreClock == 216000000;
}

static bool sdram_init(void)
{
    sdramHandle.Instance = FMC_SDRAM_DEVICE;
    sdramHandle.Init = (FMC_SDRAM_InitTypeDef){
        .SDBank = FMC_SDRAM_BANK1, .ColumnBitsNumber = FMC_SDRAM_COLUMN_BITS_NUM_8,
        .RowBitsNumber = FMC_SDRAM_ROW_BITS_NUM_12, .MemoryDataWidth = SDRAM_MEMORY_WIDTH,
        .InternalBankNumber = FMC_SDRAM_INTERN_BANKS_NUM_4, .CASLatency = FMC_SDRAM_CAS_LATENCY_2,
        .WriteProtection = FMC_SDRAM_WRITE_PROTECTION_DISABLE, .SDClockPeriod = FMC_SDRAM_CLOCK_PERIOD_3,
        .ReadBurst = FMC_SDRAM_RBURST_ENABLE, .ReadPipeDelay = FMC_SDRAM_RPIPE_DELAY_0
    };
    FMC_SDRAM_TimingTypeDef timing = {
        .LoadToActiveDelay = 2, .ExitSelfRefreshDelay = 7, .SelfRefreshTime = 4,
        .RowCycleDelay = 7, .WriteRecoveryTime = 2, .RPDelay = 2, .RCDDelay = 2
    };
    BSP_SDRAM_MspInit(&sdramHandle, NULL);
    if (HAL_SDRAM_Init(&sdramHandle, &timing) != HAL_OK) return false;
    BSP_SDRAM_Initialization_sequence(1105); /* 72 MHz * 64 ms / 4096 - 20 */
    return (FMC_Bank5_6->SDRTR & FMC_SDRTR_COUNT) == (1105U << FMC_SDRTR_COUNT_Pos);
}

static void MPU_Config(void)
{
    MPU_Region_InitTypeDef region = {
        .Enable = MPU_REGION_ENABLE, .Number = MPU_REGION_NUMBER0,
        .BaseAddress = 0xC0000000, .Size = MPU_REGION_SIZE_8MB,
        .AccessPermission = MPU_REGION_FULL_ACCESS, .TypeExtField = MPU_TEX_LEVEL1,
        .IsShareable = MPU_ACCESS_NOT_SHAREABLE, .DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE,
        .IsCacheable = MPU_ACCESS_CACHEABLE, .IsBufferable = MPU_ACCESS_BUFFERABLE
    };
    HAL_MPU_Disable();
    HAL_MPU_ConfigRegion(&region);
    region.Number = MPU_REGION_NUMBER1;
    region.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    region.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    region.IsShareable = MPU_ACCESS_SHAREABLE;
    region.BaseAddress = 0x20010000;
    region.Size = MPU_REGION_SIZE_1KB;
    HAL_MPU_ConfigRegion(&region);
    /* Normal uncached framebuffer for CPU and DMA2D writers (ES0290). */
    region.Number = MPU_REGION_NUMBER2;
    region.BaseAddress = 0xC0000000;
    region.Size = MPU_REGION_SIZE_2MB;
    HAL_MPU_ConfigRegion(&region);
#ifdef SIGNATURE_BOARD_PROFILE
    region.Number=MPU_REGION_NUMBER3;
    region.BaseAddress=0x20040000;
    region.Size=MPU_REGION_SIZE_64KB;
    region.SubRegionDisable=0;
    region.IsCacheable=MPU_ACCESS_NOT_CACHEABLE;
    region.IsShareable=MPU_ACCESS_SHAREABLE;
    region.IsBufferable=MPU_ACCESS_NOT_BUFFERABLE;
    HAL_MPU_ConfigRegion(&region);
#endif
#ifdef CDJ_LINK_MONITOR
    /* SRAM2 inherits normal, shareable, uncached, non-executable attributes. */
    region.Number = MPU_REGION_NUMBER4;
    region.BaseAddress = 0x2004C000;
    region.Size = MPU_REGION_SIZE_16KB;
    HAL_MPU_ConfigRegion(&region);
#endif
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

bool board_init(void)
{
    HAL_Init();
    BSP_LED_Init(LED1);
    board_stage = 1;
    if (!clock_init()) return false;
    board_stage = 2;
    if (!sdram_init()) return false;
    MPU_Config();
    SCB_EnableICache();
    SCB_EnableDCache();
    /* Fading IIR tails below the normal float range are inaudible. Apply
       flush-to-zero to both foreground and new exception FP contexts. */
    FPU->FPDSCR |= (FPU_FPDSCR_FZ_Msk | FPU_FPDSCR_DN_Msk);
    __set_FPSCR(__get_FPSCR() | (FPU_FPDSCR_FZ_Msk | FPU_FPDSCR_DN_Msk));
    __DSB();
    __ISB();
    board_stage = 3;
    for (unsigned i = 0; i < 256; ++i) sdram_probe[i] = 0xA55A0000U ^ i;
    SCB_CleanInvalidateDCache_by_Addr((uint32_t *)sdram_probe,sizeof sdram_probe);
    for (unsigned i = 0; i < 256; ++i)
        if (sdram_probe[i] != (0xA55A0000U ^ i)) return false;
    memset(__sdram_bss_start, 0, (uintptr_t)__sdram_bss_end - (uintptr_t)__sdram_bss_start);
    board_stage = 4;
    if (BSP_LCD_Init() != LCD_OK || HAL_LTDC_GetState(&hLtdcHandler) != HAL_LTDC_STATE_READY)
        return false;
    BSP_LCD_LayerDefaultInit(0, (uint32_t)&__framebuffer);
    BSP_LCD_SelectLayer(0);
    BSP_LCD_DisplayOn();
    HAL_NVIC_SetPriority(LTDC_IRQn, 8, 0);
    HAL_NVIC_SetPriority(LTDC_ER_IRQn, 8, 0);
    HAL_NVIC_SetPriority(DMA2D_IRQn, 8, 0);
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR = 0xC5ACCE55;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    board_stage = 5;
    return true;
}
