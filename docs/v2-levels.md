# V2 · Stage 4 | Wet return levels

17 December 2026 · Club · 48 kHz stereo · 16 effects · two slots

Each effect receives a constant [wet trim](../audio/return_trim.h) after its DSP and before tail monitoring, stage routing and limiting. No envelope follower, makeup compressor or extra buffer is involved. Feedback coefficients, pad axes, clock, HOLD and capture logic are unchanged. The wet signal from slot 1 is the input to slot 2 when both are enabled. Its level can affect a nonlinear second effect. Two effects can also attenuate the same frequency range. A single-effect match cannot guarantee a match for every cascade.

## Level comparison

For each effect, compare the last four seconds of a six-second render with the corresponding source using a stereo K-weighted energy ratio in dB. The FFT implementation uses the magnitude responses of a shelf and a high-pass at 48 kHz. This is a relative comparison without loudness gating. The target around −5.5 dB relative to the send is a design choice to retain some return headroom. Trims are in half-decibel steps. The range below is the difference between the highest and lowest of **16 medians**, each drawn from 20 results. It is not a per-note or peak bound.

| Window | Stage 3 spread | Stage 4 spread |
|---|---:|---:|
| First six seconds | 16.758 dB | 1.989 dB |
| Start offset 8.3 s | 16.472 dB | 1.167 dB |

The [per-effect table](../tests/evidence/v2-levels/comparison.csv) includes both windows. Each uses two generated 128 BPM loops and two existing 48 kHz stereo fixtures (estimated 123.5 and 128 BPM). Both generated loops wrap at 7.5 seconds. The second window shifts time on the same sources. Peak input is fixed at 47% of full scale per excerpt. XY points are (0.5,0.5), (0.25,0.30), (0.75,0.70), (0.20,0.80), (0.80,0.20). ROLL and FRZE start after pre-roll. Their output depends strongly on the captured passage. Do not apply extra gain to compensate for a silent capture.

## Verification

- The previous three build hashes were reproduced with `./tools/build-v2.ps1 -ReferenceLevels`. The V1 reference comparison runs without the new trims. The 40,960,000-sample equality result only applies to that untrimmed render.
- [Host checks](../tests/evidence/v2-levels/host.txt) run the series suite with trims both disabled and enabled. The selected SPIR → COMB spill sample now crosses two −6 dB gains. Its regression checks 3,683 ± 3 counts at the original sample index in both spill directions. The previous assertion is retained for the original path. All 256 ordered pairs, 11 spill references, idle mute and peak limits were checked. The 640 musical comparisons include a bit-exact unity check for MPTC.
- One [muted board run](../tests/evidence/v2-levels/board.json) of [38 cases](../tests/evidence/v2-levels/board.csv) completed with zero faults or resyncs. BLKH → BLKH reached 111,013 cycles (38.55% of 288,000), below the unchanged 144,000 safeguard. The CSV baseline column refers to Stage 1. [Image checks](../tests/evidence/v2-levels/images.txt) show a 364-byte increase in the Flash candidate and no increase in static audio memory.
- The temporary listening build was loaded into SRAM. The operator reported balanced levels among COMB, DD-7 and BLKH on the same music at the pad centre. The remaining thirteen effects have host measurements. A full listening sweep, mixer validation and extended testing remain open. No persistent installation was made.

## Repeat the measurement

From a Visual Studio x64 developer PowerShell with Python and NumPy, run `./tools/measure-levels.ps1`. This compiles both host renderers, runs the two generated sources and writes listening WAVs under build-levels/demo. Supply `-Fixtures ../build-host` with the two original local files auto-track-1.wav and auto-track-2.wav to reproduce all four sources and run the full regression. Only their [hashes](../tests/evidence/v2-levels/fixture-sha256.txt) and metrics are included here.

The short before and balanced WAVs play COMB, BLKH, TAPE and SPRG in order. Each clip lasts 3.75 s and uses the same original 128 BPM loop at the pad centre. There is no normalization of the wet renders. The all-effects versions play pages A, B and C in order.
