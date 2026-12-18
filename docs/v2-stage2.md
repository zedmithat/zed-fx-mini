# V2 · Stage 2 | DMA recovery, touch startup and DSP timing

17 December 2026 · STM32F746G-DISCO · 216 MHz · 48 kHz · 64 stereo frames per half

## Board measurements

See the [case comparison](../tests/evidence/v2-stage2-profile.csv), [counter snapshots](../tests/evidence/v2-stage2-profile.json) and [Stage 1 results](v2-board-profile.md).

| Measured pair | Previous peak | New peak | New load |
|---|---:|---:|---:|
| SHIM → SHIM | 138,247 | 99,049 | 34.392% |
| CRYS → BLKH | 135,787 | 107,646 | 37.377% |
| BLKH → BLKH | 133,325 | 110,035 | 38.207% |
| TERA → SHIM | 119,862 | 96,579 | 33.534% |

Each column uses the maximum over three runs of the same 38-case schedule. All three runs completed with zero terminal faults and zero recovery attempts. Normal global peaks were 110,006, 109,619 and 110,035 cycles. The worst observed block took 509.42 µs with 157.25 µs left to the unchanged 144,000-cycle guard. Zero cases exceeded 40% of the nominal 288,000-cycle interval, down from seven. The maximum smoothed badge reading was 35%. No Flash was programmed. A hardware reset returned the board to its existing firmware.

## Recovery contract

Only a wrong expected half on an already live stream with no detected IO fault can open a resynchronization window. The diagnostic log retains the first mismatch and the DMA counters. The interrupted callback does no buffer work. During acquisition, each candidate requires fresh RX and TX callbacks for the same half, at least 64 DMA words before reuse on both streams, and at most 16 words of skew. The next pair must release the opposite half. Each released TX half is zeroed and cleaned separately. DSP resumes with a linear 512-frame gain ramp (10.67 ms). This limits the restart transient. Audio already missed during a stall cannot be reconstructed.

The budget is six subsequent callbacks and one attempt per boot. Subsequent order faults, duplicate callbacks, failed acquisition, IO errors, inadequate slack and the 144,000-cycle guard still stop the stream. The main loop retains its stalled-stream watchdog. Nothing restarts the codec or polls I2C from an IRQ.

A separate synthetic profile inverted only the expected half at block 256. The observed owner was TX on half 0 with TX/RX NDTR 128/133. Firmware logged one attempt, two muted halves, one recovery and zero terminal faults. Processed blocks advanced from 9,890 to 13,721 between live snapshots. This tests the recovery path under controlled conditions. It does not identify the cause of earlier field stops, reproduce a physical bus failure or measure audible recovery. Stage 1 data and the original stop record remain unchanged.

## Touch startup

An initial TD_STAT of 0xff with a confirmed controller ID is pending. The driver polls the status byte alone during this condition, verifies register 0xA8 against 0x51 once per second and records waits, probe attempts and probe failures separately. The first non-0xff status triggers a fresh contiguous report. A failed probe, a bus read failure or an invalid report after startup still counts as an error. The 50 ms release watchdog and lift-before-rearm behavior remain active. Synthetic cursor movement does not set the physical contact state.

In the first normal run, the first valid report arrived 102,944 ms into the run following the user's touch. The board counted 20,106 startup waits, 101 successful probes, 2,128 valid reports, one simultaneous contact maximum and zero runtime errors. This timestamp includes the wait for the person to touch the panel. It does not measure touch latency. Multi-touch regression checks in this stage used host fixtures.

## Memory and signal equivalence

- SHIM stores the exact even frames used by both 2x heads in DTCM. The long tank lanes are staggered by one cache line in SDRAM. Revisit this layout before changing pitch ratios or phase offsets.
- BLKH uses DTCM for short all-pass histories and reuses the previous block's final LFO sine. CRYS reuses stereo tap addresses. The metering loop accumulates both channels locally.
- The two per-slot short unions occupy 32,768 B in total. In the Flash candidate they start at 0x20001388 and 0x20005388. DTCM data plus BSS use 49,768 B, leaving 15,768 B to the stack top. The muted profile uses 50,848 B, leaving 14,688 B. These are link-time gaps, not measured stack high-water marks.
- The two NOLOAD SDRAM pools occupy 3,072,064 B including alignment, starting at 0xC0200000 and 0xC0377020, clear of the first 2 MiB reserved for LCD. The DMA rings remain at 0x20010000 and 0x20010200.
- [Host regressions](../tests/evidence/v2-stage2-host.txt) covered 14 suites. The 256 ordered pairs produced identical results across 40,960,000 signed 16-bit samples. A separate replay matched 10,223,616 samples including warm-up. All four UI fixtures matched pixel for pixel. These comparisons use the same MSVC host compiler. They do not establish analog or cross-compiler bit equivalence.

## Reproduction

Build and run the normal host and image checks from the [README](../README.md). [Image sizes and hashes](../tests/evidence/v2-stage2-images.txt) identify the three standard builds. The script explicitly disables injection. For a separate recovery test build use the following from a configured PowerShell environment.

~~~powershell
cmake -S . -B build-stage2/recovery -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake "-DCUBE_F7_ROOT=$env:CUBE_F7_ROOT" -DXONE_CLUB_UI=ON -DXONE_RETURN_TRIMS=OFF -DXONE_DELAY_VOICE=OFF -DPHASE1_SRAM=ON -DSIGNATURE_BOARD_PROFILE=ON -DTEST_DMA_RESYNC=ON
cmake --build build-stage2/recovery
python tests/verify_image.py build-stage2/recovery/xone_club.elf
~~~

CMake rejected a negative test that enabled injection in a Flash configuration. The loader targets 0x20010400. Only use the muted profile on an explicitly authorized test board with the pilot unarmed. Never halt the CPU to collect a live performance snapshot. Collect after 113 s for the normal run or after 6 s for the short injection check. These ranges apply only to the two measured profile binaries. Verify them against the matching ELF after every rebuild.

| File | Start | Byte count |
|---|---|---|
| stream.bin and post-stream.bin | 0x20000160 | 288 |
| sensors.bin | 0x20009440 | 128 |
| profile.bin | 0x2000C0CC | 992 |

Use CubeProgrammer HOTPLUG uploads at 4 MHz, collect CFSR and HFSR via `-r32 0xE000ED28 8` in both logs (read.log, post.log), and take the second stream snapshot five seconds later. Save `arm-none-eabi-nm -S -n` output to symbols.txt, the loaded BIN SHA-256 to image.txt, and ISO UTC timestamps to start-utc.txt and read-utc.txt. Run `python tests/check_sram_run.py RUN_DIRECTORY` with `--injection` only for the intentional fault. Reset the board to its original Flash firmware after testing. To reproduce the evidence files run `python tests/summarize_sram_runs.py INJECTION RUN1 RUN2 RUN3` on the checked run directories. This command replaces the Stage 2 JSON and CSV in the working tree.

## Limits

The board profile runs synthetic input with muted TX under an attached debug probe. The cycle counters cover preflight through TX cache cleaning, including DSP and metering. IRQ entry, the first ownership callback and diagnostic bookkeeping after cleaning are outside this interval. The 38 cases stress selected combinations and transitions. They do not cover every possible control sequence. Analog round-trip, dry leakage, sound quality, unprobed cold starts and long sessions remain open.
