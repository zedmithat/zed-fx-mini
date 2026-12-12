# ZED FX MINI

**A standalone stereo DJ effects processor built on the STM32F746G-DISCO.** Use one finger to shape the sound on the X-Y pad and another to freeze a delay, change banks or tap in a tempo. The Club firmware sends a **100% wet** signal back to a parallel effects loop.

[Download firmware](https://github.com/zedmithat/zed-fx-mini/releases/download/v1.0.0-rc.1/zed-fx-mini-1.0.0-rc.1.bin) · [Print the enclosure](https://github.com/zedmithat/zed-fx-mini/releases/download/v1.0.0-rc.1/zed-fx-mini-ultra25-print-en.zip) · [Controls and DSP](docs/club-ui.md) · [Release notes](https://github.com/zedmithat/zed-fx-mini/releases/tag/v1.0.0-rc.1)

<p align="center">
  <img src="docs/boot.png" width="48%" alt="ZED FX MINI startup screen">
  <img src="docs/club.png" width="48%" alt="DD-7 touch pad with Bank B, level meters and tempo controls">
</p>

*Screens from the firmware's host test. The test supplies MIDI Clock to exercise the EXT indicator.*

## Quick start

1. Connect the board's **CN14 Mini-B** port to a computer. The tested setup uses the default JP1 **5V-link** position. For other power sources, see [power and hardware](docs/c03-hardware.md).
2. Download the [Flash binary](https://github.com/zedmithat/zed-fx-mini/releases/download/v1.0.0-rc.1/zed-fx-mini-1.0.0-rc.1.bin). In STM32CubeProgrammer, connect through ST-LINK over **SWD**, select the BIN file and set the start address to `0x08000000`. Programming replaces the current application. Verify the write and reset the board.
3. Orient the unit with the sockets facing away from you. It starts on **DD-7** with automatic tempo detection enabled.
4. Connect a stereo line-level source to the **blue CN11 input**. Monitor the **green CN10 output** at low volume. Touch the pad during a short beat and listen for the delayed repeat.

## Connecting a mixer or audio interface

Use a parallel stereo send and return, or route a pair of interface outputs to the processor and bring the wet signal back on two inputs. Keep the original track in the main mix. Keep the effects return's send to this processor fully down to avoid a feedback loop. A serial master insert would remove the dry mix with this firmware.

~~~mermaid
flowchart LR
  src["Source channel"] --> mix["Main mix"]
  src --> send["Stereo send"]
  send --> input["CN11 · IN"]
  input --> fx["ZED FX MINI · 100% wet"]
  fx --> output["CN10 · OUT"]
  output --> rtn["Stereo return"]
  rtn --> mix
  style input fill:#0758a3,color:#fff
  style output fill:#00684a,color:#fff
~~~

Both audio sockets on the unit are **3.5 mm stereo TRS**. Tip carries left, ring carries right and sleeve is common. Choose cables to match your equipment's connectors and supported signal levels. For a mixer with separate left and right ¼-inch jacks that accept unbalanced connections, use **two 3.5 mm stereo TRS to dual 6.35 mm TS breakout cables**. Each cable carries one stereo pair.

| Signal | From | To |
|---|---|---|
| Send | Mixer or interface outputs L/R | Blue CN11 · line input |
| Return | Green CN10 · headphone output | Stereo return or two line inputs panned L/R |

Start with the return down. Raise the source send until both meters respond. Reduce the send if the last red LED lights. Monitor the return with CUE, then raise the return fader to blend in the effect. During a breakdown the tempo display can show **SEEK** while keeping the last valid BPM.

<details>
<summary>Example setup · Allen &amp; Heath Xone:96</summary>

Connect **SND 1** to CN11 and CN10 to **RTN A**. On each pair, the upper socket carries left and the lower socket carries right. Select **Line** on the rear panel, choose **RTN** on channel A and turn channel A's **SEND 1** all the way down. Adjust the source channel's SEND 1 and use the A fader for the wet mix. [Mixer manual](https://support.allen-heath.com/hc/en-gb/articles/43053562464017-Xone-96-User-Guide)

</details>

## Eight effects

| Bank A | Sound | Bank B | Sound |
|---|---|---|---|
| TAPE | Tempo-synced dub delay | DD-7 | Ping-pong delay with SYNC, FREE and Freeze |
| FILT | Resonant DJ filter | BLKH | Dark, modulated stereo reverb |
| ROLL | Beat repeat from 1/4 to 1/64 | GATE | Five rhythmic rates and variable pulse width |
| PLAT | Stereo plate reverb | DRIV | Bipolar filter and asymmetric saturation |

- **BANK A/B** selects the same slot in the other bank and releases HOLD. The engine fades the old effect out and the new effect in.
- **HOLD** freezes delay and reverb tails, keeps a captured roll playing, or latches the current filter, gate or drive setting.
- **TAP** sets the tempo manually from 60 to 180 BPM. Hold it for **700 ms** to resume [automatic detection](docs/auto-tempo.md) from 95 to 155 BPM.

## Build the 25° desktop enclosure

[Assembly guide](enclosure/ultra25/Assembly.md) · [STEP assembly](enclosure/ultra25/Ultra25.step) · [Wood-grain panels](enclosure/ultra25/WoodPanels.md)

<p align="center">
  <img src="enclosure/ultra25/rear.png" width="48%" alt="Rear view with direct access to the board connectors">
  <img src="enclosure/ultra25/jig.png" width="48%" alt="One-piece bezel and port alignment jig">
</p>

The enclosure measures **146 × 105.6 × 61.17 mm**. Print the shell, the base and one pair of plain or textured side panels for a total of four parts. The optional `fit_test_jig.stl` lets you check the screen and plug fit first. Audio plugs with wide shoulders may need an extra 0.73 mm of narrow neck to seat fully.

## Build the firmware

The tested toolchain uses the full [STM32CubeF7 1.17.4 package](https://www.st.com/en/embedded-software/stm32cubef7.html), GNU Arm Embedded 13.3.1, CMake 3.20 or later, Ninja and Python 3. Put CMake, Ninja and the Arm tools on your PATH. Run these commands in PowerShell from the repository root.

~~~powershell
$env:CUBE_F7_ROOT = "$env:USERPROFILE/STM32Cube/Repository/STM32Cube_FW_F7_V1.17.4"
cmake -S . -B build-club-flash -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" -DXONE_CLUB_UI=ON -DPHASE1_SRAM=OFF
cmake --build build-club-flash
python tests/verify_image.py build-club-flash/xone_club.elf
~~~

**Keep `XONE_CLUB_UI=ON` for the eight-effect firmware.** The historical build flag selects the touchscreen layout and DSP features. With all options off, CMake builds the original pass-through diagnostic. The Club build produces `xone_club.elf`, `xone_club.bin` and `xone_club.map`. [Temporary SRAM builds and memory layout](docs/club-ui.md)

## Test coverage

| Check | Result |
|---|---|
| Host | Ten C test programs passed across audio, effects, switching, tempo, touch and rendering |
| Analog loopback | 24 measurements from three earlier board captures, 143–144 frames or 2.9797–3.0006 ms. This measures the codec and DMA path before intentional effect delays |
| Flash | Verified via ST-LINK. After reset, 14,873 blocks processed with zero stream faults at the last check |
| Enclosure | Printed and assembled. CAD verification covered 800 component placements |
| External mixers | Mixer-specific levels, noise and channel isolation still need physical checks. The Xone:96 routing example is based on its manual |

Run `tests\run-host.cmd` in a Visual Studio 2022 x64 Native Tools prompt. The host suite runs without STM32CubeF7. To reproduce the latency analysis from the saved measurements, run the following command.

~~~powershell
python tests/analyze_latency.py tests/evidence/loopback-2026-12-11.bin tests/evidence/loopback-unified-2026-12-12.bin tests/evidence/loopback-round-led-2026-12-12.bin
~~~

## Repository map

| Directory | Contents |
|---|---|
| [audio](audio/) | DSP modules, control bus, shared SDRAM pool and tempo |
| [board](board/) · [src](src/) | WM8994, SAI2 DMA, MPU, touch and main loop |
| [ui](ui/) | Touch panel, bitmap font and startup graphics |
| [cmake](cmake/) · [linker](linker/) | Arm toolchain and memory map |
| [tests](tests/) · [tools](tools/) | Host tests, board profiling, SRAM loader and captures |
| [enclosure/ultra25](enclosure/ultra25/) | STEP, STL, print profiles and Python tools |
| [docs](docs/) | Operating guides and hardware test records |

[Third-party components and notices](NOTICE.md)
