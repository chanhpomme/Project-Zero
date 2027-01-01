#!/usr/bin/env python3
"""Exercise the CX01 file contract without a local vehicle or game data."""
import base64
import json
import struct
import tempfile
import unittest
from pathlib import Path

if __package__:
    from .pack import pack
else:
    from pack import pack


PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk"
                       "+A8AAQUBAScY42YAAAAASUVORK5CYII=")


def fixture(indices=(0, 1, 2), png=PNG):
    buf = bytearray()
    views = []
    accessors = []

    def view(data):
        views.append({"buffer": 0, "byteOffset": len(buf), "byteLength": len(data)})
        buf.extend(data)
        buf.extend(bytes(-len(buf) % 4))
        return len(views) - 1

    def attribute(shape, fmt, values):
        accessors.append({"bufferView": view(struct.pack("<" + fmt, *values)), "type": shape,
                          "componentType": 5123 if shape == "SCALAR" else 5126, "count": 3})
        return len(accessors) - 1

    attrs = {
        "POSITION": attribute("VEC3", "9f", (0, 0, 0, 1, 0, 0, 0, 1, 0)),
        "NORMAL": attribute("VEC3", "9f", (0, 0, 1) * 3),
        "TANGENT": attribute("VEC4", "12f", (1, 0, 0, -1) * 3),
        "TEXCOORD_0": attribute("VEC2", "6f", (0, 0, 1, 0, 0, 1)),
        "COLOR_0": attribute("VEC3", "9f", (0.25, 0.5, 0) * 3),
    }
    idx = attribute("SCALAR", "3H", indices)
    paint = {"name": "Cobalt  /  stabilizers",
             "pbrMetallicRoughness": {"baseColorFactor": [0.5, 1, 1, 1], "baseColorTexture": {"index": 1},
                                      "metallicRoughnessTexture": {"index": 2}, "metallicFactor": 0.75,
                                      "roughnessFactor": 0.25},
             "normalTexture": {"index": 0, "scale": 0.5}, "emissiveFactor": [1, 0.5, 0],
             "extensions": {"KHR_materials_clearcoat": {"clearcoatFactor": 0.125},
                            "KHR_materials_emissive_strength": {"emissiveStrength": 2}}}
    glass = [{"alphaMode": "BLEND", "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, a]}}
             for a in (0.5, 0.25)]
    meshes = [{"primitives": [{"attributes": attrs, "indices": idx, "material": i} for i in ids]}
              for ids in ((0, 0), (1,), (2,), (0,))]
    doc = {"asset": {"version": "2.0"}, "scenes": [{"nodes": [0, 1, 2, 3]}],
           "nodes": [{"mesh": 0, "name": "Chassis"}, {"mesh": 1, "name": "Canopy glass"},
                     {"mesh": 2, "name": "HUD"}, {"mesh": 3, "name": "Steering controls", "translation": [0, 1, 0]}],
           "meshes": meshes, "materials": [paint, *glass], "accessors": accessors, "bufferViews": views,
           "samplers": [{}], "textures": [{"sampler": 0, "source": i} for i in range(3)],
           "images": [{"mimeType": "image/png", "bufferView": view(png)} for _ in range(3)],
           "buffers": [{"byteLength": len(buf)}]}
    text = json.dumps(doc).encode()
    text += b" " * (-len(text) % 4)
    return (struct.pack("<4sIII4s", b"glTF", 2, 28 + len(text) + len(buf), len(text), b"JSON") + text
            + struct.pack("<I4s", len(buf), b"BIN\0") + buf)


class PackTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.source = Path(tmp.name) / "fixture.glb"
        self.output = Path(tmp.name) / "fixture.cx"

    def test_round_trip(self):
        self.source.write_bytes(fixture())
        pack(self.source, self.output)
        with self.output.open("rb") as stream:
            def read(fmt):
                return struct.unpack(fmt, stream.read(struct.calcsize(fmt)))

            self.assertEqual(read("<4sII"), (b"CX01", 3, 3))
            for _ in range(3):
                self.assertEqual(stream.read(read("<I")[0]), PNG)
            for flags, n in [(4, 6), (6, 3), (1, 6)]:
                images = (1, 0, 2) if flags & 4 else (-1, -1, -1)
                self.assertEqual(read("<IIiiiI"), (n, n, *images, flags))
                verts = [read("<12f8B4f") for _ in range(n)]
                self.assertEqual(read(f"<{n}I"), tuple(range(n)))
                if flags & 4:
                    # The game's steering transform will translate the local steering vertices.
                    self.assertEqual(verts[1], (1, 0, 0, 0, 0, 1, 1, 0, 0, -1, 1, 0,
                                                99, 188, 0, 255, 128, 64, 0, 255, 0.75, 0.25, 0.125, 0.5))
                else:
                    self.assertTrue(all(v[19] == 0 for v in verts))  # Glass and HUD keep their colours.
                    self.assertEqual([v[15] for v in verts], [64] * 3 + [128] * 3)  # HUD before glass
            self.assertEqual(stream.read(), b"")

    def test_invalid_input_preserves_output(self):
        self.output.write_bytes(b"previous")
        for data in (fixture()[:-1], fixture(indices=(0, 1, 3)), fixture(png=b"invalid")):
            self.source.write_bytes(data)
            with self.assertRaises(ValueError):
                pack(self.source, self.output)
            self.assertEqual(self.output.read_bytes(), b"previous")


if __name__ == "__main__":
    unittest.main()
