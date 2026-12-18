# Automatic tempo

The detector listens to **CN11**, even when the pad is idle. Send some kick drum to the input. A send carrying only hi-hats may never lock. Closing the send preserves the most recent tempo.

| Display | Meaning |
|---|---|
| SEEK BPM | Waiting for a consistent beat. Effects keep the last valid BPM, initially 120 |
| AUTO | Tracking the input from 95 to 155 BPM |
| MANUAL | Manual tempo from 60 to 180 BPM |
| EXT | External clock supplied to the clock interface. The standard enclosure has no DIN input |

Tap quarter notes for manual control. The engine averages the last four intervals, ignores gaps under 200 ms and restarts the sequence after gaps over 1,500 ms. A valid tap clears the automatic tracker history. Hold **TAP** for 700 ms to resume automatic tracking. On Wide Rhythm, tap the adjacent 1–4 beat area to return to LINK. A BPM estimate alone does not identify the first beat of a bar.

## Detector

1. The audio interrupt passes the stereo mid signal through a second-order 150 Hz Butterworth low-pass at 48 kHz. If mid is suppressed by a factor of 32 relative to side, analysis switches to the left channel. The effect inputs remain unchanged.
2. Every 480 frames the detector publishes one energy sample. A slice with kick power below 0.3% of wideband power counts as silence. The 400-entry atomic ring holds four seconds. With a second 400-float workspace, the module uses 3,352 bytes of static internal RAM in the Arm build.
3. About every 250 ms the foreground copies the ring in time order. If the producer advances during a copy, analysis retries on a later pass. Positive energy changes are normalized by moving energy. Normalized autocorrelation scans lags 39–63 at 100 Hz. Parabolic interpolation and matching onset intervals refine the peak.
4. Confidence is `(peak − mean) / peak`. Accept a correlation of at least 0.47 with confidence ≥ 0.38, or a correlation of at least 0.33 with confidence ≥ 0.62. Require an energy rise within 750 ms. After three consistent estimates, update BPM with an IIR coefficient of 0.25. Otherwise hold the last tempo.

## Comparison

On two 24-second PCM excerpts the tracker locked in the fifth second. *French Kiss* measured 123.3–123.4 BPM and *How You Feel* measured 127.9–128.1 BPM. The previous detector reported 123.5 and 128.1 BPM respectively. Synthetic tests cover range endpoints, low levels, opposite polarity, tempo changes, reset, hi-hats, silence and 60 Hz hum. These excerpts do not establish performance on every genre or send level.

## Earlier four-effect target

The original prototype used a 35–150 Hz onset method derived from earlier Mixxx tests. It opened on REVERB and used two matching estimates for AUTO LOCK. The current Club controls are described [here](club-ui.md). To reproduce the earlier target, follow the [toolchain setup](../README.md#build-the-release) and set `$serial` to the ST-LINK serial number.

```powershell
cmake -S . -B build-auto-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_AUTO_TEMPO=ON"
cmake --build build-auto-ram
python tests/verify_image.py build-auto-ram/xone_auto_tempo.elf
./tools/start-sram.ps1 -Serial $serial -Image build-auto-ram/xone_auto_tempo.bin
```

The earlier SRAM image (SHA-256 EE948753CD52FB40E954F7C8159BE1333E2F834916AD4F09833A9E11894D3C06) passed read-back. At 28,824 blocks SWD showed SEEK, 119.9 BPM and a maximum of 119,102 cycles (551 µs). At 83,080 blocks it still showed SEEK with no stream faults and a maximum of 128,887 cycles (597 µs). A later listening check confirmed the displayed tempo without an independent numeric reference. The host simulation held manual tempo during music, then reacquired 125 BPM and retained it through silence.

Run the following from a Visual Studio x64 Native Tools prompt for the historical host harness.

```bat
if not exist build-host mkdir build-host
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /D_CRT_SECURE_NO_WARNINGS /Iaudio audio\auto_tempo.c tests\auto_tempo_test.c /Fobuild-host\ /Febuild-host\auto_tempo_test.exe
build-host\auto_tempo_test.exe
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /DXONE_AUTO_TEMPO /DXONE_PERFORMANCE /DXONE_STEREO_REVERB /DXONE_BEAT_ROLL /DXONE_DJ_FILTER /Iaudio /Iui /Itests\panel_bsp audio\audio_block.c audio\auto_tempo.c audio\tempo_sync.c audio\fx_engine.c audio\dj_filter.c audio\beat_roll.c audio\stereo_reverb.c ui\filter_panel.c tests\performance_test.c /Fobuild-host\ /Febuild-host\auto_panel_test.exe
build-host\auto_panel_test.exe
```
