# Phase 1 donanım yapılandırması

CMake projesinde başlangıç kodu ve HAL, STM32CubeF7 1.17.4 paketinden derlenir. CubeMX ile yeniden kurulum için Board Selector üzerinden STM32F746G-DISCO, MCU olarak STM32F746NGH6 seçilir. Aşağıdaki değerler çalışan derlemenin konfigürasyonudur. BSP LCD/FMC pinlerini ve codec I2C hattını başlatır. CubeMX’ten ayrıca aynı peripheral için ikinci bir `MX_*_Init` çağrısı eklenmesi konfigürasyonu değiştirir.

## Clock ve interrupt

| Ayar | Değer |
|---|---|
| RCC | HSE crystal 25 MHz, main PLL M=25, N=432, P=2, Q=9 |
| PWR ve FLASH | Voltage Scale 1, OverDrive açık, 7 wait state |
| Bus | SYSCLK/HCLK 216 MHz, APB1 /4 = 54 MHz, APB2 /2 = 108 MHz |
| SAI2 kernel | PLLI2S N=344, Q=7, DivQ=1, yaklaşık 49,142857 MHz |
| MCLK ve frame | MCKDIV=2, MCLK yaklaşık 12,285714 MHz, BCLK yaklaşık 3,071429 MHz, FS yaklaşık 47.991,07 Hz. Nominal 48 kHz’den sapma −186 ppm |
| LTDC pixel clock | PLLSAI N=192, R=5, DivR=4, 9,6 MHz |
| NVIC | HAL priority group 4. DMA2 Stream4, Stream7 ve SAI2 priority 1. LTDC, LTDC_ER ve DMA2D priority 8. I2C3 ve SysTick priority 15. Subpriority 0 |
| Foreground | Meter yenileme aralığı 40 ms. LCD işlemleri ve I2C erişimi foreground’da. FT5336 polling Phase 3’te aynı I2C3 hattını kullanacak |

## Codec ve stereo aktarım

| Sinyal | CubeMX/HAL ayarı |
|---|---|
| SAI2 A | Asynchronous Master TX, AF10, PI4 MCLK_A, PI5 SCK_A, PI6 SD_A, PI7 FS_A |
| SAI2 B | Synchronous Slave RX, AF10 PG10 SD_B. Frame ve clock kaynağı A |
| İki block | Free protocol, 16-bit MSB first, HAL rising-edge strobing, stereo, FIFO 1/4. Output drive A açık, B kapalı |
| Frame | 64 bit, aktif FS süresi 32 bit, active-low channel identification, ilk bitten bir bit önce FS. 4 × 16-bit slot, first bit offset 0. Slot 0 sol, slot 2 sağ, active mask 0x5 |
| TX DMA | DMA2 Stream4 Channel3, memory-to-peripheral, FIFO açık, full threshold |
| RX DMA | DMA2 Stream7 Channel0, peripheral-to-memory, direct mode |
| İki stream | Circular, very high priority, single burst, peripheral increment kapalı, memory increment açık. Memory/peripheral halfword. NDTR başlangıcı 256 halfword = 128 stereo frame |
| I2C3 | PH7 SCL, PH8 SDA, AF4 open-drain. PCLK1 54 MHz, TIMINGR 0x50912B36, 7-bit addressing. WM8994 adresi 0x1A, HAL adresi 0x34 |

CN11 sol kanal C107 üzerinden IN1LN’ye, sağ kanal C106 üzerinden IN1RN’ye bağlıdır. CN10, HPOUT1L/R kullanır. Bu nedenle codec girişinde INPUT_LINE_1, çıkışında HEADPHONE seçilir. BSP duplex helper yalnızca digital microphone girişini kabul ettiği için proje SAI block’larını HAL ile kurar. WM8994’ün bias ve headphone açılış sırası BSP component driver’ından gelir. CMake, paket header’ındaki 8-bit `AUDIO_IO_Read` bildirimini build kopyasında board driver’ının gerçek 16-bit dönüş tipine eşler. [ST MB1191-C03 şeması, sayfa 6](https://www.st.com/resource/en/schematic_pack/mb1191-f746ngh6-c03-schematic.pdf)

Codec başlatılırken TX halkası sessizdir. Yazılım IN1 PGA’yı iki kanalda −3 dB’ye, PGA–MIXIN gain’ini 0 dB’ye, ADC1 digital gain’ini 0 dB’ye ayarlar. ADC1 DRC kapalıdır. DAC1 stereo çalışır. Codec ID, sample-rate register’ı, gain ve routing ayarlarının ilgili bitleri I2C üzerinden okunur. Analog output için BSP volume değeri 75 seçilmiştir. Bu yüzde fiziksel dBu kalibrasyonu değildir. [WM8994 datasheet](https://statics.cirrus.com/pubs/proDatasheet/WM8994_Rev4.6.pdf)

Her ring’in iki yarısı 64’er stereo frame taşır. HT ilk yarıyı, TC ikinci yarıyı bırakır. RX, master TX’ten önce başlar. Aynı yarı için hem RX hem TX callback’i gelince işlemci RX’ten okur ve TX’e yazar. İki DMA da diğer yarıda olmalı ve en az 32 frame kalmalıdır. Eşleşme sırası, süre sınırı veya peripheral hatası bozulursa firmware hata ekranına geçer. Normal block süresi nominal 1,333 ms, aynı TX yarısının yeniden oynatılmasıyla digital buffering yaklaşık 2,667 ms’dir. Codec group delay ve FIFO farkı analog ölçüme dahildir.

Limiter, |sample| ≤ 24.576 değerlerinde birebir kopyalar. Üstünde rasyonel tanh eğrisi kullanır. Ekran ölçümü limiter öncesindedir. RMS, son ekran güncellemesinden bu yana gelen bütün frame’lerin kareler ortalamasının kareköküdür. Peak aynı pencerenin maksimum mutlak PCM değeridir. Kanal başına 32.000 eşiği (yaklaşık −0,21 dBFS) CLIP göstergesini 750 ms yakar. Analog girişin aşırı sürülmesi send seviyesinden veya harici attenuation ile giderilir.

## SDRAM, MPU ve ekran

| Kaynak | Yapılandırma |
|---|---|
| FMC SDRAM bank 1 | 8 MiB erişilebilir, 16-bit bus, 4 internal bank, 12 row bit, 8 column bit, CAS 2. SDCLK=HCLK/3=72 MHz, read burst açık, read pipe 0 |
| FMC timing (cycle) | TMRD=2, TXSR=7, TRAS=4, TRC=7, TWR=2, TRP=2, TRCD=2. Refresh count 1105 = 72 MHz × 64 ms / 4096 − 20 |
| FMC pin grubu | AF12, PC3, PD0/1/8/9/10/14/15, PE0/1/7–15, PF0–5/11–15, PG0/1/4/5/8/15, PH3/5. BSP SDRAM MSP ve JEDEC initialization sequence kullanılır |
| LCD timing | 480×272. H sync/back/front = 41/13/32 pixel, V sync/back/front = 10/2/2 line. HS/VS/DE active low, pixel clock IPC |
| LCD pin grubu | AF14 PE4, PI9/10/14/15, PJ0–11/13–15, PK0–2/4–7. PG12 AF9. PI12 DISP ve PK3 backlight GPIO output |
| Framebuffer | LTDC layer 0, ARGB8888, stride 1920 byte, boyut 522.240 byte. BSP rectangle fill DMA2D kullanır |
| MPU region 0 | 0xC0000000 tabanlı 8 MiB external SDRAM |
| MPU region 1 | 0x20010000 tabanlı 1 KiB DMA erişimli internal SRAM1 |
| Her iki MPU region | Normal, non-cacheable, non-bufferable, shareable, execute-never, full access. TEX=1, C=0, B=0, S=1. MPU açıldıktan sonra I-Cache ve D-Cache açılır |

Linker script, normal `.data`, `.bss` ve stack için 64 KiB DTCM kullanır. DMA ring’leri 32-byte hizalı `.audio_dma` section’ına gider. SDRAM’in ilk 512 KiB alanı framebuffer’a ayrılmıştır. `.sdram_bss`, 0xC0080000 adresinde başlar ve 0xC0800000 sınırına kadar büyüyebilir. Üç donanım section’ı da NOLOAD’dur. Startup yalnızca internal `.bss` alanını temizler. Board init FMC’yi açar, eski 256-word testini uygular, ardından linker sembolleri arasındaki `.sdram_bss` alanını sıfırlar. LCD ikinci kez SDRAM init yapmaz. Static delay line ekleme biçimi:

```c
static float delay_line[96000][2]
    __attribute__((section(".sdram_bss"), aligned(32)));
```

Bu dizi Phase 2 için yerleşim örneğidir. Phase 1 ELF’inde external audio belleğinden yalnızca 1024-byte SDRAM probe ayrılır. [ST Discovery board user manual](https://www.st.com/resource/en/user_manual/dm00190424-discovery-kit-for-stm32f7-series-with-stm32f746ng-mcu-stmicroelectronics.pdf)
