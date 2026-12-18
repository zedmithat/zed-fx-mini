# V2 · Stage 3 | Analog cable measurements

17 December 2026 · STM32F746G-DISCO · WM8994 · CN10 to CN11 over one stereo TRS cable · USB power and ST-LINK attached

The [record index](../tests/evidence/v2-analog-2026-12-17/manifest.json) contains hashes, per-take counters and acquisition flags. Each of the 15 takes contains 8,192 frames of little-endian signed 16-bit triples (transmitted marker, ADC left, ADC right). The tests use one board, one cable and one diagnostic boot. There is no mixer, independent recorder or calibrated analog reference in this measurement path.

## What was measured

- [Round trip](../tests/evidence/v2-analog-2026-12-17/latency.csv). The same 63-chip markers and acceptance checks as V1 returned at 143 frames in all 32 trials. Each set tests both channels at offsets 0, 17, 37 and 63. The calculated clock rate of 47,991.07 frames/s gives 2.97972 ms with one-frame resolution (about 20.8 µs). Lowest normalized correlation was 0.885. The previous 24 V1 trials had 16 returns at 143 frames and eight at 144. Both meet the 5 ms target. The one-frame difference does not establish a speed gain.
- [Noise](../tests/evidence/v2-analog-2026-12-17/quiet.csv). Four captures with zero TX gave −90.50 and −90.61 dBFS AC RMS aggregated over 32,768 frames per channel. Reference is 32,768 counts, per-take DC removed, full bandwidth, no A weighting. These short observations do not rate the noise performance of an external PC or mixer.
- [Tone measurements](../tests/evidence/v2-analog-2026-12-17/tones.csv). Left and right ran separately at 999.814 Hz. At −18.06 dBFS peak the return gains were −2.098 and −2.023 dB. At −12.04 dBFS peak they were −2.098 and −2.024 dB. The channel difference stayed under 0.075 dB at these settings. THD+N was 0.0385–0.0391% at the lower level and 0.0198–0.0204% at the higher level. The unused channel's total AC RMS was at least 66.53 dB below the driven fundamental across all takes. At the higher level this separation was at least 72.99 dB. The single-bin estimate is noise limited. Do not interpret it as a calibrated isolation specification.
- [Multitone response](../tests/evidence/v2-analog-2026-12-17/response.csv). Twelve coherent test frequencies per channel from 31.24 Hz to 18.00 kHz. Deviations relative to 999.814 Hz ranged from −0.242 to +0.097 dB. No interpolation or claims between the tested frequencies.
- Both slots stayed OFF during the cable tests. All 122,880 stereo frames had exactly zero DSP output before TX replacement, including active ADC returns. This checks idle digital Kill-Dry. It does not independently quantify analog input-to-output leakage. No terminal faults or DMA recovery attempts appeared in the snapshots. The analog test does not exercise dual-FX CPU stress. See [Stage 2](v2-stage2.md) for that test.

The marker is injected after the DSP and captured at the matching callback index on RX. The measurement includes the DMA wait, DAC, cable and ADC. It excludes deliberate delay, reverb, freeze and other effect latency. The DSP sees the real ADC but its output is discarded after measuring its peak. Touch changes cannot arm a signal or change routing in this profile.

## Listening observations

After physical removal of the loop cable, the standard SRAM listening image was loaded and verified. The operator reported quiet output with both slots OFF, clean delayed audio on both headphones with DD-7, and clean playback with both slots running BLKH. After bypassing both slots the tail decayed to silence. No live SWD polling was used during listening. These are operator observations, separate from the cable measurements. Long-duration listening, tests with the external mixer and unprobed cold starts remain open.

## Data quality

The ST-LINK write command reported an error for highR, quiet2, pilot3 and quiet3. Each had an incremented sequence, the expected mode and frame count, a complete readback, advancing block counters and clear stream and fault registers. The host cannot tell why those commands reported errors. Each affected mode also has independent warning-free captures (repeatR, quiet4 and pilot4). Excluding flagged captures leaves 24 valid 143-frame trials. The CSVs retain the warning flags.

Tone analysis discards the first 1,536 and final 512 frames. The 6,144-frame rectangular window contains 128 whole cycles at the test tone. THD uses harmonics 2 through 10. THD+N includes all non-fundamental bins from 20 Hz to 20 kHz relative to the fundamental. The path includes both converters, stimulus quantization and cable. This procedure cannot isolate the performance of either converter.

## Reproduction

Run from the project root with Python and NumPy. The analysis checks hashes, channel identity, markers, sequence counters, peaks and deadlines. It regenerates the CSV files and summary in the evidence folder.

~~~powershell
python tests/analyze_analog.py tests/evidence/v2-analog-2026-12-17
~~~

With the tools from the [build guide](../README.md), the opt-in diagnostic can be built separately.

~~~powershell
cmake -S . -B build-analog -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake "-DCUBE_F7_ROOT=$env:CUBE_F7_ROOT" -DXONE_CLUB_UI=ON -DXONE_RETURN_TRIMS=OFF -DXONE_DELAY_VOICE=OFF -DPHASE1_SRAM=ON -DSIGNATURE_BOARD_PROFILE=ON -DTEST_DMA_RESYNC=OFF -DTEST_ANALOG_LOOP=ON -DPHASE1_LATENCY_TEST=OFF
cmake --build build-analog
python tests/verify_image.py build-analog/xone_club.elf
arm-none-eabi-nm -S -n build-analog/xone_club.elf
~~~

The diagnostic image SHA-256 is `1F06600E0C7F9EBF1726B49DFA33070525DAA531EDF2D080F3702DA846842C71`. The Flash candidate, SRAM listening image and ordinary performance profile reproduced their [Stage 2 hashes](../tests/evidence/v2-stage2-images.txt). The diagnostic can only be built for Club in SRAM without fault injection. The negative Flash configuration test failed as intended.

## Bench procedure

Start the diagnostic in SRAM with output disconnected. Verify the running SRAM vector, identity word, idle control and streaming status before connecting CN10 to CN11. Remove any headphones, speakers or external mixer before using the cable. Never boot a listening image or reset the board with the loop connected.

Use the matching ELF symbol addresses. This image places the nine-word analog_control structure at 0x2000C0CC and latency_capture at 0x20040000. Check the magic 0x5A454432 and zero command and busy fields. Arm one record by writing 0xA17E0000 plus its mode to the command field at offset 4. Modes 1 and 2 select the latency sequence and silence, 3/4 select left/right at 4,096 counts, 5/6 select left/right at 8,192 counts and 7/8 select the left/right multitone. Do not write any other control field. Wait for busy to clear, the expected completed mode, the next sequence number and 8,192 frames before reading the 49,152-byte capture. Check stream status, resync log, and CFSR/HFSR between takes without halting the core. Unplug the cable before loading the separate listening build.
