# Four-effect performance controller · development record

For the eight-effect firmware see [Club controls](club-ui.md). The earlier target opened on REVERB at 120 BPM with HOLD off and wet-only routing. Tap quarter notes to update the tempo from the second accepted tap. The prototype averaged four intervals from 60 to 180 BPM and began a new sequence after roughly one second.

| Effect | X | Y | On release |
|---|---|---|---|
| DELAY | 1/8, 3/16, 1/4, 1/2, 1/1 | Feedback and tone | Stop feeding new audio and let repeats fade |
| FILTER | Low-pass cutoff | Resonance and drive | Fade wet output |
| ROLL | 1/2, 1/4, 1/8, 1/16 | High-pass | Release captured audio |
| REVERB | Decay | Damping | Close input and let the tail decay |

HOLD kept the selected effect active on release. Changing effects cleared the latch. The HAL-independent `audio/tempo_sync.h` accepts timestamped clock bytes. The foreground can call `tempo_sync_midi_byte` and forward a tempo update to `fx_engine_set_bpm` after 24 intervals of 0xF8. The hardware tested had no DIN input.

## Verification

- With simulated taps at 100 BPM, a quarter-note delay took 28,800 frames, a dotted eighth 21,600 and a sixteenth-note roll 7,200. Host tests exercised HOLD, release, selection, counter rollover and MIDI messages. The four DSP suites passed. Keeping the pad active through the input ramp allowed a like-for-like comparison to the earlier fixed send. All 25 delay results matched H9 timing at 1 ms display precision.
- The SRAM build ran at `0x20010400`. SWD reads showed the tempo changing from 120.00 to 127.66 BPM. The last reading showed 84,891 blocks, zero stream and core faults and 110,708 cycles maximum (513 µs) against a 144,000-cycle threshold. The Flash build passed ELF checks. Only the SRAM image supplied the board measurements.

| Image | SHA-256 |
|---|---|
| SRAM | `AA15B317F3EBC50E4F9D38506EDE3ECBA4D4B9EC5AC9557F812D2CE407405BD4` |
| Flash | `69619C754A9483ADAA780D59BDB846A14E6579FB7E087C87B97235C275131C39` |

## Reproducing the separate target

Use the [build environment](../README.md#build-the-firmware) and set `$serial` to the target ST-LINK serial number for temporary SRAM loading. For Flash, use a separate build directory with `PHASE1_SRAM=OFF`.

```powershell
cmake -S . -B build-performance-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_PERFORMANCE=ON"
cmake --build build-performance-ram
python tests/verify_image.py build-performance-ram/xone_performance.elf
./tools/start-sram.ps1 -Serial $serial -Image build-performance-ram/xone_performance.bin
```

Historical host test command

```bat
if not exist build-host mkdir build-host
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /DXONE_PERFORMANCE /DXONE_STEREO_REVERB /DXONE_BEAT_ROLL /DXONE_DJ_FILTER /Iaudio /Iui /Itests\panel_bsp audio\audio_block.c audio\tempo_sync.c audio\fx_engine.c audio\dj_filter.c audio\beat_roll.c audio\stereo_reverb.c ui\filter_panel.c tests\performance_test.c /Fobuild-host\ /Febuild-host\performance_test.exe
build-host\performance_test.exe
```
