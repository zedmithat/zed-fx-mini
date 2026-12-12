"""Print a registered port coupon with thicker jack and USB pocket floors."""
from contextlib import chdir
from math import isclose

import numpy as np
from build123d import Axis, export_step, export_stl
from build_ultra import OUT, SEATS, SEAT_HEIGHT, block, cylinder, ports


def make_coupon(floor):
    strip = ports(block(-65, 39.65, -24.6, 130, 2.9, 27.1), cable_pocket_floor=floor)
    for x, y in SEATS:
        if y > 0:
            foot = cylinder((x, y, SEAT_HEIGHT), (0, 0, 1), 3.7, 2.5-SEAT_HEIGHT)
            bridge = block(x-2, y, .5, 4, 5, 2)
            strip = strip.fuse(foot, bridge).cut(
                cylinder((x, y, SEAT_HEIGHT-.1), (0, 0, 1), 1.65, 9))
    assert strip.is_valid and len(strip.solids()) == 1
    return strip


def verify_print_sections(path, origin):
    # Intersect the actual STL along print Y at layer midpoints in the PCB relief.
    # A ray crosses the inner PCB relief face and then the outer pocket floor.
    facets = np.dtype([("normal", "<f4", (3,)), ("vertices", "<f4", (3, 3)), ("attr", "<u2")])
    triangles = np.fromfile(path, dtype=facets, offset=84)["vertices"].astype(float)
    a, b, c = np.moveaxis(triangles, 1, 0)
    u, v = b-a, c-a
    determinant = u[:, 0]*v[:, 2] - v[:, 0]*u[:, 2]
    usable = abs(determinant) > 1e-9
    for x in (-45.63, 5.71, 23.19, 44.39):
        for layer in range(42, 53):
            z = (layer+.5)*.2
            dx, dz = x-origin.X-a[:, 0], z-a[:, 2]
            s = np.divide(dx*v[:, 2]-dz*v[:, 0], determinant, where=usable, out=np.zeros_like(dx))
            t = np.divide(dz*u[:, 0]-dx*u[:, 2], determinant, where=usable, out=np.zeros_like(dx))
            hit = usable & (s >= 0) & (t >= 0) & (s+t <= 1)
            depths = np.unique((a[:, 1]+s*u[:, 1]+t*v[:, 1])[hit].round(4))
            assert len(depths) == 2 and isclose(depths[1]-depths[0], 1.2, abs_tol=.001), (x,z,depths)


if __name__ == "__main__":
    coupon = make_coupon(41.70)
    previous = make_coupon(40.85)
    # Added material must stay entirely inside the four existing outer pockets.
    assert sum(s.volume for s in previous.cut(coupon).solids()) < .001
    added = coupon.cut(previous)
    assert all(s.bounding_box().min.Y >= 40.85-.001 and
               s.bounding_box().max.Y <= 41.70+.001 for s in added.solids())
    path = OUT / "rear_port_trial_1p2.stl"
    assert export_step(coupon, path.with_suffix(".step"))
    upright = coupon.rotate(Axis.X, 180)
    origin = upright.bounding_box().min
    with chdir(OUT):
        assert export_stl(upright.translate(-origin), path.name, tolerance=.03, angular_tolerance=.09)
    verify_print_sections(path, origin)
    print("One solid; 44 STL wall sections verified at 1.20 mm.")
