# ZED FX MINI

A standalone stereo effects processor for the **STM32F746G-DISCO**. Play any two of **24 effects** in series using a 480 × 272 touchscreen. One finger shapes the sound while the other can freeze a loop, change slots or browse effects. The output is **100% wet** for parallel sends and returns.

**v2.1.2 · Wide Rhythm**  |  [Download Flash firmware](https://github.com/zedmithat/zed-fx-mini/releases/download/v2.1.2/zed-fx-mini-2.1.2.bin) · [Release notes and checksums](https://github.com/zedmithat/zed-fx-mini/releases/tag/v2.1.2) · [Fit 5.55 M3 print kit](https://github.com/zedmithat/zed-fx-mini/releases/download/v2.1.2/zed-fx-mini-fit555-m3.zip)

<p align="center">
  <img src="docs/wide-start.png" width="48%" alt="Both slots off at startup with Page B and LINK waiting for a player">
  <img src="docs/wide-rhythm.png" width="48%" alt="Wide Rhythm with DD-7 feeding VORT, synced to the third beat at 136 BPM">
</p>

*Rendered by the firmware panel tests with simulated audio levels, CPU and player data. Left shows startup. Right shows two active slots.*

## Quick start

1. Use an **STM32F746G-DISCO** with the connectors facing away from you. Connect the ST-LINK Mini-B port **CN14** to your computer. [Board and power guide](docs/c03-hardware.md)
2. Download the [v2.1.2 Flash binary](https://github.com/zedmithat/zed-fx-mini/releases/download/v2.1.2/zed-fx-mini-2.1.2.bin). Verify its SHA-256 against [SHA256SUMS.txt](https://github.com/zedmithat/zed-fx-mini/releases/download/v2.1.2/SHA256SUMS.txt). In STM32CubeProgrammer select ST-LINK and SWD, program the BIN at **`0x08000000`**, verify and reset. This replaces the application on the board.
3. Start with the return down. Connect a stereo line-level source to blue **CN11** and monitor green **CN10** at low volume. Both slots start off. The meters follow the input even when the output is silent.
4. Tap **DD-7** on Page B and feed in a short sound. Listen for delayed repeats. Slide left or right for timing and up for feedback. Tap the same key again to stop sending new audio into the delay.

## Wide Rhythm controls

| Control | What it does |
|---|---|
| **1 → 2** | Tap a slot to edit it. Audio always travels from slot 1 to slot 2. Green indicates an active effect, red a latch. |
| **X-Y pad** | Adjust the selected effect. The 468 × 164 pad captures the finger until release. Crossing into a button with the same finger leaves it untouched. |
| **HOLD / FRZ** | Keep a capture or freeze a tail. The other slot keeps its own state. Changing the effect clears the latch for that slot. |
| **Six effect keys** | Tap a new effect to enable it. Tap the selected effect again to bypass it. Dragging the pad alone cannot enable a slot. |
| **PAGE** | Browse A → B → C → D without interrupting audio. Each slot remembers its page until reset. |
| **BPM / TAP** | Tap quarter notes for manual tempo, 60–180 BPM. Hold for 700 ms to start audio-based detection, 95–155 BPM. |
| **1 2 3 4 / CPU** | Tap the beat counter to leave LINK for audio detection, or return from manual or automatic timing to LINK. |

### Optional player sync

Use an Ethernet cable from **one CDJ-900NXS LINK port** to **CN9**. Play a rekordbox-analyzed track from the player's USB drive. **LINK 1** identifies player 1. The tempo follows the pitch fader and the four cells show the beat in the bar. If packets stop, **LNK HOLD** keeps the last tempo. The next valid beat restores sync. The CDJ supplies timing over Ethernet. Audio still enters through CN11.

The device listens passively to a single player. Leave the mixer's X:Link port unused. With no player connected, use TAP or hold it to detect tempo from the audio. [LINK behavior and test coverage](docs/v2-1-2-sync.md) · [Automatic tempo](docs/auto-tempo.md)

## Effects

| Page A | Page B | Page C | Page D |
|---|---|---|---|
| **TAPE** · Tape delay | **DD-7** · Dub delay | **FSHF** · Frequency shift | **PLUK** · Plucked string |
| **SPIR** · Spiral delay | **BLKH** · Dark reverb | **TERA** · Dispersive echo | **PHAS** · Phaser |
| **ROLL** · Beat repeat | **SHIM** · Shimmer | **SPRG** · Spring reverb | **RESO** · Resonant echo |
| **PLAT** · Plate reverb | **COMB** · Comb resonator | **CRYS** · Crystal delay | **CHOR** · Chorus |
| **REVR** · Reverse delay | **FRZE** · Granular freeze | **PONG** · Ping-pong delay | **RING** · Ring modulation |
| **GATE** · Rhythmic gate | **DUCK** · Ducking echo | **MPTC** · Micro pitch | **VORT** · Vortex |

For a first two-effect patch, select **1**, browse to B and enable **DD-7**. Select **2**, browse to D and enable **VORT**. Return to slot 1 to change the repeats without moving the VORT controls. The slots also support two instances of the same effect.

ROLL and FRZE record pre-roll while enabled. Touch the pad or engage HOLD for playback. Delays and reverbs keep ringing after bypass. Once both slots are off and the tails have decayed, the output is silent. [Complete X-Y mappings](docs/club-ui.md) · [Series routing](docs/v2-series.md)

## Connecting a mixer or audio interface

Use a parallel send and return. Keep the original track in the main mix. Turn the return channel's send back to this processor all the way down to prevent feedback. In a serial master insert the dry signal would be lost.

| Signal | From | To |
|---|---|---|
| Stereo send | Mixer send or interface line outputs L/R | Blue CN11 · line input |
| Wet return | Green CN10 · headphone output | Stereo return or two line inputs panned L/R |

Both board sockets use 3.5 mm stereo TRS. Tip carries left, ring carries right and sleeve is common. For separate ¼-inch jacks that accept unbalanced connections, use two 3.5 mm TRS to dual 6.35 mm TS breakout cables. Raise the send until both meters respond. Reduce it if the last red LED lights. Bring up the return to blend in the effect.

## Print the enclosure

[Fit 5.55 M3 print and CAD kit](https://github.com/zedmithat/zed-fx-mini/releases/download/v2.1.2/zed-fx-mini-fit555-m3.zip) · [Assembly guide and fit checks](enclosure/fit555-m3/README.md) · [Four-body STEP](enclosure/fit555-m3/fit555_m3.step)

Print **four parts** for the 25° enclosure. The removable front panel holds the board, the tray exposes the onboard ports and two 6 mm side cheeks secure the assembly. The latest tray raises all rear openings 1 mm toward the display. Test your board and plugs with the matching rear gauge first. For bulky cables choose the **Open** tray. Both variants use the same front panel and cheeks.

For existing builds, the [legacy Ultra 25 files](enclosure/ultra25/Assembly.md) remain available. Its mounting pattern differs from Fit 5.55 M3.

## Build the release

Use Arm GNU 13.3, CMake 3.20 or later, Ninja, Python 3 and STM32CubeF7 1.17.4. Put the tools on PATH and set `CUBE_F7_ROOT` to the extracted STM32CubeF7 package root. Run from the repository root.

~~~powershell
cmake -S . -B build-wide-rhythm/flash -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" -DPHASE1_SRAM=OFF -DXONE_CLUB_UI=ON -DCDJ_LINK_SYNC=ON -DZED_WIDE_RHYTHM=ON
cmake --build build-wide-rhythm/flash
python tests/verify_image.py build-wide-rhythm/flash/xone_club.elf
~~~

The resulting **`build-wide-rhythm/flash/xone_club.bin`** targets `0x08000000`. For a volatile test, use a separate build directory and `-DPHASE1_SRAM=ON`. That binary targets `0x20010400`. Each build requires its own vector table. The historical build scripts select other configurations.

## Verification and credits

- The [Wide Rhythm panel tests](tests/wide_rhythm_checks.h) exercise all 24 keys in both slots, page memory, multi-touch, cursor restoration and sync handoffs. [Host build commands](docs/v2-1-2-sync.md#build-and-verification)
- [Four-page validation](docs/v2-24.md) includes host tests of 576 ordered effect pairs. The [analog measurements](docs/v2-analog.md) and [timing profiles](docs/v2-board-profile.md) identify the specific earlier builds measured.
- The Wide Rhythm preview was accepted on hardware in SRAM. STM32CubeProgrammer verified the Flash download and issued a hardware reset. The single-player sync test used a CDJ-900NXS.
- [Third-party components and licenses](NOTICE.md) · [PRO DJ LINK protocol references](docs/v2-1-link.md) · [Hardware notes](docs/c03-hardware.md)
