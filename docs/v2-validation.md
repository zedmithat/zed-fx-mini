# ZED FX MINI V2 · Engineering validation

17 December 2026 · STM32F746G-DISCO · Dual series · 16 effects

For the current build, see [Stage 2 measurements](v2-stage2.md). The offline record below predates the [three muted SRAM board runs](v2-board-profile.md). See that report for measured DWT peaks and a post-read stream stop. Listening and analog acceptance remain pending.

## Reference identity

The 92 files from the local reference archive matched the working project, including the uncommitted source. A fresh Arm build of that separate copy reproduced the known V1 binary byte for byte. No local firmware readback was used.

| Artifact | Bytes | SHA-256 |
|---|---:|---|
| V1 reference archive | — | `23EFCDE8ECEC092E8AA04760CA04F0EDBB278AC0242D463CDAF57B348A4B0A6B` |
| V1 Flash | 118,588 | `0C3DA759988EDA7ABB7FFF57BA7B08A247350E8B634CD5411878CE2E6CABF626` |
| V2 Flash | 120,048 | `5D7CCB95B8251827E04A17D236FBC3660A5723C8CE3D46AE8BCEA2BBA84B56D8` |
| V2 listening SRAM | 120,048 | `034AE3BDFCA6E15E648468C0BC5640C521641EE139387A62E04D2FCBAE3D4073` |
| V2 synthetic SRAM | 120,944 | `F36F6379B942754C0C6794154DC39FEC39D5652978EE3CAEEEB2484A53C181FA` |

## Review and changes

- **Timing.** The worst [historical board case](../tests/evidence/club16-2026-12-15.csv) used 136,806 cycles for two SHIM instances. That is 47.50% of the nominal period and 95.00% of the software limit. It left 7,194 cycles, or 33.31 µs at 216 MHz. V2 skips unchanged slot coefficient updates on unrelated publications. Its actual benefit and timing margin require measurement. UI controls and the automatic tracker cannot overwrite the synthetic profile through their regular foreground paths.
- **Stream diagnosis.** The first failing IRQ saves `audio_fault_snapshot` before shutdown. Code 5 distinguishes an unexpected half from a duplicate owner. Code 6 distinguishes TX, RX or joint reuse pressure from elapsed cycles. Code 7 records SAI errors. The detail appears on the LCD in the foreground. The snapshot includes previous ownership, half, counters, status registers and block index. The NDTR fields in a cycle-limit event are the values at entry. DWT now starts before reading those counters and finishes after TX cache cleaning. This excludes the first owner's IRQ, HAL entry, bookkeeping and exception return. It does not represent whole-system CPU use.
- **Control correctness.** On V1 a lost touch followed by invalid counts left the pad active. An overlapping PAGE and tab press briefly changed the selected effect. One TAP produced two phase revisions. V2 releases momentary gestures after 50 ms of failed polls, preserves latches, waits for a valid all-up report, suppresses conflicting tabs and publishes TAP phase with tempo once. Counters separate transport failures and invalid counts, report time to first valid poll and retain the longest error streak. An I2C stall can delay polling beyond the timeout.
- **Routing.** The private [series mixer](../audio/series_route.h) accepts raw PCM only for the interstage path. The final return accepts two wet buffers. Feed time is 576 frames, replacement is 288 down and 288 up with a reset at a block boundary, and capture release is 864 frames. Feedback tails wait at least 4,800 quiet frames below −75 dBFS and guard against pending sparse repeats. Both slots start OFF. UI PAGE memory is per slot and volatile.
- **Build safety.** Club is the default target. The profile and legacy loopback options cannot be enabled together. [Image verification](../tests/verify_image.py) checks the assigned ring order, map placement, both LCD buffers, profile capture, vector handlers, stack reservation, load extent and heap symbols. Earlier phases remain opt-in.

## Evidence

| Check | Result and limits |
|---|---|
| Baseline and V2 | 13 original host suites passed in the reference copy. All 14 V2 suites passed including the added DMA guard suite and expanded panel checks. |
| PCM equivalence | [256 ordered pairs](../tests/evidence/v2-pairs.csv), 1,250 blocks of 64 stereo frames each. Zero differences in 40,960,000 signed samples. Includes duplicate effects, moving XY, latch, tempo events and spill. A short trace does not cover every long echo. |
| Series properties | Independent solo renders, eleven spill comparisons, exact idle silence, capture releases and separate sparse echo checks at 60 BPM. Legacy single-effect tests exercise their own build variants. |
| Scheduler replay | Actual 38-case profile schedule plus warm-up, 79,872 blocks. Pre-mute output matched V1 across 10,223,616 signed samples with ideal foreground polling. No physical DMA, codec or LTDC traffic. |
| Display | Boot, DD-7, reverse and Page C RGB images matched pixel for pixel. The test injects MIDI Clock for EXT and uses a synthetic CPU value. |
| Tempo | Ten synthetic steady rates from 95 to 155 BPM with maximum observed error of 0.1 BPM. Silence, tempo changes, hats and gain tests are separate. Club recordings are pending. |
| Guard | Both owner orders, duplicate owner, unexpected half, 133,128 NDTR combinations and exact cycle boundary checked in C. No hardware interrupts simulated. |

[Host output](../tests/evidence/v2-host.txt) · [Image checks](../tests/evidence/v2-images.txt) · [Build instructions](../README.md#build-the-release)

## Linked memory

| Resource | Flash build | Location |
|---|---:|---|
| Loadable image | 120,048 B | 0x08000000 |
| DTCM data + BSS | 41,464 B | 0x20000000 to 0x2000A1F8 exclusive |
| Remaining to stack top | 24,072 B | Top 0x20010000, 8 KiB minimum linker reserve. No runtime watermark measured. |
| RX / TX | 512 B each | 0x20010000 / 0x20010200 |
| LCD front / back | 522,240 B each | 0xC0000000 / 0xC0080000 within the first 2 MiB |
| Two aligned SDRAM pools | 3,072,064 B including alignment | 0xC0200000 / 0xC0377020, NOLOAD |
| SDRAM probe | 1,024 B | 0xC04EE040 to 0xC04EE440 exclusive |
| Short DSP unions | 24,576 B included in DTCM | 0x20001350 and 0x20004350 |

The profile alone reserves 49,152 bytes at 0x20040000 for an optional loopback record. Its DTCM data and BSS use 42,552 bytes. Board init keeps MPU R0 cacheable for external audio, R1 uncached for the rings and R2 uncached for the LCD. R3 covers the profile record. SAI2 and DMA2 streams 4 and 7 have priority 1, LTDC and DMA2D 8, I2C3 and SysTick 15. Codec register values and readback logic are inherited. Analog isolation still needs a real measurement.

## Device acceptance checklist

1. Muted SRAM timing completed. For repeat measurements, use the [non-halting readout procedure](v2-board-profile.md). Collect all 38 case counters after completion, including SHIM → SHIM, CRYS → BLKH, BLKH → BLKH and TERA → SHIM. Require zero stream faults, nonempty cases and a peak below 144,000 cycles, including transitions. Keep the 64-word slack requirement.
2. Repeat listening and cold-start checks with the probe detached. Treat debugger-attached evidence separately. The historical code 5 followed a live SWD query. Causality remains open. Read postmortem state only after a stop. Inspect the first valid touch time, startup errors and runtime errors separately.
3. Measure a new analog loopback on both channels before any intentional FX delay. All 24 historical pilot trials measured 2.9797–3.0006 ms. V2 must independently meet the 5 ms target. Check real input levels, channel isolation, dry leakage, THD/noise and long wet tails with music. Keep capture wiring out of listening mode.
4. Measure stress across temperature and long sessions. Review the peak distribution before considering new effects. Persistent installation and publication require separate decisions.
