# V2.1.2 · Single-player LINK sync

18 December 2026 · [V2.1 Ethernet receiver](v2-1-link.md) · [Two-slot controls](club-ui.md)

## Wide Rhythm panel · installed 18 December 2026

The installed revision uses `ZED_WIDE_RHYTHM=ON` with `CDJ_LINK_SYNC=ON`. Keep both flags for subsequent builds of this layout. The original panel and its verification history are retained below.

~~~powershell
cmake -S . -B build-wide-rhythm/flash -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" -DPHASE1_SRAM=OFF -DXONE_CLUB_UI=ON -DCDJ_LINK_SYNC=ON -DZED_WIDE_RHYTHM=ON
cmake --build build-wide-rhythm/flash
python tests/verify_image.py build-wide-rhythm/flash/xone_club.elf
~~~

Use a separate `build-wide-rhythm/sram` directory with `PHASE1_SRAM=ON` for a temporary run. The 468 × 164 pad sits above six effect keys and PAGE. The two numbered slots are directly selectable. Tap the BPM tile for manual tempo or hold it for AUTO. The 1–4 beat area switches the clock source. LINK 1 indicates live sync to player 1. Both slots start off.

| Build | Vector base | Bytes | SHA-256 |
|---|---|---:|---|
| Wide Rhythm SRAM | 0x20010400 | 156684 | `BC7131A21AFB0F061FA95FF524AD72375BCAF56F1A595512CD09A53D60EFB6BF` |
| Wide Rhythm Flash | 0x08000000 | 156684 | `9EABB09C979B90FA9AE3DA59A9B821172125352CB729EE17FA1C9EE230EBA81F` |

Host checks passed for both layouts. Add `/DZED_WIDE_RHYTHM` to the panel test options below to exercise the wide layout, including all 48 slot and effect combinations. The operator approved the SRAM preview. STM32CubeProgrammer verified the Flash image and issued a hardware reset. A separate cold boot and listening test of this Flash build have not been recorded.

For the Wide Rhythm host check, add `/DZED_WIDE_RHYTHM` to the compiler options for `club_panel_test`. Give the test executable two optional PPM paths to capture the startup and active screens.

## Original panel

Connect one CDJ-900NXS directly to CN9 and play a rekordbox-analyzed track from that player's drive. Ethernet supplies timing. Connect an analog source to CN11 and listen through CN10 to hear the wet effects. Both slots start off.

## Controls

| Indication | Behavior |
|---|---|
| LINK WAIT | Waiting for a new beat. Initial tempo is 120 BPM. |
| LINK SYNC | Both slots follow effective player tempo, including the pitch fader. The strip shows hundredths. TAP shows rounded BPM. |
| LINK HOLD | After a beat timeout or cable loss, run the clock at the last accepted BPM. The next valid beat realigns the grid. The effect HOLD latch is independent. |
| LINK RANGE | The monitored BPM is outside 60–180. Keep the previous clock until a supported beat arrives. |
| SEEK BPM / AUTO SYNC | Tap the top-left source area from LINK or hold TAP for 700 ms to use audio detection. |
| TAP SYNC | Short taps select manual tempo. Tap the top-left source area from TAP or AUTO to rejoin LINK on a fresh beat. |

The network strip keeps monitoring the player when using another source. The top-left label identifies the actual clock. MIDI transport and clock bytes are ignored while LINK is selected.

## Timing

The main loop consumes the Ethernet receiver's beat counter and publishes BPM, a monotonically wrapping event serial and beat in bar together through the existing two-slot snapshot. The next audio block sees the complete event even if a touch arrives between the beat and the callback. The clock advances once per stereo frame across both slots. Neither packet parsing nor display work runs in the audio IRQ.

The audio clock corrects an error of up to 1/32 of a quarter note on the expected beat by adjusting its rate with a half-beat time constant. Larger errors, a new lock or a different bar position re-anchor phase. The player supplies beats 1–4. Longer cycles count bars locally. There is no absolute song-position or network latency compensation.

- GATE follows the grid even when enabled mid-beat. ROLL uses a grid-aligned capture when enough pre-roll is available and keeps its captured anchor through division changes. Playback corrections larger than one block use the existing 128-frame bridge.
- PHAS, RESO and VORT use bar phase and steer existing modulation through a smoothed rate. TAPE, synchronized DD-7, REVR, CRYS, PONG, DUCK and other tempo-dependent timing paths receive the common BPM. The feedback and delay lines are preserved across beats. DD-7 FREE and independent time controls retain their existing meaning.

## Build and verification

Use the [project toolchain](../README.md) with STM32CubeF7 1.17.4. Set CDJ_LINK_SYNC explicitly for the synchronized build. It includes the receiver and supports Flash or SRAM. The display-only monitor remains SRAM-only. Profiling and latency test builds exclude Ethernet.

~~~powershell
cmake -S . -B build-link-sync/sram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" -DPHASE1_SRAM=ON -DXONE_CLUB_UI=ON -DCDJ_LINK_SYNC=ON
cmake --build build-link-sync/sram
python tests/verify_image.py build-link-sync/sram/xone_club.elf

cmake -S . -B build-link-sync/flash -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" -DPHASE1_SRAM=OFF -DXONE_CLUB_UI=ON -DCDJ_LINK_SYNC=ON
cmake --build build-link-sync/flash
python tests/verify_image.py build-link-sync/flash/xone_club.elf
~~~

Both verified images are 158,552 bytes. Ethernet DMA occupies 12,768 uncached bytes at 0x2004C000. The binaries have different vector tables and are not interchangeable.

| Image | Vector base | SHA-256 |
|---|---|---|
| build-link-sync/flash/xone_club.bin | 0x08000000 | `92A98D9D108DC337A07B2C8364BE89897EDD57C492975E1CAA71672C4658C950` |
| build-link-sync/sram/xone_club.bin | 0x20010400 | `F58BED1031F2D7239151568381741B2F520262567C3266362699A7425B2ED52E` |

The rebuilt SRAM variant matched the earlier listening test byte for byte. On 18 December 2026 STM32CubeProgrammer programmed the Flash image at 0x08000000, verified the download and performed a hardware reset.

**Host verification.** The clock test covers 60, 95, 120, 128.25, 155 and 180 BPM with jitter, missing packets and restart. It checks 24 eighth-note impulse arrivals across DD-7 and TAPE and both slots, and mid-beat GATE and ROLL entry at 120 BPM. The panel test injects an Ethernet frame and observes both control slots and audio phase before the next display refresh. It also exercises range rejection, loss, reacquisition, TAP, AUTO and cursor handling.

All 576 ordered combinations passed the series test twice, once with the original local timing and once with a synthetic 120 BPM clock starting on beat 3. The comparison uses the second wet signal before pair compensation and separately checks the final output limit. Both activation orders, live replacements, empty captures and fragmented processing passed.

To run the host checks from a Visual Studio Developer PowerShell with C11 atomics, use the following commands from the project root.

~~~powershell
$options = @('/nologo','/std:c11','/experimental:c11atomics','/O2','/D_CRT_SECURE_NO_WARNINGS',
    '/Iaudio','/Iboard','/Iui','/Itests/panel_bsp','/Inetwork',
    '/DXONE_SIGNATURE','/DXONE_CLUB_UI','/DXONE_DUB_DELAY','/DXONE_DJ_FILTER',
    '/DXONE_BEAT_ROLL','/DXONE_STEREO_REVERB','/DXONE_PERFORMANCE','/DXONE_AUTO_TEMPO',
    '/DXONE_RETURN_TRIMS','/DXONE_DELAY_VOICE','/DXONE_SERIES_MATCH',
    '/DCDJ_LINK_MONITOR','/DCDJ_LINK_SYNC')
$output = 'build-link-sync/host'
New-Item -ItemType Directory -Force $output | Out-Null
foreach ($test in 'link_clock_test','series_test','series_live_test','club_panel_test') {
    $extra = @()
    if ($test -eq 'series_test') { $extra += '/DTEST_SERIES_TAP' }
    if ($test -eq 'club_panel_test') { $extra += @('ui/club_panel.c','network/dj_link.c') }
    cl @options "tests/$test.c" audio/*.c @extra "/Fo$output/" "/Fe:$output/$test.exe"
    if ($LASTEXITCODE) { throw "Build failed for $test" }
    & "./$output/$test.exe"
    if ($LASTEXITCODE) { throw "Test failed for $test" }
}
~~~

**Physical verification.** With the SRAM build the operator confirmed LINK SYNC and that the TAP readout followed the CDJ tempo fader. Following the Flash write and hardware reset, the operator confirmed the menu opened with LINK SYNC. This is a single-player test. No sample-accurate analog phase or end-to-end latency measurement was made.
