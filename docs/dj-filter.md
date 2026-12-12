# FILT · resonant stereo low-pass

Drag right to open the filter and up to emphasize the cutoff. Release to fade the wet return or use HOLD in the [Club build](club-ui.md). The cutoff runs logarithmically from 20 Hz to 18 kHz, reaching 600 Hz at the centre. Each channel has a two-integrator state-variable filter. Q runs from 0.707 to 4 and input drive from 1× to 3×. One-pole smoothing applies to cutoff, damping and drive. Separate gain ramps handle touch and routing.

## Earlier prototype · 11 December 2026

The two-tab prototype polled touch every 10 ms. It opened on FILTER with wet-only output and had an optional INLINE mode. DELAY used 120 BPM, a quarter note and zero feedback.

- Host tests checked low and high Q at 20, 600 and 18,000 Hz, compared the three settings with a 2 kHz tone and verified channel separation. Six low-level PCM comparisons with ESP-DSP `dsps_biquad_gen_lpf_f32` and `dsps_biquad_f32_ansi` from the earlier H9 project differed by at most 0.073 dB RMS. Routing settled correctly after release and the delay impulse occurred at 24,000 frames.
- On the board, listening confirmed a brighter sound when moving right and silence on release. SWD reported 28,450 blocks, zero stream and core faults and 69,997 cycles maximum (324 µs). Frequency-dependent analog group delay was outside this test.

## Source noise comparison

The same delay firmware, USB connection, codec gain and CN10 headphones were used before installing the filter. Each window contained 8,192 stereo frames. The table shows DC-removed RMS.

| CN11 source | L / R dBFS | Listening |
|---|---|---|
| PC headphones, paused | −59.81 / −59.80 | Continuous noise |
| Unplugged | −89.46 / −89.49 | Noise stopped |
| Second source | −79.06 / −79.01 | Much quieter or inaudible |

The PC noise was present at the ADC, with a dominant component near 16.96 kHz on both channels. The second source improved the result by about 19 dB. Separating PC output noise from a possible USB ground loop needs an isolated comparison. The measurements used unchanged gain and no noise gate.

SRAM SHA-256 — `81FC2EBBE60B8FDF8CAEDF954BB3C5E827F465194E7AA79322451524ED6F67A4`

## Reproducing the separate target

Use the [build environment](../README.md#build-the-firmware) and set `$serial` to the target ST-LINK serial number for temporary SRAM loading. For Flash, use a separate build directory with `PHASE1_SRAM=OFF`.

```powershell
cmake -S . -B build-filter-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_DJ_FILTER=ON"
cmake --build build-filter-ram
python tests/verify_image.py build-filter-ram/xone_dj_filter.elf
./tools/start-sram.ps1 -Serial $serial -Image build-filter-ram/xone_dj_filter.bin
```
