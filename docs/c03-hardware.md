# Hardware · STM32F746G-DISCO

This guide covers **MB1191-F746NGH6-C03**. Compare your board revision with the [C03 schematic](https://www.st.com/resource/en/schematic_pack/mb1191-f746ngh6-c03-schematic.pdf) and [ST user manual UM1907](https://www.st.com/resource/en/user_manual/um1907-discovery-kit-with-stm32f746ng-mcu-stmicroelectronics.pdf) before choosing the power source or printing the enclosure.

## Power

- **Computer and ST-LINK** — use CN14 Mini-B with JP1 at its default 5V-link position. Power-up relies on USB enumeration. A simple charger on CN14 may fail to power the board.
- **Standalone** — consult UM1907 section 6.5 for CN13 Micro-AB with JP1 at usb_fs or CN12 Micro-AB with JP1 at usb_hs. Follow ST's connection sequence if also using ST-LINK. The recorded tests used the computer connection. Standalone jumper combinations remain untested.

## Audio

CN11 (blue) is a stereo line input feeding WM8994 IN1. CN10 (green) is the stereo HPOUT1 output. Each uses tip for left, ring for right and sleeve for common. For equipment with separate balanced channels, check how the source supports unbalanced operation and use two independent channels. Wiring the two signal legs of a single balanced mono output as left and right produces opposite polarity.

Start with a low send level. The input PGA and ADC run at 0 dB and HPOUT1 runs at −2 dB. An output limiter cannot recover a clipped analog input. Maximum input dBu, output calibration, channel isolation and analog bypass leakage have yet to be measured. See [routing and gain setup](../README.md#connecting-a-mixer-or-audio-interface) and [source noise measurements](dj-filter.md).

## Display, memory and mechanical fit

The C03 display is U19 GJX043A6-40DY. LTDC drives 480 × 272 pixels and I²C3 polls the touch controller. The Club image rotates rendering and touch together. Rear-facing orientation was checked on the assembled unit.

At 216 MHz the 16-bit FMC interface addresses 8 MiB of the IS42S32400F-6BL across four banks, 4,096 rows and 256 columns. Firmware resides in internal Flash. Effects use SDRAM. The W25Q128JVEIQ QSPI part is unused. The two aligned audio DMA rings reside in SRAM1. See [clocks and memory](phase1-configuration.md).

The [Fit 5.55 M3 enclosure](../enclosure/fit555-m3/README.md) combines B-V14 mounting geometry with the measured display stack and revised rear openings. Test the glass seat with the protective film in place if fitted. Use the matching rear gauge with the board installed in the front panel and check the actual plugs before printing a full tray.
