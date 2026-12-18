# V2.1 · Single-player PRO DJ LINK monitor

18 December 2026 · STM32F746G-DISCO · CDJ-900NXS

Connect the player's LINK port directly to the board's CN9 Ethernet jack. Use the player's own USB drive with a rekordbox-analyzed track. Leave the mixer X:Link connector unused. The preview works without an analog audio connection.

The display strip above the waveform identifies the player, shows BPM including the tempo fader and lights one of four beat cells. Orange marks the first beat. Each incoming beat produces a 115 ms highlight. The strip yields to the full-axis cursor while touching the pad or holding its position. Live network beats keep the backlight awake. The TAP tile and local clock still describe the effects. This preview does not change tempo, phase or FX controls.

| Display | Meaning |
|---|---|
| ETH ERROR | MAC or PHY initialization or management read failed |
| NO CABLE | Physical link down or still negotiating |
| WAIT CDJ | Physical link up, awaiting a player announcement or beat |
| WAIT BEAT | Player detected, waiting for a current beat |
| BEAT LIVE | Displaying real received beat events |

The monitor recognizes [player announcements](https://djl-analysis.deepsymmetry.org/djl-analysis/startup.html) and [beat broadcasts](https://djl-analysis.deepsymmetry.org/djl-analysis/beats.html) on UDP ports 50000 and 50001. [Beat Link's Beat class](https://github.com/Deep-Symmetry/beat-link/blob/75d1ef631b512a3afaccfe59b989bee1705591ed/src/main/java/org/deepsymmetry/beatlink/Beat.java) provides a reference for the pitch, tempo and beat fields. Playback tempo in hundredths of a BPM is the rounded product of track tempo in hundredths and the unsigned 24-bit pitch divided by 1048576. Only the display uses this value.

The first valid beat locks its source address and player number while live. No virtual deck, packet transmission, master election or multi-player switching is implemented. After 2.5 beat periods without a beat, bounded to 1–3 seconds, the BPM and beat fields clear. Player presence expires after five seconds without a valid announcement or beat. Link loss clears both on the next PHY poll.

## Reproduce the SRAM preview

Use the toolchain and CUBE_F7_ROOT described in the [build guide](../README.md). In PowerShell from the project root, stop on any failed check.

~~~powershell
cmake -S . -B build-link/sram -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake -DPHASE1_SRAM=ON -DXONE_CLUB_UI=ON -DCDJ_LINK_MONITOR=ON
cmake --build build-link/sram
python tests/verify_image.py build-link/sram/xone_club.elf
~~~

For the temporary run, lower the return level, identify the connected ST-LINK serial and use `./tools/start-sram.ps1 -Serial <serial> -Image build-link/sram/xone_club.bin` with STM32_Programmer_CLI on PATH. The run starts at the SRAM image's reset vector. Reset or power cycle to restore the installed firmware. The option defaults off and configuration rejects Flash or profiling builds.

## Verification

- **Host.** Run `cc -std=c11 -Inetwork tests/dj_link_test.c network/dj_link.c -o dj_link_test` then execute the test binary. Synthetic frames cover announcements, beats 1–4, playback speed, malformed lengths, VLAN, source locking, expiry, reconnect and 32-bit tick rollover. Build the existing club panel test with CDJ_LINK_MONITOR, the network include path and network/dj_link.c for simulated beat drawing, cursor restoration, timeout and effect tempo isolation.
- **Memory.** The uncached, execute-never MPU region 4 reserves 16 KiB at 0x2004C000. The NOLOAD Ethernet section uses 12,768 bytes including eight RX buffers. The main loop consumes at most four descriptors per millisecond and polls the PHY every 200 ms. Audio DMA remains at 0x20010000 and 0x20010200. No Ethernet IRQ is enabled.
- **Regression.** Rebuilding the previous SRAM backlight preview with the monitor disabled produced an identical binary, SHA-256 `B6BCB05F44FF7CB4BB0FD0A2827CCE2E9F6830F7CFD73743C2476482BC5E545E`. Configuration rejected the monitor with PHASE1_SRAM disabled.
- **Hardware.** ST-LINK verified the 156,728-byte image at 0x20010400, SHA-256 `7B300604CAAA274C705B26070D64D8ED8AA016D81F3F237B1A4EE3864B17DF5E`. One directly connected CDJ-900NXS produced BEAT LIVE, a BPM readout and a progressing 1–4 display. Pausing brought up WAIT BEAT. Playback restored the live counter. No audio latency, phase accuracy or two-player behavior was measured in this run.
