# ROLL · beat repeat

Select ROLL in Bank A and play a rhythm into CN11. Touch just after a beat to loop the preceding audio. Drag right to repeat faster, up to thin out the low end. HOLD keeps the captured audio running when you lift your finger.

| X zone | Division | At 120 BPM |
|---:|---|---:|
| 1 | 1/4 | 500 ms |
| 2 | 1/8 | 250 ms |
| 3 | 1/16 | 125 ms |
| 4 | 1/32 | 62.5 ms |
| 5 | 1/64 | 31.25 ms |

The Club engine records 96,000 stereo PCM16 frames in the shared SDRAM pool. Touch or HOLD stops recording, steps back by one loop length and fixes the start point. An X or BPM change adjusts the length. Extending the loop reads subsequent addresses in the frozen ring. Unwritten locations return silence. The last 128 frames crossfade into the audio immediately preceding the start. Trigger and release take 96 frames each. A stereo state-variable high-pass sweeps logarithmically from 60 Hz to 2.5 kHz. Recording resumes after release.

## Earlier prototype · 11 December 2026

- The earlier standalone target started at 120 BPM in wet-only mode. Listening confirmed faster repeats when moving right and silence on release. SWD showed 36,092 blocks, zero stream and core faults and a maximum of 93,370 cycles (432 µs). Listening tests did not isolate the vertical sweep or measure jack-to-jack latency.
- Host tests covered the original four divisions at 60, 120 and 180 BPM, stereo ordering, wrap, long holds, recapture, empty history, release, historical INLINE routing and attenuation at 80 Hz. [Club tests](club-ui.md) cover five divisions.
- With 6,000 input frames at unity gain, 17,600 samples outside transition ramps matched OpenAV Loopa playback across three passes. The reference played one extra empty slot. The test checked that slot separately. ROLL ends on the intended musical boundary.

SRAM SHA-256 — `64DDF06BA591FA6FEE880786F86343EAF844F1BB8F400F0C4E112F1FD0D74A8C`

## Reproducing the separate target

Use the [build environment](../README.md#build-the-firmware) and set `$serial` to the target ST-LINK serial number for temporary SRAM loading. For Flash, use a separate build directory with `PHASE1_SRAM=OFF`.

```powershell
cmake -S . -B build-roll-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_BEAT_ROLL=ON"
cmake --build build-roll-ram
python tests/verify_image.py build-roll-ram/xone_beat_roll.elf
./tools/start-sram.ps1 -Serial $serial -Image build-roll-ram/xone_beat_roll.bin
```

Historical host test command

```bat
if not exist build-host mkdir build-host
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /DXONE_DJ_FILTER /DXONE_BEAT_ROLL /Iaudio audio\audio_block.c audio\fx_engine.c audio\dj_filter.c audio\beat_roll.c tests\beat_roll_test.c /Fobuild-host\ /Febuild-host\roll_test.exe
build-host\roll_test.exe
```
