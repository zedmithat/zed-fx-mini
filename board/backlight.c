#include "backlight.h"
#include "stm32746g_discovery_lcd.h"

/* PK3 drives STLD40D EN and has no timer output. TIM1_UP clocks four
   atomic writes to GPIOK per 400 Hz period. No timer or DMA interrupt.
   The immutable pattern lives in the loaded image, outside DTCM. */
static const uint32_t backlight_pattern[4] __attribute__((aligned(32))) = {
    LCD_BL_CTRL_PIN, (uint32_t)LCD_BL_CTRL_PIN << 16, 0, 0
};

void backlight_dim(bool dim)
{
    DMA_Stream_TypeDef *stream=DMA2_Stream5;
    if (!dim) {
        TIM1->DIER=0;
        TIM1->CR1=0;
        stream->CR &= ~DMA_SxCR_EN;
        /* Let the last single transfer finish before forcing PK3 high. */
        for (unsigned n=0; n<1024 && (stream->CR & DMA_SxCR_EN); ++n) __NOP();
        LCD_BL_CTRL_GPIO_PORT->BSRR=LCD_BL_CTRL_PIN;
        __HAL_RCC_TIM1_CLK_DISABLE();
        return;
    }
    __HAL_RCC_DMA2_CLK_ENABLE();
    __HAL_RCC_TIM1_CLK_ENABLE();
    TIM1->CR1=0;
    TIM1->DIER=0;
    TIM1->PSC=215;  /* APB2 timer clock 216 MHz -> 1 MHz. */
    TIM1->ARR=624;
    TIM1->EGR=TIM_EGR_UG;
    TIM1->SR=0;
    /* Only stream 5 flags. SAI2 owns streams 4 and 7 at very high priority. */
    DMA2->HIFCR=DMA_HIFCR_CFEIF5 | DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CTEIF5 |
                DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTCIF5;
    stream->PAR=(uint32_t)&LCD_BL_CTRL_GPIO_PORT->BSRR;
    stream->M0AR=(uint32_t)backlight_pattern;
    stream->NDTR=4;
    stream->FCR=0;
    stream->CR=DMA_CHANNEL_6 | DMA_MEMORY_TO_PERIPH | DMA_PDATAALIGN_WORD |
               DMA_MDATAALIGN_WORD | DMA_MINC_ENABLE | DMA_CIRCULAR | DMA_PRIORITY_LOW;
    stream->CR |= DMA_SxCR_EN;
    TIM1->DIER=TIM_DIER_UDE;
    TIM1->CR1=TIM_CR1_CEN;
}
