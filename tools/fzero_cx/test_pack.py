#!/usr/bin/env python3
"""Exercise the local CX file contracts without a local vehicle or game data."""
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


def fixture(indices=(0, 1, 2), png=PNG, machine=None, cabin=None):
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
    if machine is not None:
        doc["extras"] = {"cxMachine": machine}
        doc["nodes"][3]["extras"] = {"cxJoint": 1}
        paint["extras"] = {"cxLiveries": True}
        doc["images"].extend([doc["images"][0]] * 2)
        doc["samplers"] = [{"wrapS": 33648, "wrapT": 33071}]
        if machine['id'] >= 41:
            doc["scenes"][0]["nodes"] = [0]
            paint["name"] = "Garage"
            paint["extras"] = {"cxPartPaint": True}
    if cabin is not None:
        doc["extras"] = {"cxCockpit": cabin}
        doc["scenes"][0]["nodes"] = [0, 1]
        doc["images"] = []
        doc["materials"][0] = {"pbrMetallicRoughness": {}}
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

    def test_machine(self):
        assembly = dict(id=4, pivots=[[0, 1, 0]], jets=[[0, .5, 1, .125, 0, .5, 2]])
        self.source.write_bytes(fixture(machine=assembly))
        pack(self.source, self.output)
        with self.output.open("rb") as stream:
            self.assertEqual(struct.unpack('<4s5I', stream.read(24)), (b'CX02', 5, 3, 4, 1, 1))
            self.assertEqual(struct.unpack('<10f', stream.read(40)), (0, 1, 0, 0, .5, 1, .125, 0, .5, 2))
            for _ in range(5):
                length, = struct.unpack('<I', stream.read(4))
                self.assertEqual(stream.read(length), PNG)
            for flags, n in [(160, 6), (162, 3), (1, 6)]:
                images = (1, 0, 2) if flags & 32 else (-1, -1, -1)
                self.assertEqual(struct.unpack('<IIiiiI', stream.read(24)), (n, n, *images, flags))
                stream.seek(n*(72+4), 1)
            self.assertEqual(stream.read(), b'')
        for invalid in (dict(id=6), dict(jets=[]), dict(pivots=[]), dict(pivots=[[0,0,0]]*4)):
            self.source.write_bytes(fixture(machine=dict(assembly, **invalid)))
            with self.assertRaises(ValueError):
                pack(self.source, self.output)

    def test_garage(self):
        bell = [[0, .5, 1, .125, 0, .5, 2]]
        for mid in (41, 65, 66, 90, 91, 115):
            assembly = dict(id=mid, pivots=[], jets=bell if mid >= 91 else [], axes=[[0,0,1]])
            self.source.write_bytes(fixture(machine=assembly))
            pack(self.source, self.output)
            data = self.output.read_bytes()
            self.assertEqual(struct.unpack_from('<4s5I', data), (b'CX02', 5, 1, mid, 0, len(assembly['jets'])))
            vertex = 24 + 40*len(assembly['jets']) + 5*(4+len(PNG)) + 24
            self.assertEqual(data[vertex+55], 255)  # Material uses the live Garage colour.
        for mid, jets, pivots in [(41,bell,[]), (90,[],[[0,0,0]]), (91,[],[]), (91,bell,[]), (116,bell,[])]:
            self.source.write_bytes(fixture(machine=dict(id=mid, pivots=pivots, jets=jets)))
            with self.assertRaises(ValueError):
                pack(self.source, self.output)

    def test_cockpit_shell(self):
        palette = [[4, 5, 6], [7, 8, 9], [10, 11, 12], [13, 14, 15]]
        cabin = dict(id=4, paint=palette)
        self.source.write_bytes(fixture(cabin=cabin))
        pack(self.source, self.output)
        header = struct.pack('<4sIII', b'CX03', 0, 2, 4)
        self.assertEqual(self.output.read_bytes()[:28], header + bytes(range(4, 16)))
        for invalid in (dict(id=6), dict(id=66), dict(paint=palette[:3]), dict(paint=[[0, 1]]*4)):
            self.source.write_bytes(fixture(cabin=dict(cabin, **invalid)))
            with self.assertRaises(ValueError):
                pack(self.source, self.output)

    def test_invalid_input_preserves_output(self):
        self.output.write_bytes(b"previous")
        for data in (fixture()[:-1], fixture(indices=(0, 1, 3)), fixture(png=b"invalid")):
            self.source.write_bytes(data)
            with self.assertRaises(ValueError):
                pack(self.source, self.output)
            self.assertEqual(self.output.read_bytes(), b"previous")


if __name__ == "__main__":
    unittest.main()
