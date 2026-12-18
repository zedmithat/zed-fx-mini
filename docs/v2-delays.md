# V2 · Stage 5 | DD-7 and TAPE

17 December 2026 · 48 kHz stereo · two slots · wet returns only

## Listening

The demo directory in the local archive contains matched 16-bit stereo WAVs rendered by the two-slot C engine. Use the same monitor level for both versions. No output normalization was applied. The source is an original 128 BPM loop.

- **chain-before / chain-new** isolate the correction to the first Stage 5 listening build. DD-7 runs in slot 1. At 4 seconds slot 2 enables TAPE and at 11 seconds it switches off. Both pads are at X 50%, Y 75%.
- **dd7-before / dd7-new** compare calibrated Stage 4 with Stage 5. Listen for the pitch travel in FREE mode from 4.8 to 6.6 seconds and a frozen repeat from 7 to 9 seconds.
- **tape-before / tape-new** use the same automation with tempo divisions. Listen to the spaces between hits. The first hit remains on time. Only the recirculating path receives motor modulation.

## Signal path

DD-7 preserves the input high-pass, ping-pong routing, feedback range, 250–650 Hz loop high-pass and time mapping. The Q14 delay now limits the change of read velocity to 16 units per frame. A full velocity change from rest to 0.75 sample/frame takes 768 frames. Feedback darkens as regeneration rises. The low-pass coefficient is 0.4988 − 0.085 r² and the saturator input gain is 1.25 + r² with inverse gain after saturation. Freeze blends the last 144 output samples towards a saved pre-roll using a smoothstep curve. The immutable loop anchor never receives the splice.

TAPE retains its beat-synced first hit and 480-frame tap change. A linked pair of 0.53 Hz and 4.1 Hz oscillators moves only the feedback read head, with a 2.2–15.8 sample delay. The return filter and bounded soft knee are inside the feedback path. The fully held cycle bypasses this coloration. The two short histories reuse the same per-slot scratch union. Neither delay allocates memory in the interrupt.

## Series correction

The first hardware listening test exposed a lower return when adding TAPE after DD-7. A fixed −6 dB TAPE output trim had been calibrated for a standalone return. Keep both solo trims. Increase only the already processed DD-7 send to TAPE by up to 5.25 dB. The gain follows the first slot route and a soft knee begins at 24,576 PCM counts after gain. No raw input is added to the output. A cold TAPE following an already running DD-7 records at full feed while the original wet return stays audible, then the normal 576-frame fade moves to the cascade. Simultaneous startup from silence retains the full series latency. This is a fixed correction for this order, without automatic leveling.

## Reproduction

Run `tests/run-host.cmd` from an x64 Visual Studio developer shell. Run `./tools/measure-levels.ps1 -DelayVoice` from developer PowerShell with Python and NumPy to build the renderers, run the synthetic cases and create the listening files under build-delay-voice/demo. Add `-Fixtures ../build-host` for the original private calibration sources. Their audio is excluded from the archive. Use `./tools/build-v2.ps1 -ReferenceDelays` to reproduce the three calibrated Stage 4 image hashes. The normal build enables both voicing and return trims.

See the [host results](../tests/evidence/v2-delays/host.txt), [DD-7 analysis](../tests/evidence/v2-delays/dd7.json), [TAPE analysis](../tests/evidence/v2-delays/tape.json), [series levels](../tests/evidence/v2-delays/series-levels.csv) and [board profile](../tests/evidence/v2-delays/board.csv).

## Scope of the results

- In the host renderer, a 1 kHz pulse at 120 BPM and X 50% produced an identical first echo in both builds. At Y 90% the 8 kHz to 1 kHz balance changed by −15.31 dB from echo 1 to echo 4 on DD-7 and by −33.37 dB on TAPE. These are relative spectral changes. The first echo times were 250 ms and 500 ms respectively.
- Frozen DD-7 and TAPE stereo cycles repeated exactly over 60 simulated seconds at the middle setting. DD-7 also passed the 600-second checks at periods of 2,000 and 48,000 samples. With a 997 Hz tone, the measured energy below 100 Hz including DC in a held DD-7 loop fell from −44.65 to −89.77 dBFS. This specific test stresses the seam.
- The [matched-grid check](../tests/evidence/v2-delays/level-check.txt) compared four sources, five points and two windows. All 560 renders for the other 14 effects retained their Stage 4 hashes. Only the per-effect medians are constrained, not all combinations of input, tempo or pad position.
- K-weighted wet stereo levels for DD-7 → TAPE relative to DD-7 alone moved from −5.94…−4.32 dB to −0.73…+0.66 dB in eight 8-second evaluation windows at X 50%, Y 75%. At 128 BPM the original switch muted the return after the first 576 frames until the 22,500-frame TAPE tap arrived. The revised output matches DD-7 alone up to that tap. The 256-pair test uses a compensated independent TAPE input as its reference for this pair. For 15 high-input pad tests the output remained within the existing limiter ceiling.
- A separate [muted hardware run](../tests/evidence/v2-delays/board.json) completed 38 scenarios. The largest block cost was 110,699 of 288,000 cycles with BLKH → BLKH. TAPE → DD-7 reached 94,939 cycles. This profile does not exercise the reverse order DD-7 → TAPE. Both snapshots had zero faults and resyncs. The profile registered no user touch. No new physical round-trip timing was measured.
- [Image verification](../tests/evidence/v2-delays/images.txt) retained 3,072,064 bytes of shared FX storage and added 32 bytes of static BSS compared with Stage 4. The listening image was verified at 0x20010400 in volatile SRAM. The flash image is an offline candidate only.
