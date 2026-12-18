# ZED FX MINI · Ultra 25 assembly

> **Legacy enclosure.** For a new build use the [Fit 5.55 M3 guide](../fit555-m3/README.md). The two enclosures have different mounts.

The enclosure is a 25° desktop wedge measuring 146 × 105.6 × 61.17 mm including the side panels. It exposes the board's own connectors and keeps all fasteners off the touchscreen face.

## Print and fit

Print **four parts** from the same version of the enclosure.

| Part | Quantity | Orientation |
|---|---:|---|
| `top_shell.stl` | 1 | Screen face on the bed |
| `bottom_plate.stl` | 1 | Flat on the bed |
| `side_cheek_L.stl` and `side_cheek_R.stl` | 1 each | Flat outer faces on the bed |

For textured sides, substitute the two [wood-grain panels](WoodPanels.md). Keep the textured faces clear of the bed. Check the roof of each opening in the slicer. Ethernet has the widest bridge.

For a quick fit check, print `fit_test_jig.stl` with the flat bezel down. It combines the four mounting points, 2 mm screen mask and rear connector strip. For ports alone, print `rear_port_trial_1p2.stl`. Slide the board toward the ports with the display facing the bezel. Check all four seats, the visible pixels at each corner and full plug insertion.

## Hardware and assembly

[Inside the shell](https://github.com/zedmithat/zed-fx-mini/blob/main/enclosure/ultra25/housing_inside.png) · [Inner face of a side panel](https://github.com/zedmithat/zed-fx-mini/blob/main/enclosure/ultra25/cheek_inside.png)

The base has four countersinks. Their rims sit at least 8.1 mm from the nearest edge. Each side panel has one screw centred at the shallow end and two at the tall end.

| Location | Hardware | Quantity |
|---|---|---:|
| PCB standoffs and bottom cover bosses | M3 heat-set inserts for 4.6 mm bores | 8 |
| PCB | M3 × 6 mm screws | 4 |
| Bottom cover | M3 × 8 mm countersunk screws | 4 |
| Side panels | M3 × 8 mm countersunk screws for plastic | 6 |
| Base | Rubber feet for 10.5 mm diameter × 1.5 mm deep recesses | 4 |

1. Install the inserts before fitting the electronics. The four board holes are 5.2 mm deep and the four cover holes are 6.5 mm deep. Match insert length to the blind hole.
2. Lay the shell face down. Hold the PCB parallel to the screen opening, with its connectors about 3.5 mm forward of the rear cutouts. Insert it through the open base, slide it back and align the holes with the standoffs. A short hex key reaches the two rear screws.
3. Secure the board, then attach the bottom cover directly to the shell. Fit each side panel with one front screw and two rear screws. The front screw centre is 7.5 mm from the front edge.
4. Fit the feet. For service or access to B2, remove the bottom cover with the side panels in place.

The side panels are 3.5 mm thick, the walls 2.9 mm and the roof 3 mm. The shell and cheeks share R3 transitions. The board guides allow 0.5 mm nominal clearance. The bottom countersinks have at least 8.1 mm of material to the nearest edge.

## Reference dimensions

The reference assembly is `MB1191B-V14 v3.step`. All dimensions below use the original STEP coordinates in millimetres. Z = 0 is the PCB component face. The screen sits on the negative Z side. Plugs enter in the +Y direction.

| Component | X min … max | Y min … max | Z min … max |
|---|---:|---:|---:|
| PCB | 190.059 … 320.059 | 226.238 … 306.238 | −2.2606 … 0 |
| LCD block | 202.059 … 308.059 | 232.238 … 300.238 | −8.3114 … −2.3114 |
| CN10 output | 199.355 … 208.355 | 225.273 … 242.273 | −0.800 … 5.000 |
| CN11 input | 210.555 … 219.555 | 225.273 … 242.273 | −0.800 … 5.000 |
| CN14 ST-LINK Mini-B | 294.482 … 304.382 | 224.565 … 233.775 | −1.000 … 3.930 |
| Micro-USB | 256.470 … 265.120 | 225.275 … 231.175 | −0.446 … 2.910 |
| Micro-USB | 273.963 … 282.613 | 225.343 … 231.243 | −0.446 … 2.910 |
| Ethernet | 229.719 … 248.719 | 224.586 … 251.586 | −0.619 … 14.581 |
| Arduino header envelope | 252.487 … 305.370 | 247.614 … 294.858 | −0.0125 … 8.9875 |

The PCB measures 130.000 × 80.000 × 2.2606 mm. Its four 3.250 mm diameter holes sit at all combinations of X = 194.059 or 316.059 and Y = 230.238 or 302.238. The outer LCD surface is 6.0508 mm above the screen-facing PCB surface.

The STEP model represents the LCD as a plain 106 × 68 × 6 mm block. The physically checked mask supplies the aperture dimensions. The narrow opening measures 95.04 × 53.86 mm at X 207.289 … 302.329 and Y 241.958 … 295.818. The design allows a nominal 0.50 mm gap to the glass and a 45° outward flare.

## Connector clearance

CN10 and CN11 centres are (203.855, 225.273, 2.500) and (215.055, 225.273, 2.500) mm. Two 5.40 mm bores clear the 5.00 mm collars. The shared outer pocket measures 22.85 × 11.65 mm. The shell has an inner slot for the board edge.

The model uses two sections of the CN14 housing. Each USB recess measures 14 × 9 mm with 0.85 mm corner radii. Ethernet has a 17.90 × 14.50 mm opening and a 19 × 16 mm outer recess. [ST C03 schematic, page 4](https://www.st.com/resource/en/schematic_pack/mb1191-f746ngh6-c03-schematic.pdf#page=4)

`PortProfiles.json` stores contours extracted from the tessellated model. The audio bores are analytic cylinders. Other openings use polygon profiles. Section coordinates follow x = STEP X − 255.05892, y = 266.23804 − STEP Y and z = −8.3114 − STEP Z. The audio and USB pocket floors are at y = 41.70 mm, Ethernet at 40.85 mm and the outside face at 42.55 mm. The inner slot ends at 40.50 mm, leaving 1.20 mm at the thin section.

The clearance test models two 11 mm diameter audio plugs, three 13 × 8 mm USB plugs and one 17 × 14 mm Ethernet plug over 36 mm of travel. A wide plug shoulder that extends to the socket face can prevent full seating. Allow approximately 0.73 mm of extra narrow neck for audio, 0.73 and 0.79 mm for the Micro-USB ports and 0.03 mm for Mini-B. Check actual cable engagement and Ethernet latch access with your printed parts.

## Verify or regenerate

The STEP assembly contains four solids. The jig is a separate fifth part. The physical board was marked MB1191C and the model was B-V14. A printed bezel confirmed the optical mask. Run the checker from the repository root with the original board assembly.

~~~powershell
python -m pip install build123d==0.14.0 numpy scipy
python enclosure/ultra25/verify_ultra.py "$env:USERPROFILE/Downloads/MB1191B-V14 v3.step"
~~~

The checker tests component clearance, insertion through the base, rearward travel and plug access. **Flush boot overlap** describes the wide-shoulder case above. The standard check of 800 placements returned an empty **Intersections over 0.001 mm3** list.

`build_ultra.py` regenerates the individual STEP and STL files. `build_rear_trial.py` produces the connector coupon. The shared helpers live under `enclosure/wedge150` and the contours under `enclosure/c03`. The print archive contains ready-to-slice meshes. Use the source repository for the CAD scripts.
