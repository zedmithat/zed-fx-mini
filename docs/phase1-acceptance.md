# Phase 1 · bench record · 11 December 2026

This record covers the original **dry pass-through diagnostic** on one board. Use the [Club firmware](../README.md) for parallel performance.

## Analog loopback

A dedicated SRAM diagnostic transmitted a 63-chip bipolar sequence at two frames per chip. A short stereo cable connected CN10 to CN11. Both ADC channels and the transmitted marker shared the DMA callback timeline. Cross-correlation includes the TX ring wait, DAC and ADC. The external mixer was outside the measurement path. Disconnect the loopback cable before running normal audio firmware.

| Start offset in DMA block | Left frames | Right frames |
|---:|---:|---:|
| 0 | 143 | 143 |
| 17 | 143 | 143 |
| 37 | 143 | 143 |
| 63 | 143 | 143 |

All eight measurements came from one boot. Normalized correlation was 0.899. An earlier noise-only capture failed quality checks and was excluded. Both markers returned on their own channels with no clipping or stream faults. At the calculated 47,991.07 Hz, 143 frames take **2.9797 ms**. Resolution is one frame, about 20.8 µs.

The first two diagnostic boots reported TX FIFO faults. Using full-threshold TX FIFO with direct RX fixed the observed fault. After unplugging the cable, the normal SRAM diagnostic advanced from 1,044 to 1,697 blocks without faults. Both corrected images were 37,724 bytes.

Capture SHA-256 — `D97A9C5C7E326A06AC79CE1CC29B27F9DCE7CAED148AE8454AD9010AE150AC5B`

```sh
python tests/analyze_latency.py tests/evidence/loopback-2026-12-11.bin
```

## Initial bring-up before the FIFO change

- GNU Arm GCC 13.3.1, CMake, Ninja and STM32CubeF7 1.17.4 produced 37,708-byte Flash and SRAM binaries. Vector table, Thumb addresses, stack, both 512-byte DMA rings, framebuffer, NOLOAD sections and lengths passed verification. No heap allocator was linked.
- The host test applied all 65,536 PCM16 values in opposite channel order. The unity region was bit-exact, the knee monotonic and the error below 135 PCM counts relative to tanh. Peak, sum of squares, frame count and single-channel DC checks passed.
- ST-LINK verified SRAM at `0x20010400` with 3.23 V target voltage. The display showed LINE INPUT and both meters. At `board_stage=5` the 216 MHz clock, FMC refresh, 256-word SDRAM pattern and LTDC startup passed. Both SAI blocks returned frame register 0x00051F3F and slot register 0x00050340. Codec startup read-back passed.
- The first two hot-plug attempts could not read the ROM table. The SRAM test kept the core awake while the Flash image used WFI. Three subsequent reads showed 21,061, 23,378 and 25,687 blocks. VTOR was 0x20010400. CFSR, HFSR, LTDC_ISR and stream faults stayed at zero. Maximum observed cost was 2,795 cycles (12.94 µs).
- Six windows of 64–1,728 frames had peak levels −8.90/−7.99 dBFS L/R and RMS ranges −28.67 to −16.75 and −29.97 to −16.68 dBFS. A 64-frame TX snapshot peaked at 6,160/9,366 counts. Listening confirmed sound from CN11 through CN10.

| Earlier image | SHA-256 |
|---|---|
| Flash, build check | `A091CFEA4C610A54B6AF8C95D3BDB49C0D96C0030C02DA73BC6C44D48F00DB69` |
| SRAM, board check | `BD386456D61D0CE1F7AE451255A5653A6463F5AEF2E0E891FEA32AFABB736DC8` |

The probe label STM32F7508-DK shared family ID 0x449. Board markings and prior records identified MB1191-C03. On 9 December a 200 MHz build with D-cache off passed two five-target touch tests and a 424-second observation with zero SDRAM errors. Phase 1 repeated the same 256 values (`0xA55A0000 ^ i`) at 216 MHz with D-cache enabled. Only the memory pattern was repeated.

## Additional bench checks

1. Monitor at low level. Feed a 1 kHz sine to each channel separately. Check routing and an RMS reading about 3 dB below peak.
2. Increase level gradually. Record source voltage and gain settings when CLIP appears. Check the 750 ms release. Reduce source level if analog overload occurs earlier.
3. For an independent latency test, split a short pulse between CN11 and a reference recorder channel. Capture CN10 on the second channel. Subtract channel skew measured with a common direct pulse. Repeat at different DMA phases on both channels. Target fewer than 240 frames at 48 kHz.
4. Exercise silence, single-channel sine and stereo music with display updates for at least ten minutes. Inspect `processed_blocks`, `stream_fault` and `max_block_cycles`. This exact endurance sequence and calibrated analog levels remain open.

## Troubleshooting the original diagnostic

Before display startup, board stages 1–4 indicate clock, FMC, memory pattern and LTDC. AUDIO STOPPED codes 1–8 indicate SAI clock, SAI init, DMA start, codec, callback order, deadline, transfer fault and foreground block timeout respectively.
