# PLAT · stereo plate reverb

In the original four-effect target, REVERB started wet-only. Touch admitted audio and release closed the input over 128 frames while the tail decayed. Changing effects faded the return over 128 frames. The [Club edition](club-ui.md) labels this effect PLAT and uses the unified switching ramps.

X extends nominal decay from 0.35 to 5 seconds. Y increases high-frequency damping. A fixed stereo 150 Hz high-pass precedes two series Schroeder all-pass diffusers per channel. A normalized Hadamard matrix connects four delay lines. Each feedback coefficient depends on line length and decay. Feedback and damping are smoothed per sample. The old INLINE mode mixed full dry and half wet into the limiter.

The original `reverb_memory` used 42,400 bytes at `0xC01F7420` in `.sdram_bss`. The upper 7 MiB were write-back and the lower 1 MiB held the non-cacheable framebuffer and probe. Validity counters avoided clearing long lines during selection. The Club edition uses a [shared SDRAM pool](phase1-configuration.md).

## Prototype tests

- Host impulses checked stereo response, dry leakage, both damping and decay endpoints, input high-pass response, tail release, switching and INLINE recovery. Isolated left and right impulses produced first reflections after 1,500 and 2,308 frames respectively. These are designed reflections.
- The earlier OpenAV Loopa Faust implementation supplied a 0.6 all-pass coefficient and decay formula. Four branch lengths were scaled to one quarter. Using the same 48 kHz left impulse, energy from 0.5–2 seconds divided by energy in the first 0.5 seconds was under 0.000001 for both at 0.35 s decay. At 5 s decay the reference gave 5.01% and this implementation gave 14.65%. The comparison covered two settings and one input channel.
- Regression tests included 25 delay settings, stereo filter response, 12 roll combinations and routing. SWD advanced from 4,985 to 76,764 blocks with zero stream and core faults. Peak DSP time was 104,323 cycles (483 µs) against the 144,000-cycle software threshold.

SRAM SHA-256 — `690679494652DB2EF53269D04A530668B769ED00F81E2230B33BA6363A5AFAEA`

## Reproducing the separate target

Use the [build environment](../README.md#build-the-firmware) and set `$serial` to the target ST-LINK serial number for temporary SRAM loading. For Flash, use a separate build directory with `PHASE1_SRAM=OFF`.

```powershell
cmake -S . -B build-reverb-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_STEREO_REVERB=ON"
cmake --build build-reverb-ram
python tests/verify_image.py build-reverb-ram/xone_stereo_reverb.elf
./tools/start-sram.ps1 -Serial $serial -Image build-reverb-ram/xone_stereo_reverb.bin
```

Historical host test command

```bat
if not exist build-host mkdir build-host
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /DXONE_STEREO_REVERB /DXONE_BEAT_ROLL /DXONE_DJ_FILTER /Iaudio audio\audio_block.c audio\fx_engine.c audio\dj_filter.c audio\beat_roll.c audio\stereo_reverb.c tests\stereo_reverb_test.c /Fobuild-host\ /Febuild-host\stereo_reverb_test.exe
build-host\stereo_reverb_test.exe
```
