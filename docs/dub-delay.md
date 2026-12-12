# TAPE · dub delay development record

The original standalone SRAM image opens at 120 BPM with quarter-note delay, zero feedback and wet-only output. Send one short beat to CN11. Monitor CN10 alone and listen for one repeat half a second later. In the [Club build](club-ui.md), first select TAPE in Bank A and touch the pad.

The 192,001-frame stereo SDRAM ring supports a whole note at 60 BPM (4 seconds). Each feedback path combines high-pass, low-pass and soft saturation. The first repeat passes through the output limiter. Peak and RMS measurements precede the effect.

The original foreground used `fx_engine_set_bpm`, `fx_engine_set_xy` and `fx_engine_set_inline` after `fx_engine_init`. The callback sampled controls once per block. X selected 1/8, 3/16 (dotted eighth), 1/4, 1/2 or 1/1. Y darkened repeats and raised feedback to 86%. A tap change crossfaded two read heads over 480 frames. Feedback and dry gain were smoothed per sample. The prototype's INLINE option mixed equal parts wet and dry.

## Verification · 11 December 2026

- All five divisions at 60, 90, 120, 137 and 180 BPM produced the first repeat at the expected stereo frame across wrap. At zero feedback the earlier frames and second repeat were silent. The 25 delays matched the H9 `timeMs` reference at 1 ms display resolution. The feedback smoother used the OpenAV Loopa coefficient of 0.001 per sample.
- Enabling feedback produced a quieter second repeat. INLINE settled at 50% dry and switching back removed it. The 65,536-value limiter and meter regression passed.
- Both images were 38,760 bytes. The original `delay_line` was at `0xC0080400`. DMA, vectors, stack limits and absence of linked heap allocators passed verification. See the [current memory map](phase1-configuration.md) before adding buffers.
- SRAM read-back passed. Block counts progressed through 1,030, 1,838, 2,650 and 69,448 with zero stream and core faults. Peak processing time was 48,040 cycles (222 µs). Listening confirmed a single delayed beat. The 500 ms interval is the musical delay. [Loopback measurements](phase1-acceptance.md) cover the baseline audio path.

## Reproducing the separate target

Use the [build environment](../README.md#build-the-firmware) and set `$serial` to the target ST-LINK serial number for temporary SRAM loading. For Flash, use a separate build directory with `PHASE1_SRAM=OFF`.

```powershell
cmake -S . -B build-delay-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_DUB_DELAY=ON"
cmake --build build-delay-ram
python tests/verify_image.py build-delay-ram/xone_dub_delay.elf
./tools/start-sram.ps1 -Serial $serial -Image build-delay-ram/xone_dub_delay.bin
```

Historical host test command

```sh
cc -std=c11 -O2 -Iaudio audio/fx_engine.c audio/audio_block.c tests/dub_delay_test.c -lm -o build-host/dub_delay_test
./build-host/dub_delay_test
```
