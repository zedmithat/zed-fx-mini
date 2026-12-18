#include "cdj_ethernet.h"
#include "stm32f7xx_hal.h"
#include "lan8742.h"
#include <string.h>

/* Keep the HAL's chained descriptors, but arm RX only. No IP stack, TX or IRQ. */
enum { RX_BYTES = 1536, RX_BUDGET = 4, PHY_POLL_MS = 200 };
typedef struct {
    uint8_t data[ETH_RX_DESC_CNT][RX_BYTES];
    ETH_DMADescTypeDef rx[ETH_RX_DESC_CNT];
    ETH_DMADescTypeDef tx[ETH_TX_DESC_CNT];
} EthernetRing;
_Static_assert(sizeof(EthernetRing) <= 16384, "Ethernet ring must fit in SRAM2");
static EthernetRing ring __attribute__((section(".eth_dma"), aligned(32)));
static ETH_HandleTypeDef mac;
static lan8742_Object_t phy;
static bool ready;
static int32_t mode;
static uint32_t last_poll, last_phy, next_rx, frames_at_link;
DjLink cdj_link;

void HAL_ETH_MspInit(ETH_HandleTypeDef *handle)
{
    (void)handle;
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    GPIO_InitTypeDef gpio = { .Speed = GPIO_SPEED_FREQ_HIGH, .Mode = GPIO_MODE_AF_PP,
        .Pull = GPIO_NOPULL, .Alternate = GPIO_AF11_ETH };
    gpio.Pin = GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5;
    HAL_GPIO_Init(GPIOC, &gpio);
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14;
    HAL_GPIO_Init(GPIOG, &gpio);
    __HAL_RCC_ETH_CLK_ENABLE();
}

static int32_t phy_read(uint32_t addr, uint32_t reg, uint32_t *value)
{
    return HAL_ETH_ReadPHYRegister(&mac, addr, reg, value) == HAL_OK ? 0 : -1;
}

static int32_t phy_write(uint32_t addr, uint32_t reg, uint32_t value)
{
    return HAL_ETH_WritePHYRegister(&mac, addr, reg, value) == HAL_OK ? 0 : -1;
}

static int32_t phy_tick(void) { return (int32_t)HAL_GetTick(); }

void cdj_ethernet_init(void)
{
    static uint8_t address[6] = {0x02,0x5a,0x45,0x44,0x02,0x01};
    lan8742_IOCtx_t io = { .ReadReg = phy_read, .WriteReg = phy_write, .GetTick = phy_tick };
    cdj_link.status = DJ_ETH_ERROR;
    memset(&ring, 0, sizeof ring);
    mac.Instance = ETH;
    mac.Init.MACAddr = address;
    mac.Init.MediaInterface = HAL_ETH_RMII_MODE;
    mac.Init.TxDesc = ring.tx;
    mac.Init.RxDesc = ring.rx;
    mac.Init.RxBuffLen = RX_BYTES;
    if (HAL_ETH_Init(&mac) != HAL_OK) return;
    HAL_ETH_SetMDIOClockRange(&mac);
    if (LAN8742_RegisterBusIO(&phy, &io) != LAN8742_STATUS_OK ||
        LAN8742_Init(&phy) != LAN8742_STATUS_OK || phy.DevAddr > 1u)
        return;

    for (unsigned i = 0; i < ETH_RX_DESC_CNT; ++i) {
        ring.rx[i].DESC1 = RX_BYTES | ETH_DMARXDESC_RCH | ETH_DMARXDESC_DIC;
        ring.rx[i].DESC2 = (uint32_t)ring.data[i];
    }
    __DMB();
    ready = true;
    last_phy = HAL_GetTick() - PHY_POLL_MS;
    dj_link_update(&cdj_link, false, HAL_GetTick());
}

static void poll_phy(void)
{
    int32_t link = LAN8742_GetLinkState(&phy);
    if (link < LAN8742_STATUS_100MBITS_FULLDUPLEX || link > LAN8742_STATUS_10MBITS_HALFDUPLEX) {
        mode = link < 0 ? -1 : 0;
        return;
    }
    if (mode != link) {
        uint32_t config = ETH->MACCR & ~(ETH_MACCR_DM | ETH_MACCR_FES | ETH_MACCR_TE);
        if (link == LAN8742_STATUS_100MBITS_FULLDUPLEX || link == LAN8742_STATUS_100MBITS_HALFDUPLEX)
            config |= ETH_MACCR_FES;
        if (link == LAN8742_STATUS_100MBITS_FULLDUPLEX || link == LAN8742_STATUS_10MBITS_FULLDUPLEX)
            config |= ETH_MACCR_DM;
        ETH->MACCR = config | ETH_MACCR_RE;
        /* Repeat the MAC write after at least four PHY clocks, including 10 Mb/s. */
        config = ETH->MACCR;
        for (unsigned i = 0; i < 512; ++i) __NOP();
        ETH->MACCR = config;
        ETH->DMAOMR |= ETH_DMAOMR_SR;
        frames_at_link = cdj_link.frames;
        mode = link;
    } else if (cdj_link.frames == frames_at_link && ETH->MMCRFCECR > 10u) {
        /* CubeF7 Discovery RMII recovery for a bad reference clock phase. */
        SYSCFG->PMC &= ~SYSCFG_PMC_MII_RMII_SEL;
        SYSCFG->PMC |= SYSCFG_PMC_MII_RMII_SEL;
        ETH->MMCCR |= ETH_MMCCR_CR;
    }
}

void cdj_ethernet_poll(uint32_t now)
{
    if (!ready || now == last_poll) return;
    last_poll = now;
    if (now - last_phy >= PHY_POLL_MS) {
        last_phy = now;
        poll_phy();
    }
    dj_link_update(&cdj_link, mode > 0, now);
    if (mode < 0) cdj_link.status = DJ_ETH_ERROR;
    for (unsigned n = 0; n < RX_BUDGET; ++n) {
        ETH_DMADescTypeDef *d = &ring.rx[next_rx];
        uint32_t flags = d->DESC0;
        if (flags & ETH_DMARXDESC_OWN) break;
        __DMB();
        const uint32_t whole = ETH_DMARXDESC_FS | ETH_DMARXDESC_LS;
        unsigned len = (flags & ETH_DMARXDESC_FL) >> 16;
        if (mode > 0 && (flags & (whole | ETH_DMARXDESC_ES)) == whole && len <= RX_BYTES)
            dj_link_receive(&cdj_link, ring.data[next_rx], len, now);
        __DMB();
        d->DESC0 = ETH_DMARXDESC_OWN;
        __DMB();
        next_rx = (next_rx + 1u) % ETH_RX_DESC_CNT;
    }
    if (ETH->DMASR & ETH_DMASR_RBUS) {
        ETH->DMASR = ETH_DMASR_RBUS;
        ETH->DMARPDR = 0;
    }
}
