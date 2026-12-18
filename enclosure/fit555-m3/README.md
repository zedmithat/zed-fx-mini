# ZED FX MINI · Fit 5.55 M3

[Download the print and CAD kit](https://github.com/zedmithat/zed-fx-mini/releases/download/v2.1.2/zed-fx-mini-fit555-m3.zip) · [Four-body STEP assembly](fit555_m3.step) · [Rear fit gauge](checks/rear_fit.stl)

This 25° enclosure uses the board's own connectors. The screen and PCB attach to a removable front panel. Both side cheeks lock that panel to the tray. The base and rear wall are one print. **Print four parts in total.** The gauges are optional.

The current revision raises both audio openings, all three USB openings and Ethernet **1.00 mm toward the screen**, measured in the rear wall plane relative to the first Fit 5.55 M3 tray. It keeps the front panel and side screw axes unchanged. The earlier Ultra 25 parts have different mounts.

## Choose a tray before printing

| Tray | Test first | When to use it |
| --- | --- | --- |
| [Standard](parts/base_tray.stl) | [Standard rear gauge](checks/rear_fit.stl) | Closely profiled openings with inner shoulders. Try the actual plugs before printing the tray. |
| [Open](alternative/base_tray_open.stl) | [Open rear gauge](alternative/rear_fit_open.stl) | More room for thick audio barrels and USB overmolds. Some PCB may be visible. Ethernet retains the same opening. |

The Open tray replaces the standard tray. Use the same panel and cheeks for either one. The assembly STEP contains the standard tray. All individual STEP parts share assembly coordinates. The STLs are oriented for printing in millimetres.

## Check your board

- **Board and display.** This design uses a 5.55 mm PCB-to-glass seat, a 105.60 × 68.00 mm glass outline, a 106.20 × 68.60 mm pocket and a 95.04 × 53.86 mm viewing aperture. The face lip is 1.20 mm thick. Two 1.70 mm deep pockets clear the microphone packages. Check the real display stack including any protector. The original MB1191B-V14 reference model has a taller display.
- **Glass fit.** Place the [glass gauge](checks/glass_trial.stl) on the unpowered board with its notch toward the ports. The four seats should rest flat without pressing the glass or trapping the flex cable. This gauge has a wider viewing aperture than the finished bezel.
- **Threads.** Use the [thread coupon](checks/screw_trial.stl) to test the fasteners in the intended material. Its 2.26 mm collars simulate the nominal reference PCB. The actual board thickness determines safe screw length. The four PCB mounts have Ø2.50 mm blind pilots, 5.20 mm deep, for tapped M3 × 0.50 threads. Leave the 1.55 mm front skin intact. Use a depth stop and a short-lead bottoming tap. This design takes **no heat-set inserts**.

## Print and assemble

| Part | Bed orientation |
| --- | --- |
| [Front panel](parts/front_panel.stl) | Exterior face down |
| [Base tray](parts/base_tray.stl) or the Open tray | Flat underside down |
| [Left cheek](parts/side_cheek_L.stl) and [right cheek](parts/side_cheek_R.stl) | Inner faces down, countersinks up |

Print at 100% scale. A starting point for calibrated PETG is a 0.4 mm nozzle, 0.16 mm layers, four walls, five top and bottom layers and 35% gyroid infill. Check the front skin and port bridges in the slicer. Use local support if needed. Clear debris from the pilots, glass seat and ports before assembly.

1. With power and cables disconnected, trial-fit the board screen down in the loose front panel. Remove it before tapping the four pilots. Clear chips and refit the board.
2. Use four M3 × 0.50 pan-head machine screws. A 6 mm under-head length gives 3.74 mm penetration through a 2.26 mm PCB. **Measure your board and screw first.** Shorten the screw if needed to preserve clearance at the blind floor. Do not pull a rocking board down with screws.
3. Try the matching rear gauge with the board attached to the panel. Start 2.65 mm toward the low front end along the slope, lower the assembly onto the rim and slide it toward the ports. Check that the holes line up and the socket mouths clear the wall. Test the actual plugs unpowered. Use the Open gauge if a shoulder stops a plug seating fully.
4. Repeat the motion with the final tray. Fit the two 6 mm cheeks with three M3 × 10 mm countersunk thread-forming screws for plastic per side, measured including the head. The two upper screws pass through each tray wall into the panel lugs. The lower rear screw engages the tray. Snug by hand. Fit rubber feet in the four Ø10.5 × 1.5 mm recesses.

## What was checked

The assembled CAD envelope is **151.00 × 96.31 × 59.71 mm** without feet. The four main solids have no measured mutual volume overlap for either tray. The two upper screw centres on each side are 53.00 mm apart. CAD and mesh checks found less than 0.001 mm of axis mismatch. Fourteen sections through each rear gauge and tray confirmed the 1 mm shift. All nine STLs passed closed-volume and winding checks.

A physical rear fit trial was reported successful. The exact gauge variant and a complete set of mating cables were not recorded. The reference PCB differs from the measured stack. In a local clearance model using the 1.20 mm PCB datum, the connector bodies cleared both trays. An Ø11 mm barrel and 13 × 8 mm USB plug envelopes intersected the standard shoulders and cleared the Open tray. These are geometric checks. Confirm your print, screw engagement and cable fit before use.
