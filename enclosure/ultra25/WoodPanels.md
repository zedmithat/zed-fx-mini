# Wood-grain side panels

Use `side_cheek_L_wood.stl` and `side_cheek_R_wood.stl` in place of the two plain side panels. In the slicer, place the flat mating face on the bed with the textured surface up, or orient the part vertically with a brim for stability. Keep the recessed screw heads on the outside.

## Procedural grain

The source repository includes the generator and the plain meshes. From the repository root, use Python 3.11 or later.

~~~powershell
python -m pip install build123d==0.14.0 numpy scipy trimesh vtk pillow fonttools matplotlib
python enclosure/ultra25/displace_wood.py --grain-depth 0.43 --ring-scale 3.2 --fiber-freq 0.84
~~~

| Option | Effect |
|---|---|
| `--grain-depth` | Peak-to-valley depth in mm, from 0.35 to 0.50 |
| `--ring-scale` | Nominal ring spacing in mm. Increase for wider grain |
| `--fiber-freq` | Fine fibres per mm. Increase for denser lines |

The generator writes to `ultra25` and preserves the original mesh orientation. At the default settings, the left panel grows from 7,506 to 108,544 triangles and the right from 7,506 to 108,570. On each side, 7,077 triangles outside the outer patch remain byte-for-byte identical. The script reopens the exported meshes and checks their bounds. See `wood_displacement_report.json` for full precision.

## Optional oak artwork

Supply your own compatible archive containing the eight-colour oak SVG. Run the following command after installing the dependencies above.

~~~powershell
python enclosure/ultra25/make_oak_panels.py "$env:USERPROFILE/Downloads/oak-wood-vector-texture.zip"
~~~

The script filters fine speckles, samples different regions for each panel and carves the darker grain. It writes to `oak_panels`. These STL files place the inside face on the bed. STEP files retain the assembly coordinates and expose the relief as a trimmed B-spline surface in Fusion. The script compares STEP and STL heights at triangle vertices and centroids and writes the results to `oak_panels/verification.json`. Filament, lighting and layer height affect the final appearance.
