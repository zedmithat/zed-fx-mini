# Series gain and live handoffs • Stage 6

## Signal path

The final mixer accepts only wet buffers. A running processor continues to produce a wet return while another starts. During a live slot 1 addition, the input to slot 2 moves from the source to slot 1's wet return. During a live slot 2 addition, the output moves from slot 1 to the series return. The second input tap never connects directly to the DAC.

* Slot 1 and slot 2 use their unchanged solo trims. A 16 × 16 table corrects the second wet output before the final soft limiter. The table uses a bounded midpoint of the extreme pair medians from three pad configurations, rounded to 0.25 dB. Range is −3 to +6.5 dB with +3 dB maximum initial gain for captures. The previous DD-7 into TAPE interstage curve remains the sole correction for that pair.
* ROLL or FRZE in slot 2 makes one additional measurement per capture with a fully open first route. Weighting uses two 48 kHz biquads per channel for each signal. Source power uses a running reference with approximately 500 ms memory. After 240 ms of captured playback, the gain ramps over 50 ms. The correction is bounded between 0.5× and 5×, with a peak guard for boosts and a 20 PCM RMS floor. It stops measuring until rearmed. Moving X or Y by more than 0.06 restores the fixed coefficient. This deliberately leaves some quiet and spectrally sparse loops quieter.
* When adding a slot to an established processor, the route waits for actual wet output. PLAT, SHIM and BLKH wait at least 3,083, 3,529 and 5,000 frames respectively. REVR allows three half-grain periods for both Hann readers. At 128 BPM and X 50%, this means 703.125 ms of the previous wet effect before transfer. The wait is musical pre-roll. If the new signal remains silent the old wet path may continue longer. Neither a cold simultaneous start nor a solo effect gets this bridge.
* The 576-frame transfer to slot 2 estimates stereo correlation per block and smooths it per frame. Gain compensation is limited to about +3 dB at the midpoint. The correction cannot recover opposite-phase cancellation. Spillover reverts smoothly to the original solo gain. Capture release remains 864 frames. No IRQ allocation, FFT or new SDRAM buffer is required.

## Evidence and scope

[Results by pair](../tests/evidence/v2-series/results.csv) · [Summary](../tests/evidence/v2-series/overview.csv) · [Transitions](../tests/evidence/v2-series/gaps.csv) · [Board](../tests/evidence/v2-series/board.json) · [Case times](../tests/evidence/v2-series/board.csv) · [Build](../tests/evidence/v2-series/images.txt)

| XY in slot 1 and slot 2 | Previous within ±3 dB | New within ±3 dB | Individual renders within ±3 dB |
|---|---:|---:|---:|
| 50/75 and 50/75 | 57 | 256 | 1920 / 2048 |
| 50/50 and 50/50 | 41 | 256 | 1943 / 2048 |
| 25/30 and 75/70 | 60 | 255 | 1916 / 2048 |
| 72/62 and 31/43 at 137 BPM | unmeasured | 250 | 1926 / 2048 |

Each pair score is the median of eight K-weighted wet stereo energy differences against slot 1 alone. Each render lasts 10 s and the final 8 s are scored. Two generated loops and two local tracks were used at two offsets. The fourth setting uses different offsets and tempo, with the same recordings. Windows can overlap. These are relative levels, without integrated loudness gating or true-peak measurement. Of 8,192 individual results 7,705 fall within ±3 dB. The extreme values (−37.75 and +17.80 dB) involve very quiet input segments or captured passages. Reproducing silence as silence takes precedence over matching a target.

At 128 BPM with continuous deterministic noise and a live first slot, the longest run of digital zeros in the two seconds after adding slot 2 fell from 21,925 frames to one frame. Previously 143 pairs had at least 20 ms of silence. Now none do. The short relative power comparison uses 12 ms stereo windows every 1 ms with a one-count floor. Natural rests, user timing and single-processor replacement are separate cases. Solo PCM matched the reference in 1,024 comparisons across the two slots. The production-path test additionally covers replacement, fragmented blocks and both activation orders at 60, 120 and 180 BPM.

The muted 38-case hardware run reached 111,492 cycles per 64-frame block at 216 MHz on BLKH into BLKH, below the 144,000-cycle guard. No stream fault or resync occurred through block 88,328. No user touch was captured. The probe reported STM32F7508-DK and device ID 0x449 as in Stage 5. No fresh analog latency or all-pair board timing claim is made. Only SRAM was programmed. The flash image remains an offline build.

## Listening acceptance

The listener confirmed the menu and reported an uninterrupted, balanced DD-7 → REVR transition on the temporary SRAM build. This covers one ordered pair. No new analog loopback or full set of listening comparisons was performed.

## Reproducing

Use the usual Club build with XONE_SERIES_MATCH enabled, along with XONE_DELAY_VOICE and XONE_RETURN_TRIMS. The build script accepts -ReferenceSeries to reproduce Stage 5. All three reference images matched [the previous hashes](../tests/evidence/v2-delays/images.txt).

Run these in an x64 Native Tools command prompt with Python and NumPy on PATH.

~~~bat
tests\run-host.cmd
tests\run-series.cmd
~~~

The second command checks the table against [calibration.csv](../tests/evidence/v2-series/calibration.csv), compiles both host renderers and writes measurements and synthetic-only WAV examples under build-series. Absent the two private fixtures in ../build-host/auto-track-{1,2}.wav, the audit uses only the two synthetic sources and omits the four-source reference counts. To regenerate coefficients after deliberate recalibration use python tests/make_series_trim.py --write.
