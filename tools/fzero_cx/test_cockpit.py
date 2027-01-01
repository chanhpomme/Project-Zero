"""Verify the AX pilot mesh, both light banks and the independent steering joints."""
import math
import tempfile
import unittest
from pathlib import Path

if __package__:
    from . import cockpit_model as cockpit
    from .pack import BLEND, Model, STEERING, STRAFE_LEFT, STRAFE_RIGHT, VERTEX
else:
    import cockpit_model as cockpit
    from pack import BLEND, Model, STEERING, STRAFE_LEFT, STRAFE_RIGHT, VERTEX


class CockpitTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'model.glb'
            cockpit.export(path)
            cls.model = Model(path)
            cls.batches = cls.model.batches()

    def test_motion_groups(self):
        parts = {n["name"]: n for n in self.model.doc["nodes"]}
        self.assertEqual(set(parts), {'Instrument panel', 'Steering controls', 'Strafe left', 'Strafe right',
                                      'Canopy glass'})
        self.assertEqual(self.model.doc["scenes"][0]["nodes"], list(range(len(parts))))
        for name in ('Steering controls', 'Strafe left', 'Strafe right'):
            self.assertEqual(tuple(parts[name]["translation"]), cockpit.PIVOT)
        _, y, z = cockpit.PIVOT
        self.assertAlmostEqual(524.5 + cockpit.FOCUS*y/z, 827)
        # Keep each lever separate from the wheel even though all are opaque.
        self.assertEqual(set(self.batches), {(-1, -1, -1, joint)
                         for joint in (0, STEERING, STRAFE_LEFT, STRAFE_RIGHT, BLEND)})
        for _, indices in self.batches.values():
            self.assertGreater(len(indices), 0)
            self.assertEqual(len(indices) % 3, 0)
        self.assertLessEqual(sum(len(idx) for _, idx in self.batches.values()), 60000)

    def test_wheel_triangle_budget(self):
        # Count actual packed triangles, including both articulated paddles.
        moving = (STEERING, STRAFE_LEFT, STRAFE_RIGHT)
        triangles = [len(self.batches[-1, -1, -1, joint][1]) // 3 for joint in moving]
        self.assertEqual(triangles[1], triangles[2])
        self.assertLessEqual(sum(triangles), 5000)

    def test_wheel_finish(self):
        vertices, _ = self.batches[-1, -1, -1, STEERING]
        wheel = list(VERTEX.iter_unpack(vertices))
        # Preserve both sides of each grip's moulded cuts. The centre shares
        # the dashboard's clear-coated graphite finish.
        for side in (-1, 1):
            lips = {v[10] for v in wheel if v[-1] == 5 and side*v[0] > 0}
            self.assertEqual(lips, {-1, 0, 1})
        for finish in (cockpit.SHELL, cockpit.GRIP):
            tag, _, metal, rough, coat = cockpit.SURFACES[finish]
            surface = [v for v in wheel if v[-1] == tag]
            self.assertTrue(surface)
            self.assertTrue(all(math.dist(v[-4:-1], (metal, rough, coat)) < 1e-6 for v in surface))
        self.assertTrue(all(v[-3] < .25 and v[-2] > .8 for v in wheel if v[-1] == 7))

    def test_clear_windscreen(self):
        # The forward view above eye level is glass. Check that the packed
        # console has no overhead geometry, even in the ultrawide margins.
        vertices, _ = self.batches[-1, -1, -1, 0]
        self.assertTrue(all(v[1] < 0 and v[11] == 0 for v in VERTEX.iter_unpack(vertices)))

    def test_sills_return_toward_seat(self):
        vertices, _ = self.batches[-1, -1, -1, 0]
        # Track the outer edge in metres as it comes back toward the seat.
        # A horizontal dashboard extension would keep widening at the sides.
        for side in (-1, 1):
            edge = [(side*x, -z, side*cockpit.FOCUS*x/-z, 524.5 + cockpit.FOCUS*y/z)
                    for x, y, z, *_ in VERTEX.iter_unpack(vertices) if side*x > .39]
            self.assertTrue(edge)
            # Follow the inside lip at its exact stations. A wider search
            # would also pick up the raised windscreen frame beyond it.
            for offset, top, depth in ((693, 732, .40), (876, 837, .32), (1123, 1008, .25)):
                section = [(y, d, x) for x, d, u, y in edge if abs(u-offset) < .05]
                self.assertTrue(section)
                y, d, x = min(section)
                self.assertAlmostEqual(x, .405, delta=.015)
                self.assertAlmostEqual(y, top, delta=14)
                self.assertAlmostEqual(d, depth, delta=.015)

    def test_coaming_depth_and_side_coverage(self):
        vertices, _ = self.batches[-1, -1, -1, 0]
        dash = list(VERTEX.iter_unpack(vertices))
        paint = cockpit.SURFACES[cockpit.FAIRING][0]
        lights = cockpit.SURFACES[cockpit.GREEN][0]
        for side in (-1, 1):
            # The far lip behind the lamps must have a visible top surface,
            # separated from the fascia by at least 15 cm in depth.
            outer = [(side*v[0], v[1], -v[2]) for v in dash if v[-1] == paint and side*v[0] > 0]
            depth = max(d for x, y, d in outer if .26 < x < .30)
            self.assertGreater(depth - max(-v[2] for v in dash if v[-1] == lights and side*v[0] > 0), .15)
            self.assertLess(max(x for x, y, d in outer), .47)
            # At the widest view, even leaning toward this rail and sitting
            # back against the seat must leave its end below the frame.
            end = [(y,d) for x,y,d in outer if x > .43 and d < .15]
            self.assertTrue(end)
            self.assertTrue(all(-y*cockpit.FOCUS/(d+.014) > 524.5 for y,d in end))

    def test_instrument_recesses(self):
        vertices, _ = self.batches[-1, -1, -1, 0]
        # Compare heights along the local sightlines so the tilted panel
        # itself doesn't count toward the thickness of the instrument hood.
        trim = cockpit.SURFACES[cockpit.ALLOY][0]
        lens = cockpit.SURFACES[cockpit.GLASS][0]
        # Stop just inside the fasteners at x=92 and x=385 on the left,
        # and their mirrored positions on the right.
        for centre, span, top, bottom, clearance in ((750, 110, 570, 590, 9),
                                                      (235, 130, 778, 849, 14),
                                                      (1265, 130, 778, 849, 14)):
            heights = {trim: [], lens: []}
            for v in VERTEX.iter_unpack(vertices):
                x = 750 - cockpit.FOCUS*v[0]/v[2]
                y = 524.5 + cockpit.FOCUS*v[1]/v[2]
                if abs(x-centre) < span and top < y < bottom and v[-1] in heights:
                    heights[v[-1]].append(cockpit.dash(x,y) + 1000*v[2])
            self.assertAlmostEqual(max(heights[lens]), 8, places=3)
            self.assertGreater(min(heights[trim])-max(heights[lens]), clearance)

    def test_windscreen_folds(self):
        vertices, _ = self.batches[-1, -1, -1, BLEND]
        pane = list(VERTEX.iter_unpack(vertices))
        self.assertTrue(all(v[-1] == 16 and 0 < v[15] <= 21 for v in pane))
        # The two folds meet the centre pane at U = ±1. Their projections
        # follow the measured exterior creases at the pilot's five-degree pitch.
        for side in (-1, 1):
            fold = [v for v in pane if v[10] == side]
            self.assertTrue(fold)
            for x, y, z, *_ in fold:
                self.assertAlmostEqual(y/-z, .65449*abs(x)/-z - .28192, delta=.004)
            self.assertTrue(any(side*v[10] > 1.5 for v in pane))
            # Cabin::finish reflects the live console in this plane. Exclude
            # the arched centre and the outer return into the sill.
            mirror = [(x, y, z) for x, y, z, *_ in pane if .110 < side*x < .33]
            self.assertTrue(mirror)
            for x, y, z in mirror:
                self.assertAlmostEqual(.17*abs(x) + y - .28192*z, (.65449+.17)*.1097, delta=.0004)

    def test_surface_data(self):
        self.assertNotIn("images", self.model.doc)
        tags = {v[-1] for vertices, _ in self.batches.values() for v in VERTEX.iter_unpack(vertices)}
        self.assertEqual(tags, {surface[0] for surface in cockpit.SURFACES.values()})
        for mesh in self.model.doc["meshes"]:
            for part in mesh["primitives"]:
                attrs = part["attributes"]
                colors = self.model.attribute(attrs["COLOR_0"], "VEC3")
                self.assertTrue(all(.25 <= r <= 1 and r == g == b for r, g, b in colors))
                normals = self.model.attribute(attrs["NORMAL"], "VEC3")
                self.assertTrue(all(abs(math.hypot(*n) - 1) < 1e-5 for n in normals))

    def test_lamps_and_domes(self):
        vertices, _ = self.batches[-1, -1, -1, STEERING]
        for tag, side in [(8, -1), (13, 1)]:
            lamps = [v for v in VERTEX.iter_unpack(vertices) if v[-1] == tag]
            self.assertTrue(lamps and all(side*v[0] > 0 and v[11] == .5 for v in lamps))
            levels = {round(v[10]*25.6) for v in lamps}
            self.assertEqual(levels, set(range(1, 8)))
            heights = [max(v[1] for v in lamps if round(v[10]*25.6) == i) for i in sorted(levels)]
            self.assertEqual(heights, sorted(heights))
        for right in (False, True):
            radii = [v[10]*3.2 for v in VERTEX.iter_unpack(vertices) if v[-1] == 7 and (v[0] > .05) == right]
            self.assertAlmostEqual(min(radii), 0)
            self.assertAlmostEqual(max(radii), 1)

    def test_fixed_energy_bar(self):
        vertices, _ = self.batches[-1, -1, -1, 0]
        lens = [v for v in VERTEX.iter_unpack(vertices) if v[-1] == 8]
        self.assertEqual({v[10] for v in lens}, {0, 1})
        # Match the shader's rail coordinates. Both ends of the bar must stay
        # in the left access panel, with the fill rising towards the green lamps.
        for v in lens:
            x = 750 + cockpit.FOCUS*v[0]/-v[2]
            y = 524.5 - cockpit.FOCUS*v[1]/-v[2]
            self.assertTrue(77 < x < 235 and 721 < y < 775)
            rail_y = y-747 + .14*(x-152)
            self.assertAlmostEqual(x-84 + .62*rail_y, 136*v[10], delta=.001)
            self.assertLessEqual(abs(rail_y), 8.501)

    def test_mirrored_hinges(self):
        left = self.batches[-1, -1, -1, STRAFE_LEFT][0]
        right = self.batches[-1, -1, -1, STRAFE_RIGHT][0]
        a = {(-v[0], v[1], v[2]) for v in VERTEX.iter_unpack(left)}
        b = {v[:3] for v in VERTEX.iter_unpack(right)}
        self.assertEqual(a, b)
        # The end of the actual pin must coincide with the renderer's axis.
        pin = (.05923003, .01535627, -.04338020)
        self.assertLess(min(math.dist(v, pin) for v in b), 1e-6)


if __name__ == "__main__":
    unittest.main()
