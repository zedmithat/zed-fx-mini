# Board configuration · clocks, audio and memory

The project builds HAL and startup files from STM32CubeF7 1.17.4. In CubeMX select STM32F746G-DISCO and STM32F746NGH6. The BSP owns LCD and FMC pins and codec I²C setup. Avoid duplicate `MX_*_Init` calls for peripherals that already have an owner.

## Clocks and interrupt priorities

| Setting | Value |
|---|---|
| RCC | 25 MHz HSE crystal, main PLL M=25, N=432, P=2, Q=9 |
| Core | Voltage Scale 1, OverDrive, 7 Flash wait states |
| Buses | SYSCLK and HCLK 216 MHz, APB1 /4 at 54 MHz, APB2 /2 at 108 MHz |
| SAI2 | PLLI2S N=344, Q=7, DivQ=1, approximately 49.142857 MHz |
| Audio clocks | MCKDIV=2, MCLK 12.285714 MHz, BCLK 3.071429 MHz, calculated FS 47,991.07 Hz (−186 ppm relative to 48 kHz) |
| LTDC | PLLSAI N=192, R=5, DivR=4, pixel clock 9.6 MHz |
| NVIC group 4 | DMA2 streams 4 and 7 and SAI2 at priority 1, LTDC, LTDC_ER and DMA2D at 8, I²C3 and SysTick at 15. Subpriority 0 |

## Duplex SAI and DMA

| Interface | Configuration |
|---|---|
| SAI2 A | Asynchronous master TX, AF10 PI4 MCLK_A, PI5 SCK_A, PI6 SD_A, PI7 FS_A |
| SAI2 B | Synchronous slave RX, AF10 PG10 SD_B. Block A supplies frame sync and clocks |
| Both | Free protocol, 16-bit MSB first, rising-edge strobe, stereo, FIFO 1/4. A drives outputs, B does not |
| Frame | 64 bits, active-low FS for 32 bits starting one bit early. Four 16-bit slots with offset 0. Slots 0 and 2 carry left and right, mask 0x5 |
| TX | DMA2 Stream4 Channel3, memory to peripheral |
| RX | DMA2 Stream7 Channel0, peripheral to memory |
| Current streams | Circular, very high priority, full FIFO threshold, single bursts, halfword transfers, increment memory only. NDTR starts at 256 halfwords |
| I²C3 | PH7 SCL, PH8 SDA, AF4 open drain, PCLK1 54 MHz, TIMINGR 0x50912B36. WM8994 7-bit address 0x1A, HAL address 0x34 |

The TX ring starts silent. RX starts before the master TX. Half-transfer and transfer-complete callbacks release 64 stereo frames each. Once both streams release the same half, the CPU invalidates RX, runs the DSP and cleans TX. The driver checks DMA progress and callback order. The nominal half period is 1.333 ms and the digital buffering interval is about 2.667 ms. The [analog measurements](phase1-acceptance.md) include converter delay.

## WM8994

CN11 connects to IN1LN through C107 and IN1RN through C106. CN10 uses HPOUT1L/R. HAL configures duplex SAI because the BSP duplex helper expects a digital microphone. The component driver supplies the headphone bias sequence. CMake adjusts the build copy of `AUDIO_IO_Read` to match the 16-bit return type.

The current [codec driver](../board/line_codec.c) sets IN1 PGA code 0x0B at 0x18/0x1A, ADC1 unity at 0x400/0x401, stereo DC removal at 0x410=0x1800 and DRC off at 0x440. Registers 0x2D/0x2E select DAC1 directly with 0x0100. HPOUT1 uses code 0x37 (−2 dB). The driver checks the configuration before unmuting at 0x420. See [C03 schematic page 6](https://www.st.com/resource/en/schematic_pack/mb1191-f746ngh6-c03-schematic.pdf) and the [WM8994 datasheet](https://statics.cirrus.com/pubs/proDatasheet/WM8994_Rev4.6.pdf).

## FMC and display

| Setting | Value |
|---|---|
| SDRAM bank 1 | 8 MiB accessible, 16-bit bus, 4 banks, 12 row and 8 column bits, CAS 2, SDCLK 72 MHz, read burst enabled, read pipe 0 |
| Timing in cycles | TMRD=2, TXSR=7, TRAS=4, TRC=7, TWR=2, TRP=2, TRCD=2. Refresh 1105 = 72 MHz × 64 ms / 4096 − 20 |
| FMC pins | AF12 PC3, PD0/1/8/9/10/14/15, PE0/1/7–15, PF0–5/11–15, PG0/1/4/5/8/15, PH3/5. BSP MSP and JEDEC startup |
| LCD timing | 480 × 272, horizontal sync/back/front 41/13/32 pixels, vertical 10/2/2 lines. Active-low HS/VS/DE, IPC pixel clock |
| LCD pins | AF14 PE4, PI9/10/14/15, PJ0–11/13–15, PK0–2/4–7. PG12 AF9. PI12 display and PK3 backlight GPIO |
| Layer 0 | ARGB8888, 1,920-byte stride, 522,240 bytes per frame. DMA2D fills rectangles |

## Club memory map

| MPU | Base | Size | TEX/C/B | Use |
|---|---|---:|---|---|
| R0 | `0xC0000000` | 8 MiB | 1/1/1 | Write-back SDRAM, non-shareable, execute-never |
| R1 | `0x20010000` | 1 KiB | 1/0/0 | Non-cacheable DMA buffers in SRAM1 |
| R2 | `0xC0000000` | 2 MiB | 1/0/0 | LCD override, non-cacheable to avoid the ES0290 write-through erratum |
| R3 | `0x20040000` | 64 KiB | 1/0/0 | Profiling target only |

Configure the MPU before enabling caches. Internal DTCM holds normal data, BSS and stack. The 512-byte RX and TX rings start at `0x20010000` and `0x20010200` respectively with 32-byte alignment. Framebuffer space starts at `0xC0000000` with a second slot at `0xC0080000`. Audio uses the remaining 6 MiB starting at `0xC0200000`. The `.sdram` section is NOLOAD so startup can initialize internal BSS before FMC comes online.

### Phase 1 differences

The original diagnostic used a −3 dB input PGA and BSP output volume 75, direct-mode RX, a 512 KiB display reservation and `.sdram_bss` at `0xC0080000`. Only a 1,024-byte probe occupied external audio memory. It tested 256 words after FMC startup. Use the Club map above for new effects.

The original pass-through limiter copied magnitudes through 24,576 exactly, then applied a rational tanh knee. Pre-limiter RMS and peak accumulated over the display interval. A peak of 32,000 counts (about −0.21 dBFS) held CLIP for 750 ms. The [Club meter](club-ui.md) has different ballistics.
