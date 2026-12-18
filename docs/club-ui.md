# ZED FX MINI V2 · Controls and audio engine

The [Wide Rhythm release](v2-1-2-sync.md) uses the four pages below. Earlier board profiles retain their original dates and build details.

![Wide Rhythm with DD-7 feeding VORT](wide-rhythm.png)

Connect a stereo source to CN11 and listen to CN10 at low volume. Wide Rhythm opens on Page B in slot 2 with LINK selected. Both slots start OFF. The mixer or interface supplies the dry signal.

## Playing the effects

Use the two slot keys at the top to select the target of the pad and HOLD. The selected slot has an underline. A green dot marks an active slot and red marks a latch. The bottom-right PAGE key cycles through A → B → C → D → A. Each slot remembers its page until reset. Browsing preserves both audio paths.

Tap a new tab to enable its effect. Tapping the selected tab toggles its slot. A filled key means ON and a dim outline marks the selected effect when OFF. The audio goes through **FX1 then FX2**. Any two effects can run together, including two copies of one effect. Either slot can run alone. Both OFF produce digital silence once the tails decay. An OFF slot accepts silent XY positioning. Only a tab press can enable it. A second finger can operate buttons while you move the pad.

The red cursor and lock key identify the latch in the focused slot. **FRZ** signals a frozen tail on TAPE, PLAT, DD-7 or BLKH, or capture on FRZE. **HOLD** can trigger ROLL. On all other effects it keeps the cursor visible while the effect continues processing live input.

| Page | Tab | X, left to right | Y, bottom to top | HOLD |
|---|---|---|---|---|
| A | TAPE | 1/8, dotted eighth, 1/4, 1/2, 1/1 | Feedback and tone | Freeze repeats |
| A | SPIR | 20–800 ms, logarithmic, 200 ms glide | 15–94% feedback | Keep feeding the delay |
| A | ROLL | 1/4 to 1/64 in five steps | 60 Hz to 2.5 kHz high-pass | Keep the captured loop |
| A | PLAT | 0.35 to 5 s decay | More damping | Freeze the tail |
| A | REVR | 1/8, 1/4, 1/2 of a four-beat bar | 0–85% feedback | Keep feeding the delay |
| A | GATE | 1/4, 1/8, 1/8T, 1/16, 1/32 | 15–85% width | Maintain pulse |
| B | DD-7 | 1/32 to 1/4 or 20 to 800 ms | 10–95% feedback and 250–650 Hz high-pass | Freeze the loop |
| B | BLKH | Longer decay and more modulation | Open the damping filter from 700 Hz to 6.5 kHz | Sustain the tank |
| B | SHIM | 0–85% octave-up blend | 1.5–12 s nominal decay | Keep feeding the tank |
| B | COMB | 40–650 Hz pitch | 20–93% resonance | Keep resonating |
| B | FRZE | 0.5× to 2× speed, 1× at centre | 300 Hz–10 kHz low-pass | Sustain the captured audio |
| B | DUCK | Short tap from 1/32 to 1/8, long tap three times later | 14–84% feedback | Maintain ducking |
| C | FSHF | −50 to +50 Hz with a 48–52% dead zone | 0–85% feedback | Keep shifting |
| C | TERA | 120–450 ms dispersive echo | 23–94% feedback and brighter tone | Keep feeding the delay |
| C | SPRG | 46–95% tank feedback | Dark to bright metallic tone | Keep feeding the tank |
| C | CRYS | 1/8, 3/16, 1/4, 1/2 | 0–88% feedback with stronger damping | Keep shifting repeats |
| C | PONG | 2:3, 3:4, 4:6 or 6:8 sixteenths | 0–90% feedback and 50–100% width | Keep feeding the delay |
| C | MPTC | Left down, right up by 3–18 cents | 12–28 ms centre delay and 0–40% feedback | Keep detuning |
| D | PLUK | MIDI notes 43–79 | 0.2–3 s nominal decay | Keep exciting the string |
| D | PHAS | 4, 2, 1 or 1/2 bar sweep | Resonance | Keep sweeping |
| D | RESO | 4, 2, 1 or 1/2 bar sweep | 0–91% feedback | Keep feeding the echo |
| D | CHOR | 0.1–0.767 Hz | Modulation depth | Keep modulating |
| D | RING | 20–700 Hz carrier | 900 Hz–10.8 kHz low-pass | Keep modulating |
| D | VORT | 1/32, 1/16, 3/32 or 1/8 spacing | 0–87% feedback | Keep rotating |

PLUK excites the string with the first 8 ms of each attack. For sustained audio without new attacks it re-excites the string from the input at eighth-note intervals. VORT rotates four taps over a bar. The default uses 1/16 spacing and 35% feedback. GATE defaults to 1/16 at 42% width. DUCK reduces echoes on low-frequency peaks.

![Page C with both slots active, host preview](club-c.png)

CRYS uses two 30 ms Hann grains for an octave up on each feedback pass. Its first echo keeps the source pitch. PONG cross-feeds the left and right taps. Both crossfade timing changes over 576 frames. TERA uses eight all-pass stages per channel. SPRG has three modulated all-pass stages per channel and a four-line tank. FSHF uses two six-stage all-pass branches per channel. MPTC uses complementary windowed taps. Each feedback loop uses a linearly interpolated tanh table.

ROLL and FRZE collect pre-roll only while enabled. Hold the pad or engage HOLD to lock the audio. An early request must remain active until a full loop or 120 ms of stereo history respectively becomes available. Until capture the other bank can be heard alone. When neither touch nor HOLD remains, or the bank is bypassed, playback fades over 864 frames (18 ms). Fresh pre-roll starts after release if the bank is enabled. The right channel of FRZE runs 0.3% faster for width. COMB uses a 1.5% longer delay on the right.

SPIR is free-running. REVR follows tempo and accepts a new hop at the next grain boundary. Both use 180 Hz feedback high-pass filters. SHIM feeds two complementary Hann taps through each of four reverb lines at twice the write speed. Its decay display gives the nominal feedback setting. Damping, pitch shifting and saturation also affect the audible tail.

Tap **SYNC** in the upper left of the DD-7 pad to switch to **FREE** time. Tap again to restore musical divisions. For ROLL, play a beat before touching the pad. Changing the division moves the endpoint while preserving the start of the captured transient.

Tap quarter notes on the upper-left **BPM / TAP** tile to set the tempo. Hold for **700 ms** to start automatic tracking. Tap the **1–4 / CPU** area to switch between LINK and audio detection or return from manual tempo to LINK. [Automatic tempo and confidence limits](auto-tempo.md)

## Display and input

The pad spans X 6–473 and Y 54–217. The crosshair spans X 7–472 and Y 77–199. Its centre moves within X 13–465 and Y 81–191 so the dot clears the labels. HOLD changes it to red. The renderer restores the grid and current waveform under the previous row, column and 9 × 9 dot box.

In an earlier muted SRAM profile, 1,183 automatic cursor updates took 25,061,040 DWT cycles, averaging about 98 µs per update at 216 MHz. At one move per 33 ms UI frame that is about 0.30% of the frame period. This measures the cursor routine including interrupt preemptions, excluding other UI and audio work. A host test compared the plot pixel by pixel over 100 moves and alternating waveforms, then checked release and HOLD.

The logo appears for 2.4 seconds while the audio engine runs. It uses a 264 × 110 emblem and a 20 px Montserrat Medium caption with 4 px tracking. The 480 × 272 display and touch coordinates rotate together for rear-facing connectors.

- The foreground polls up to five FT5336 contacts every 5 ms. A drag keeps its FT5336 contact ID until release. Sliding past the pad clamps the coordinates at the edge without pressing other controls. A second finger can still operate the buttons, even when the controller reorders the contacts. A bitmask of rising edges handles the buttons separately. Drawing runs on a slower schedule, about 33 ms per frame.
- The 6 px outer margin and 4 px gutters separate controls. The bottom effect keys start at X 6, 71, 135, 200, 265 and 329, Y 222. PAGE starts at X 394. All seven keys are 44 px high.
- The upper row runs from Y 6 through 49. TAP occupies X 6–97, the beat and clock source area X 102–161, slot 1 X 166–225, slot 2 X 242–301 and HOLD X 306–354.
- CPU estimates audio block load against 288,000 cycles. It refreshes every 250 ms and turns amber at 60% and red at 80%. A smoothed average can hide short spikes.
- Each input channel has 12 LEDs centred at X = 370 + 9i, Y = 20 or 35. An 81-byte mask blends each changed LED into ARGB8888 every 40 ms. Green thresholds are −24, −20, −16, −12, −9, −6 and −3 dB. Blue starts at 0, +3 and +6 dB. Red marks +10 dB and PK. **0 dB on the panel equals −12 dBFS**. PK starts at 32,000 PCM counts. RMS rises immediately and falls at 18 dB/s. A single peak holds for 400 ms and falls one step every 80 ms.

## Real-time operation

The foreground publishes two independent `FxControlBus` records in one atomic `FxSeriesControl` snapshot. They share tempo and tap events. Each slot fades in over 576 frames (12 ms). Bypassing a delay, reverb or comb ramps its input down over 576 frames. Its wet return stays audible while its feedback decays. Bypass releases freeze and keeps the tail's XY and tempo settings independent of subsequent pad edits. Replacement uses two 288-frame ramps with a module reset at the next block boundary, about 12.67 ms total for 64-frame blocks. History counters mask stale samples without clearing whole buffers in an IRQ.

With both slots engaged, an interpolated tanh curve limits the stereo FX1 output before the 16-bit FX2 input. A second limiter on the master uses the same ±0.98 ceiling. Solo operation uses one limiter. When FX1 spills, FX2 receives its wet tail plus the live source restored over 12 ms. A soft knee protects the sum near full scale. When FX2 spills, the FX1 wet return fades in alongside the FX2 tail. With both bypassed, only the two wet tails can reach the DAC. An effect change within the same slot fades out the old module before reusing that pool.

The audio thread tests both channels against −75 dBFS (5.827 PCM counts). After the input closes, every above-threshold block restarts a 4,800-frame silence count. For sparse echoes, the quiet window is at least the current or target delay span plus one 64-frame block. Reverse uses four times the longest pending hop and BLKH allows for its longest modulated line. Once quiet, the module stops processing. With both modules idle the engine writes exact zero PCM.

| Buffer | Bytes |
|---|---:|
| TAPE | 1,536,008 |
| ROLL | 384,000 |
| PLAT | 42,400 |
| DD-7 | 908,288 |
| BLKH | 204,800 |
| SPIR | 307,216 |
| SHIM | 98,304 |
| REVR | 1,536,008 |
| COMB (DTCM) | 9,760 |
| FRZE | 46,080 |
| TERA / CRYS / PONG (shared long line capacity) | 784,000 |
| SPRG tank | 32,768 |
| MPTC (DTCM) | 12,288 |
| TERA / SPRG all-pass (DTCM) | 4,096 / 1,536 |

The LCD owns the first 2 MiB. Two 32-byte aligned unions occupy 3,072,064 bytes of NOLOAD SDRAM, including 48 padding bytes. FX1 starts at `0xC0200000` and FX2 at `0xC0377020`, each with 1,536,008 usable bytes. The short unions use 12,288 DTCM bytes each. In this V2 Flash build they start at `0x20001350` and `0x20004350`. FSHF and MPTC require no SDRAM for DSP. DMA rings remain at `0x20010000` and `0x20010200`. [Memory map and DMA](phase1-configuration.md)

## Input recovery

One missing FT5336 report leaves the gesture active. A failed read or invalid count that persists for 50 ms releases momentary contacts, cancels a pending long press and leaves a deliberate HOLD intact. Lift all fingers once to rearm after this recovery. If PAGE and a tab overlap, release the tab first and then tap it on the new page. This avoids selecting a different effect under the same finger.

## Building

See the [V2 build and verification guide](../README.md#build-the-release).

## Earlier board and host records · December 2026

These records cover several builds. The [release notes](https://github.com/zedmithat/zed-fx-mini/releases/tag/v2.1.2) identify the distributed binary.

### Sixteen effects · 15 December 2026

All 13 host suites passed. The series test compared 256 ordered pairs with two sequential solo renders on the same PCM. Eleven spill references include TERA, CRYS and PONG. At 60 BPM bypass after an impulse preserved TERA's 450 ms echo, CRYS's 2 s echo and PONG's 1.5 / 2 s taps plus their feedback returns. Tone tests checked frequency shift direction and image rejection, opposite micro-detuning and octave feedback.

The first trial of SHIM twice reached 144,304 cycles and tripped the 144,000-cycle protection. The final DSP uses selective O3, inline interpolation and interleaved Hilbert stages. The guard remains unchanged. The [38-case muted SRAM run](../tests/evidence/club16-2026-12-15.csv) completed with 86,208 processed blocks at readback, no stream faults and a global peak of 136,806 cycles. Each case spans 2,048 blocks with 32 settling blocks excluded from case peaks. The cycle budget is 288,000 per block. Module means aggregate calls across all cases, including tails. Callback peaks include audio infrastructure, metering and the diagnostic. Badge samples are smoothed. Build with `-DPHASE1_SRAM=ON -DXONE_CLUB_UI=ON -DSIGNATURE_BOARD_PROFILE=ON`. Read `module_stats` (peak, sum, count), `pair_peaks`, `pair_blocks` and `pair_cpu` via SWD after `signature_profile_done`.

The operator confirmed page and slot switching. The final UI-only change added per-slot page recall and passed the host test with two active Page C effects while browsing A and B. It followed the muted DSP profile. The listening image ran from SRAM. Analog listening and extended mixer tests remain pending.

| Image | SHA-256 |
|---|---|
| Listening SRAM | `8DB6F2AB534B31D48553E64963BC0AA1AE5BD5C15730BA7FCB71994D6FE5BFA8` |
| Muted profile | `AA81934555195A186B242F42F9B277E05B1EFEAF25FC41DB205E9E1EE6095503` |
| Programmed and verified Flash | `0C3DA759988EDA7ABB7FFF57BA7B08A247350E8B634CD5411878CE2E6CABF626` |

ST-LINK verified 118,588 bytes at `0x08000000`. After software reset, VTOR pointed to Flash. Slot 1 started on TAPE and slot 2 on DD-7 with slot 2 focused. Both slots and latches were off. Page recall lasts until reset.

The initial SWD Hot Plug snapshot showed 17,518 completed blocks and a live stream. The operator then observed AUDIO STOPPED 5. The retained DTCM snapshot under hardware reset showed 17,519 completed blocks, STREAM_ORDER, owners=2 (TX only), expected_half=1 and max_block_cycles=12,154 (56.3 µs). Both slots were off. This places the fault immediately after the live read. Debug access is a possible contributor. The snapshot does not identify which callback arrived next or establish causality. For listening, end the programming session with reset and leave the running Flash image detached from debug polling. Keep both order and timing guards enabled.

After reset with no further SWD polling, the operator confirmed that the menu and PAGE control worked. Audio listening and long-duration operation remain unverified.

### Spillover bypass · 14 December 2026

All 12 host suites passed. Each of the eight tail effects was compared against the same processor with a manually ramped input. The bypassed processor received a continuing full-range signal and OFF-state control edits. The reference received zeros after the ramp. The comparison allowed reference values below six PCM counts after retirement. Other checks covered separate left/right impulses across A and B bypass, an untouched sentinel in the idle SPIR ring after 4,800 quiet frames, exact silent output, OFF-state pad touches and 864-frame looper releases.

On the STM32 board the muted SRAM profile ran each pair for 2,048 blocks with a control sweep, A off, B off, both on with HOLD, then both off. The first 32 blocks of each window are excluded from its peak. The maximum sampled smoothed percentage uses the same rounding as the CPU badge. SWD reported completion at readback with 54,517 total blocks, zero stream faults and a global peak of 131,914 cycles at 216 MHz. The software stop threshold is 144,000 cycles. The entire DMA period is 288,000 cycles. Synthetic timing results do not cover analog noise, audible artifacts or long sets.

| A | B | Counted blocks | Max avg | Peak cycles | Peak µs | Peak load |
|---|---|---:|---:|---:|---:|---:|
| TAPE | DD-7 | 2014 | 26% | 85001 | 393.5 | 29.51% |
| TAPE | BLKH | 2017 | 36% | 116977 | 541.6 | 40.62% |
| TAPE | SHIM | 2017 | 34% | 111663 | 517.0 | 38.77% |
| TAPE | COMB | 2016 | 22% | 72109 | 333.8 | 25.04% |
| TAPE | FRZE | 2014 | 25% | 83657 | 387.3 | 29.05% |
| SPIR | DD-7 | 2015 | 25% | 83137 | 384.9 | 28.87% |
| SPIR | BLKH | 2018 | 35% | 110581 | 511.9 | 38.40% |
| SPIR | SHIM | 2017 | 33% | 103288 | 478.2 | 35.86% |
| SPIR | COMB | 2016 | 19% | 66125 | 306.1 | 22.96% |
| SPIR | FRZE | 2014 | 23% | 74062 | 342.9 | 25.72% |
| ROLL | DD-7 | 2015 | 25% | 79768 | 369.3 | 27.70% |
| ROLL | BLKH | 2017 | 36% | 110678 | 512.4 | 38.43% |
| ROLL | SHIM | 2017 | 33% | 104727 | 484.8 | 36.36% |
| ROLL | COMB | 2016 | 19% | 64561 | 298.9 | 22.42% |
| ROLL | FRZE | 2016 | 24% | 79954 | 370.2 | 27.76% |
| PLAT | DD-7 | 2014 | 32% | 101225 | 468.6 | 35.15% |
| PLAT | BLKH | 2016 | 42% | 131914 | 610.7 | 45.80% |
| PLAT | SHIM | 2017 | 41% | 126929 | 587.6 | 44.07% |
| PLAT | COMB | 2017 | 26% | 84743 | 392.3 | 29.42% |
| PLAT | FRZE | 2016 | 31% | 92830 | 429.8 | 32.23% |
| REVR | DD-7 | 2015 | 26% | 84002 | 388.9 | 29.17% |
| REVR | BLKH | 2017 | 36% | 115617 | 535.3 | 40.14% |
| REVR | SHIM | 2018 | 34% | 107257 | 496.6 | 37.24% |
| REVR | COMB | 2016 | 21% | 66778 | 309.2 | 23.19% |
| REVR | FRZE | 2014 | 25% | 76855 | 355.8 | 26.69% |

Both image layouts passed verification. The listening build was first started in SRAM and subsequently programmed to Flash. Headphone and mixer checks remain pending.

| Image | SHA-256 |
|---|---|
| Listening SRAM | `A0F8D15C7241CF7C7B2B7BC45F8426760B507E937239FC3FE5556D6CB2E5DFD6` |
| Muted SRAM | `F7251D2D4E230B11C8BD0E4B43C616202C676A58E041890674197AF67DBA6177` |
| Flash file | `455BDBC13CD1EF35DD778966B1FB2DFC81E6E438AB6AA7BE8634AE5D090BD049` |

### Earlier dual series · 14 December 2026

All 12 host suites passed. The four routes were checked for impulse timing and silence. On a deterministic stereo input, each of the 25 combinations matched the cascaded single-bank PCM renders after the transition and capture ramps. Separate tests cover focus changes, early ROLL capture, the XY cursor, touch bounds, per-bank enable and retained DD-7 freeze. Both SRAM and Flash builds passed the ELF checks.

On the board the muted SRAM profile used deterministic loud and quiet bursts, cursor movement, HOLD and tempo changes. Each pair had a nominal 2.048 s window. The average column reports the maximum sampled smoothed CPU estimate, rounded like the display, from block 256 onward. Peak cycles include cache maintenance, metering, tempo input, DSP and the muted probe. The first 32 blocks per pair are excluded from per-pair peaks. The global maximum includes transitions. SWD reported completion, 41,790 blocks at readback, zero stream faults and 133,434 cycles maximum against a 144,000-cycle software guard and 288,000-cycle period. This short synthetic run does not establish analog audio quality or a universal timing bound.

| A | B | Counted blocks | Max avg | Peak cycles | Peak µs | Peak load |
|---|---|---:|---:|---:|---:|---:|
| TAPE | DD-7 | 1503 | 25% | 76048 | 352.1 | 26.41% |
| TAPE | BLKH | 1504 | 36% | 108537 | 502.5 | 37.69% |
| TAPE | SHIM | 1503 | 34% | 103507 | 479.2 | 35.94% |
| TAPE | COMB | 1503 | 19% | 59812 | 276.9 | 20.77% |
| TAPE | FRZE | 1504 | 23% | 74851 | 346.5 | 25.99% |
| SPIR | DD-7 | 1504 | 23% | 70259 | 325.3 | 24.40% |
| SPIR | BLKH | 1504 | 36% | 106570 | 493.4 | 37.00% |
| SPIR | SHIM | 1503 | 32% | 97050 | 449.3 | 33.70% |
| SPIR | COMB | 1504 | 18% | 52908 | 244.9 | 18.37% |
| SPIR | FRZE | 1503 | 22% | 68941 | 319.2 | 23.94% |
| ROLL | DD-7 | 1504 | 25% | 74857 | 346.6 | 25.99% |
| ROLL | BLKH | 1504 | 37% | 110986 | 513.8 | 38.54% |
| ROLL | SHIM | 1504 | 33% | 104796 | 485.2 | 36.39% |
| ROLL | COMB | 1503 | 19% | 61148 | 283.1 | 21.23% |
| ROLL | FRZE | 1504 | 23% | 72641 | 336.3 | 25.22% |
| PLAT | DD-7 | 1503 | 32% | 95600 | 442.6 | 33.19% |
| PLAT | BLKH | 1505 | 45% | 133434 | 617.8 | 46.33% |
| PLAT | SHIM | 1504 | 42% | 124546 | 576.6 | 43.25% |
| PLAT | COMB | 1504 | 27% | 80636 | 373.3 | 28.00% |
| PLAT | FRZE | 1504 | 31% | 94735 | 438.6 | 32.89% |
| REVR | DD-7 | 1506 | 24% | 71110 | 329.2 | 24.69% |
| REVR | BLKH | 1505 | 36% | 108130 | 500.6 | 37.55% |
| REVR | SHIM | 1504 | 33% | 99636 | 461.3 | 34.60% |
| REVR | COMB | 1504 | 18% | 54308 | 251.4 | 18.86% |
| REVR | FRZE | 1504 | 23% | 70996 | 328.7 | 24.65% |

Listening SRAM SHA-256 `2892082B961476DCDE32655999BE344E9FFBB405E0046D328E19A011371B53E2`. Muted profile SHA-256 `B99240D357CCBBF046F8DDA8DD5DA7A55E54C69D4E3DFEFAC15C94BA60A25F08`. The earlier dual series Flash image was subsequently programmed and verified using ST-LINK. Its SHA-256 was `17DDFB93CDB60956DBBAFCF3AAD5CBD80801D24A7E48C34B8454FE2630EAC610`.

### Earlier single-effect host tests

- DD-7 covered 24 time settings, pitch during time sweeps and feedback response. At maximum Y, second-to-first repeat RMS ratios were 0.022 at 100 Hz, 0.890 at 1.2 kHz and 0.423 at 12 kHz. Two 600 s freeze tests matched the original stereo samples for 2,000 and 48,000 frame loops. BLKH measured 289.5 PCM RMS after 30 s of HOLD with the input closed.
- ROLL covered all five divisions at 60, 120 and 180 BPM, anchored resizing, wrap crossfades and an independent stereo high-pass reference. GATE covered five rates, TAP, simulated MIDI phase and asymmetric envelopes at 15% and 85% duty. DRIV covered DC, harmonics and maximum-drive peaks in OPEN.
- All eight modules ran with prefilled SDRAM, silence, 256-frame selection ramps, cancelled transitions, variable block sizes and in-place stereo processing.

### Five-slot bank measurements

On the full-axis cursor SRAM build the operator confirmed clean release after rapid diagonal drags and a stationary red cursor with HOLD. The audio stream was live with zero stream faults. The touch error counter was stable at 2,196 while valid reports advanced from 2,169 to 2,585. Startup errors remain under investigation.

The bank browsing revision passed all eleven host suites. The DD-7 regression compared 45 stereo blocks against a frozen reference while browsing both pages. All samples matched. On the board, the operator confirmed that BANK preserved DD-7 and HOLD, then choosing REVR released HOLD. Startup touch errors remained at 1,747 across two subsequent reads while valid reports increased. The cause of the startup errors remains unresolved.

On 14 December 2026 the completed SRAM run reported 212,418 blocks, `signature_profile_done=1`, `stream_fault=0` and a maximum of 78,992 cycles across all modules. Eleven host suites passed, including reverse impulse order, grain length changes, stereo comb delay, three freeze speeds, 18 ms release, octave generation and bank switching. The linked SRAM and Flash images passed the memory check. Only the SRAM build was run on the board for this revision.

The muted SRAM profile uses synthetic bursts and quieter input. Each new effect has 3,072 blocks with control changes, including 60 and 180 BPM. DWT measures the callback from RX invalidation through TX clean. Percentages use the full 288,000-cycle period. The software guard remains 144,000 cycles.

| Effect | Peak cycles | µs | Peak load |
|---|---:|---:|---:|
| SPIR | 32,989 | 152.7 | 11.45% |
| SHIM | 67,196 | 311.1 | 23.33% |
| REVR | 29,987 | 138.8 | 10.41% |
| COMB | 27,462 | 127.1 | 9.54% |
| FRZE | 45,524 | 210.8 | 15.81% |

An earlier SHIM build tripped the guard at 145,045 cycles. Interleaving tank and pitch lanes in SDRAM and interpolating a startup-generated tanh table brought the observed peak below the guard. These tests measure execution time. They do not assess analog sound quality.

### Earlier eight-effect board measurements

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

The original eight-effect release image occupies 86.28 KiB of Flash (8.43%). Static storage uses 7.99 KiB of DTCM (12.49%, excluding runtime stack), 1 KiB of SRAM1/2 (0.39%) and 2,521.03 KiB of SDRAM (30.77%, excluding unused reservations).

For the original two loopback captures run the command below. The third recording is [the round-LED capture](../tests/evidence/loopback-round-led-2026-12-12.bin). These tests measure converter and buffering latency, excluding intentional musical delays and any external mixer.

```powershell
python tests/analyze_latency.py tests/evidence/loopback-2026-12-11.bin tests/evidence/loopback-unified-2026-12-12.bin
```

Earlier development records cover [TAPE](dub-delay.md), [FILT](dj-filter.md), [ROLL](beat-roll.md), [PLAT](stereo-reverb.md) and the [four-effect controller](performance.md).
