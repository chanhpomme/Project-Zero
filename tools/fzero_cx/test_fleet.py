#!/usr/bin/env python3
"""Check the exterior recipes and material bake without extracted game assets."""
import json
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

from fleet import PARTS, RECIPES, load_recipes
from vehicle_armor import Mount, seated
from vehicle_livery import paint_sheet
from vehicle_source import NAMES, ROOT, TITLES


class FleetTest(unittest.TestCase):
    def test_default_exteriors_keep_original_fittings(self):
        machines = json.loads(RECIPES.read_text())
        parts = json.loads(RECIPES.with_name('parts.json').read_text())
        default = load_recipes(RECIPES)
        armored = load_recipes(RECIPES, armor=True)
        for key in set(NAMES) - {'bfalcon'}:
            with self.subTest(machine=key):
                shell = default[key]['fairing']
                self.assertEqual(shell['shell'], 'exposed')
                self.assertFalse({'art', 'panel', 'duct'} & shell.keys())
                for field in ('jet', 'joints'):
                    self.assertEqual(shell[field], armored[key]['fairing'][field])
                fittings = {k:v for k,v in default[key].items() if k != 'fairing'}
                self.assertTrue('vent' in fittings or 'vents' in fittings)
                self.assertEqual(fittings, machines[key])
        for key in PARTS:
            with self.subTest(part=key):
                self.assertEqual(default[key], {k:v for k,v in parts[key].items() if k != 'lock'})
                self.assertEqual(armored[key], parts[key])

    def test_artwork_and_mounts(self):
        designs = json.loads(RECIPES.with_name('fairings.json').read_text())
        self.assertEqual(set(designs), set(NAMES) - {'bfalcon'})
        machines = json.loads(RECIPES.read_text())
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / 'sheet.art'
            for key, design in designs.items():
                with self.subTest(machine=key):
                    self.assertIn(design['jet'], ('drum', 'fan', 'iris', 'ring'))
                    _, _, *stations = design['joints']
                    self.assertEqual(len(stations), 4)
                    self.assertEqual(stations, sorted(set(stations)))
                    if key == 'bbull':
                        self.assertEqual(design['shell'], 'exposed')
                        self.assertFalse({'art', 'panel', 'duct'} & design.keys())
                        self.assertIn('vent', machines[key])
                        continue
                    index = NAMES.index(key)
                    # Dark Schneider occupies slot 30. The AX race numbers then resume at 31.
                    number = 0 if key == 'darks' else index + int(index < NAMES.index('darks'))
                    paint_sheet(path, number, TITLES[index].upper(), design['art'])
                    self.assertEqual({line.split()[0] for line in path.read_text().splitlines()}, {'0', '1'})
                    self.assertIn(design['shell'], ('rib', 'dart', 'edge', 'arc'))
                    for site in ('panel', 'duct'):
                        self.check_mount(design[site])

    def test_garage_latches(self):
        parts = json.loads(RECIPES.with_name('parts.json').read_text())
        self.assertEqual(set(parts), set(PARTS))
        for key in parts:
            if key.startswith('bdy'):
                self.check_mount(parts[key]['lock'])

    def check_mount(self, location):
        width, length = location[3:5]
        self.assertGreater(min(width, length), 0)
        left, right = (Mount({}, {}, location, sign) for sign in (-1, 1))
        for u, v in ((0, 0), (width/2, length/2), (-width/2, -length/2)):
            px, py, pz = right.point(u, v, 0)
            self.assertEqual(left.point(-u, v, 0), (-px, py, pz))

    def test_mount_tracks_curvature_and_ignores_wing(self):
        location = (50, 100, 30, 20, 40, .1, -.2)
        # A high wing, a nearby hump on the opposite side and a point off the lid.
        points = [(.5, .82, 1), (-.55, .34, 1.05), (.8, .345, 1)]
        deck = {0: [[(point, None, None, None) for point in points]]}
        self.assertAlmostEqual(seated(deck, location)[2], 34.77)

    @unittest.skipUnless(shutil.which(os.environ.get('CXX', 'c++')), 'needs a C++20 compiler')
    def test_black_enamel_and_recessed_seam(self):
        gx = ROOT / 'src/render/gx'
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / 'surface'
            subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-I', gx,
                            RECIPES.with_name('vehicle_surface.cpp'), gx/'texdecode.cpp', '-o', exe],
                           check=True)
            src, dst = Path(work) / 'tile.tpl', Path(work) / 'maps'
            # A single GX I8 tile. Read the red (occlusion) channel from the third map.
            def occlusion(row):
                src.write_bytes(struct.pack('>IIIHHI', 1, 1, 20, 8, 4, 0) + bytes(row)*4)
                subprocess.run([exe, src, '0', '1', '1', dst], check=True)
                data = dst.read_bytes()
                self.assertEqual(len(data), 3*8*4*4)
                return data[2*8*4*4::4]

            self.assertEqual(occlusion([5]*8), bytes([255])*32)
            seam = occlusion([146, 146, 146, 5, 146, 146, 146, 146])
            self.assertLess(seam[3], 210)
            self.assertEqual(seam[7], 255)

            # The shared Garage sheets are baked light gradients. Preserve
            # the light and dark tiles without painting a new metal border.
            for tile, shade in ((52, 220), (53, 146), (54, 60), (55, 24)):
                offset = 4 + 16*(tile+1)
                header = struct.pack('>I', tile+1) + bytes(16*tile)
                src.write_bytes(header + struct.pack('>IIHHI', 1, offset, 8, 4, 0) + bytes([shade])*32)
                subprocess.run([exe, src, str(tile), '4', '2', dst], check=True)
                red = dst.read_bytes()[:32*16*4:4]
                self.assertLessEqual(max(abs(v-shade) for v in red), shade*.08 + 3)

            # A silver scuff on black paint, in GX I8 tile order. A white
            # marking in the same position should be left alone.
            def bake(pigment, trace):
                pixels = bytes(pigment if 3 <= x+i < 29 and y+j == 16 else 18
                               for y in range(0, 32, 4) for x in range(0, 32, 8)
                               for j in range(4) for i in range(8))
                src.write_bytes(struct.pack('>IIIHHI', 1, 1, 20, 32, 32, 0) + pixels)
                flags = ['--wear', str(30*256), src] if trace else []
                subprocess.run([exe, src, '0', '8', '1', dst, *flags], check=True)
                data = dst.read_bytes()
                stride = 256*256*4
                self.assertEqual(len(data), 3*stride)
                return tuple(data[i:i+stride] for i in range(0, len(data), stride))

            old = bake(170, False)
            new = bake(170, True)
            self.assertEqual(new, bake(170, True))
            self.assertEqual(bake(255, True), bake(255, False))
            clean = bake(18, False)
            bright = sum(v > 85 for v in new[0][::4])
            self.assertGreater(bright, 0)
            self.assertLess(bright, sum(v > 85 for v in old[0][::4]) * .8)
            for flat, before, after in zip(clean, old, new):
                self.assertNotEqual(flat[::4], after[::4])
                # GX I8 also stores the original intensity in alpha.
                self.assertEqual(before[3::4], after[3::4])
                self.assertEqual(flat[:256*4], after[:256*4])


if __name__ == '__main__':
    unittest.main()
