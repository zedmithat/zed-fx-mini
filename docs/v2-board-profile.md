# V2 · Muted SRAM timing measurements

See [Stage 2](v2-stage2.md) for the subsequent recovery test, touch diagnostics and timing comparison.

17 December 2026 · 216 MHz STM32F746G-DISCO · STM32CubeProgrammer 2.24.0 · ST-LINK V2J48M35 · 3.24 V

**Scope.** The same 120,944-byte profile image ran three times at 0x20010400. Programming and byte verification targeted SRAM only. The image SHA-256 was `F36F6379B942754C0C6794154DC39FEC39D5652978EE3CAEEEB2484A53C181FA`. TX was muted and the loopback pilot remained unarmed. The board was hardware-reset after the last run. No production Flash programming or polling was performed.

| Run | Complete cases | Blocks at first read | Peak cycles | Stream code at first read | Follow-up |
|---|---:|---:|---:|---:|---|
| 1 | 38 | 84,277 | 138,038 | 0 | Explicit halt for readout. No later snapshot before restart |
| 2 | 38 | 84,785 | 136,585 | 0 | Explicit halt for readout. Code 5 at the same block after disconnect |
| 3 | 38 | 84,903 | 138,247 | 0 | No explicit halt. After 5.14 s, 88,760 blocks and code 0 |

Every measurement window finished with signature_profile_done = 1, no recorded stream fault and zero CFSR/HFSR. Each included 2,048 warm-up blocks and 38 windows of 2,048 blocks. Timing counters exclude the initial settling portion of each case. The global maximum includes transitions. The measurement spans the DMA reuse check through TX cache cleaning. HAL entry, the first DMA owner's interrupt and post-measurement bookkeeping are excluded. The UI load badge is smoothed and sampled.

## Timing margin

SHIM → SHIM reached 138,247 cycles (640.03 µs, 48.002% of 288,000). The maximum sampled badge was 44%. The 144,000-cycle protection threshold left 5,753 cycles (26.63 µs). Seven cases exceeded the proposed 115,200-cycle engineering target. The worst cycle count exceeded the single V1 record by 1,441 cycles. V2 times the reuse checks as well, and this comparison takes the worst of three runs. No speed improvement is established.

## Post-measurement stop

The second run's first snapshot had no fault. The next snapshot showed STREAM_ORDER, GUARD_WRONG_HALF. TX reported half 0 while half 1 was expected. Previous owners were 0, TX NDTR was 30 and RX NDTR was 34. The block count stayed at 84,785. This event occurred before the next DSP block. It did not trip the cycle limit.

![Actual board framebuffer after readout](../tests/evidence/v2-profile-stop-5.png)

Stopping the CPU while the peripherals advance is consistent with the observed event. Run 3 used identical firmware with HOTPLUG reads and no halt command. Its counter advanced by 3,857 blocks without a fault between snapshots. Avoid halting a live audio stream to collect timing data. This control does not establish the cause of all earlier code 5 events.

## Touch observations

Runs 1 and 3 produced 22,109 and 22,278 invalid-count reports respectively, with no valid reports or I2C transfer errors. The last invalid header was 0xFF in each run. In run 2 the operator touched the panel. The first valid report was at 8,259 ms, after 1,169 invalid counts. There were 21,074 valid reports, up to one contact, and no further invalid counts. The synthetic profile also drives the cursor. Its stale-release counter cannot by itself establish a lost physical touch. Confirm startup and real gestures on a listening build separately.

[Per-case timings and V1 comparison](../tests/evidence/v2-profile-2026-12-17.csv) · [Run metrics and post-read snapshots](../tests/evidence/v2-profile-2026-12-17.json)

This short synthetic test does not establish uninterrupted performance over a live set, analog latency, noise or audible quality.
