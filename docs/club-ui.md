# ZED FX MINI · Controls and audio engine

![Club screen](club.png)

Connect a stereo source to CN11 and listen to CN10 at low volume. The processor starts on **DD-7** with automatic tempo tracking. The mixer or interface supplies the dry signal. A quiet return with an untouched pad is expected. Delay and reverb tails can continue after release.

## Playing the effects

Choose a tab, then drag across the pad. A second finger can press a button while the first finger continues to play. **BANK A/B** selects the corresponding slot in the other bank. A selection change clears HOLD. A red cursor and border indicate a latch.

| Bank | Tab | X, left to right | Y, bottom to top | HOLD |
|---|---|---|---|---|
| A | TAPE | 1/8, dotted eighth, 1/4, 1/2, 1/1 | Feedback and tone | Freeze repeats |
| A | FILT | 20 Hz to 18 kHz low-pass | Resonance and drive | Keep filtering |
| A | ROLL | 1/4 to 1/64 in five steps | 60 Hz to 2.5 kHz high-pass | Keep the captured loop |
| A | PLAT | 0.35 to 5 s decay | More damping | Freeze the tail |
| B | DD-7 | 1/32 to 1/4 or 20 to 800 ms | 10–95% feedback and 250–650 Hz high-pass | Freeze the loop |
| B | BLKH | Longer decay and more modulation | Open the damping filter from 700 Hz to 6.5 kHz | Sustain the tank |
| B | GATE | 1/4, 1/8, 1/8T, 1/16, 1/32 | 15–85% duty | Keep chopping |
| B | DRIV | Low-pass, open centre, high-pass | Drive and resonance | Keep processing |

Tap **SYNC** in the upper left of the DD-7 pad to switch to **FREE** time. Tap again to restore musical divisions. For ROLL, play a beat before touching the pad. Changing the division moves the endpoint while preserving the start of the captured transient.

Tap quarter notes on **TAP** to set the beat. Hold TAP for **700 ms** or use the tempo display to change tempo source. [Automatic tempo and confidence limits](auto-tempo.md)

## Display and input

The logo appears for 2.4 seconds while the audio engine runs. It uses a 264 × 110 emblem and a 20 px Montserrat Medium caption with 4 px tracking. The 480 × 272 display and touch coordinates rotate together for rear-facing connectors.

- The foreground polls up to five FT5336 contacts every 5 ms. The first pad contact sets the coordinates. A bitmask of rising edges handles the buttons separately. Drawing runs on a slower schedule, about 33 ms per frame.
- The 95 printable ASCII glyphs occupy 475 bytes at 5 × 7 pixels. Each tab has a 58 × 36 touch target and a 56 px face. HOLD, BANK and TAP occupy X 362–477, with 116 × 76 faces starting at Y 37, 116 and 195. The pad spans the same Y 37–270 range.
- BPM and CPU share the X 288 centre line at Y 7–13 and 22–28. The CPU percentage estimates audio block load against 288,000 cycles. It refreshes every 250 ms and turns amber at 60% and red at 80%. A smoothed average can hide short spikes.
- Each input channel has 12 LEDs centred at X = 352 + 11i, Y = 10 or 24. An 81-byte mask blends each changed LED into ARGB8888 every 40 ms. Green thresholds are −24, −20, −16, −12, −9, −6 and −3 dB. Blue starts at 0, +3 and +6 dB. Red marks +10 dB and PK. **0 dB on the panel equals −12 dBFS**. PK starts at 32,000 PCM counts. RMS rises immediately and falls at 18 dB/s. A single peak holds for 400 ms and falls one step every 80 ms.

## Real-time operation

The foreground publishes controls through `FxControlBus`. On a selection change, the engine fades down over 256 frames, resets the new module at zero gain and fades up over another 256 frames. The two ramps total about 10.67 ms. Each module tracks valid samples so old SDRAM contents cannot leak into the new effect. The final soft limiter caps output at ±0.98.

| Shared pool member | Bytes |
|---|---:|
| TAPE | 1,536,008 |
| ROLL | 384,000 |
| PLAT | 42,400 |
| DD-7 | 908,288 |
| BLKH | 204,800 |
| FILT, GATE, DRIV | 0 |

The largest member determines the size of `FxSdramPool`. Alignment raises the reservation to 1,536,032 bytes. [Memory map and DMA](phase1-configuration.md)

## Building

Set up the tools described in the [README](../README.md#build-the-firmware). For a temporary SRAM session, set `$serial` to the connected ST-LINK serial number. This stops the running program until the new image starts. Reset to return to Flash.

```powershell
cmake -S . -B build-club-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_CLUB_UI=ON"
cmake --build build-club-ram
python tests/verify_image.py build-club-ram/xone_club.elf
./tools/start-sram.ps1 -Serial $serial -Image build-club-ram/xone_club.bin
```

For a persistent build, generate and check the Flash image separately.

```powershell
cmake -S . -B build-club-flash -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=OFF" "-DXONE_CLUB_UI=ON"
cmake --build build-club-flash
python tests/verify_image.py build-club-flash/xone_club.elf
```

## Test records · December 2026

These records cover several builds. The [release notes](https://github.com/zedmithat/zed-fx-mini/releases/tag/v1.0.0-rc.1) identify the distributed binary.

### Host tests

- DD-7 covered 24 time settings, pitch during time sweeps and feedback response. At maximum Y, second-to-first repeat RMS ratios were 0.022 at 100 Hz, 0.890 at 1.2 kHz and 0.423 at 12 kHz. Two 600 s freeze tests matched the original stereo samples for 2,000 and 48,000 frame loops. BLKH measured 289.5 PCM RMS after 30 s of HOLD with the input closed.
- ROLL covered all five divisions at 60, 120 and 180 BPM, anchored resizing, wrap crossfades and an independent stereo high-pass reference. GATE covered five rates, TAP, simulated MIDI phase and asymmetric envelopes at 15% and 85% duty. DRIV covered DC, harmonics and maximum-drive peaks in OPEN.
- All eight modules ran with prefilled SDRAM, silence, 256-frame selection ramps, cancelled transitions, variable block sizes and in-place stereo processing.

### Board measurements

The unified SRAM stress run swept all eight effects, then exercised DD-7 for 24,000 blocks and BLKH for 160,000. SWD reported `signature_profile_done=1`, 192,097 processed blocks and zero stream, CFSR and HFSR faults. The 216 MHz counter measured these maxima against a 1,333 µs half-buffer period and a conservative 667 µs software threshold.

| Effect | Cycles | µs |
|---|---:|---:|
| TAPE | 27,765 | 128.54 |
| FILT | 36,269 | 167.91 |
| ROLL | 31,646 | 146.51 |
| PLAT | 47,408 | 219.48 |
| DD-7 | 43,118 | 199.62 |
| BLKH | 79,956 | 370.17 |
| GATE | 21,750 | 100.69 |
| DRIV | 37,263 | 172.51 |

The earlier 93,692-byte Flash build passed read-back and the FREE/SYNC touch check after reset. A subsequent hot-plug attempt could not read the device ID. Its SHA-256 was `2A11C8DBFF4216437BA473FE19F8606377FCEE2CFE1ECA4EECA3C6E4EB5F30C2`. The cycle counts above came from SRAM. The later enclosure test confirmed display orientation, pad tracking and short second-finger HOLD and BANK presses.

A separate SRAM run before the final LED mask processed 195,539 blocks with zero faults and a maximum of 77,783 cycles (360.1 µs). In the later listening build, all 24 × 81 LED pixels matched an independent coverage calculation. Host touch tests covered five contacts, reordered contacts and individual releases. The physical check used two fingers.

The release image occupies 86.28 KiB of Flash (8.43%). Static storage uses 7.99 KiB of DTCM (12.49%, excluding runtime stack), 1 KiB of SRAM1/2 (0.39%) and 2,521.03 KiB of SDRAM (30.77%, excluding unused reservations).

For the original two loopback captures run the command below. The [current test instructions](../README.md#test-coverage) include the third capture. These tests measure converter and buffering latency, excluding intentional musical delays and any external mixer.

```powershell
python tests/analyze_latency.py tests/evidence/loopback-2026-12-11.bin tests/evidence/loopback-unified-2026-12-12.bin
```

Earlier development records cover [TAPE](dub-delay.md), [FILT](dj-filter.md), [ROLL](beat-roll.md), [PLAT](stereo-reverb.md) and the [four-effect controller](performance.md).
