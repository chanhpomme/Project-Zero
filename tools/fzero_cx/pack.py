#!/usr/bin/env python3
"""Batch a local race GLB for the optional F-ZERO CX renderer.

CX01 stores embedded PNGs followed by indexed triangle batches. All scalar
fields are little endian. Preserve the export's GX coordinates and UVs.
CX02 adds a machine ID, child translations, nozzle sockets and colour variants.
CX03 stores a cockpit shell ID and four RGB paint colours before the two fixed batches.
"""
import argparse
import json
import math
import struct
import tempfile
from pathlib import Path


BLEND, STEERING, REPEAT = 1, 2, 4
STRAFE_LEFT, STRAFE_RIGHT = 8, 16
MOVING_PARTS = {"Steering controls": STEERING, "Strafe left": STRAFE_LEFT, "Strafe right": STRAFE_RIGHT}
VERTEX = struct.Struct("<3f3f4f2f4B4B4f")


class Model:
    def __init__(self, path):
        data = path.read_bytes()
        magic, version, size, n, kind = struct.unpack_from("<4sIII4s", data)
        if (magic, version, size, kind) != (b"glTF", 2, len(data), b"JSON"):
            raise ValueError("Expected a binary glTF 2.0 file")
        self.doc = json.loads(data[20:20+n])
        self.machine = self.doc.get('extras', {}).get('cxMachine')
        length, kind = struct.unpack_from("<I4s", data, 20+n)
        self.buf = memoryview(data)[28+n:]
        if kind != b"BIN\0" or length != len(self.buf) or len(self.doc["buffers"]) != 1:
            raise ValueError("Expected a single embedded BIN chunk")

    def view(self, index):
        view = self.doc["bufferViews"][index]
        start = view.get("byteOffset", 0)
        end = start + view["byteLength"]
        if view["buffer"] != 0 or start < 0 or not start < end <= len(self.buf) or "byteStride" in view:
            raise ValueError(f"Expected contiguous data in buffer view {index}")
        return self.buf[start:end]

    def attribute(self, index, shape):
        a = self.doc["accessors"][index]
        if a["type"] != shape or "sparse" in a or a.get("normalized"):
            raise ValueError(f"Unsupported accessor {index}")
        if shape == "SCALAR":
            fmt = {5123: "<H", 5125: "<I"}[a["componentType"]]
        elif a["componentType"] == 5126:
            fmt = {"VEC2": "<2f", "VEC3": "<3f", "VEC4": "<4f"}[shape]
        else:
            raise ValueError(f"Expected floating-point attribute {index}")
        start = a.get("byteOffset", 0)
        size = a["count"] * struct.calcsize(fmt)
        values = self.view(a["bufferView"])[start:start+size]
        if start < 0 or size <= 0 or len(values) != size:
            raise ValueError(f"Invalid accessor range {index}")
        return list(struct.iter_unpack(fmt, values))

    def image(self, image):
        png = self.view(image["bufferView"])
        if image["mimeType"] != "image/png" or png[:8] != b"\x89PNG\r\n\x1a\n":
            raise ValueError("Expected an embedded PNG")
        return png

    def textures(self, material, pbr):
        images = []
        wraps = set()
        for info in (pbr.get("baseColorTexture"), material.get("normalTexture"), pbr.get("metallicRoughnessTexture")):
            if not info:
                images.append(-1)
                continue
            tex = self.doc["textures"][info["index"]]
            sampler = self.doc["samplers"][tex["sampler"]]
            wraps.add((sampler.get("wrapS", 10497), sampler.get("wrapT", 10497)))
            if info.get("texCoord", 0) != 0 or not 0 <= tex["source"] < len(self.doc["images"]):
                raise ValueError("Expected valid image and TEXCOORD_0")
            images.append(tex["source"])
        if self.machine is not None and len(wraps) == 1:
            s, t = [(33071, 10497, 33648).index(w) for w in next(iter(wraps))]
            variants = material.get("extras", {}).get("cxLiveries", False)
            if variants and not 0 <= images[0] <= len(self.doc['images']) - 4:
                raise ValueError('Missing paint variants')
            flags = (32 if variants else 0) | (s << 6) | (t << 8)
            mask = material.get("extras", {}).get("cxMarqueeMask")
            if mask is not None:
                if images[1] != -1 or not 0 <= mask < len(self.doc['images']):
                    raise ValueError('Expected an LED matrix mask in place of the normal map')
                images[1] = mask
                flags |= 1024
            return images, flags
        if wraps and wraps not in ({(10497, 10497)}, {(33071, 33071)}):
            raise ValueError("Expected consistent repeat or clamp sampling for each material")
        return images, REPEAT if (10497, 10497) in wraps else 0

    def batches(self):
        batches = {}
        scene = self.doc["scenes"][self.doc.get("scene", 0)]
        nodes = [self.doc["nodes"][i] for i in scene["nodes"]]
        # Draw glass after the HUD in the shared translucent batch.
        for node in sorted(nodes, key=lambda n: n["name"] == "Canopy glass"):
            joint = MOVING_PARTS.get(node["name"], 0)
            if self.machine is not None:
                index = node.get('extras', {}).get('cxJoint', 0)
                if not 0 <= index <= len(self.machine['pivots']):
                    raise ValueError('Missing machine pivot')
                joint = (0, STEERING, STRAFE_LEFT, STRAFE_RIGHT)[index]
            # The animated matrices supply the wheel and paddle pivot translations.
            if any(k in node for k in ("children", "matrix", "scale", "rotation", "skin")) or (
                    "translation" in node and not joint):
                raise ValueError(f"Apply transforms before exporting {node['name']}")
            for primitive in self.doc["meshes"][node["mesh"]]["primitives"]:
                mat = self.doc["materials"][primitive["material"]]
                pbr = mat["pbrMetallicRoughness"]
                images, flags = self.textures(mat, pbr)
                flags |= {"OPAQUE": 0, "BLEND": BLEND}[mat.get("alphaMode", "OPAQUE")]
                flags |= joint
                vertices, indices = batches.setdefault((*images, flags), (bytearray(), []))
                offset = len(vertices) // VERTEX.size
                count = self.append_vertices(vertices, primitive["attributes"], mat, pbr)
                local = self.attribute(primitive["indices"], "SCALAR")
                if primitive.get("mode", 4) != 4 or len(local) % 3 or max(local)[0] >= count:
                    raise ValueError("Expected valid indexed triangles")
                indices.extend(offset + i for i, in local)
        if not batches:
            raise ValueError("No meshes to pack")
        return batches

    def append_vertices(self, dst, attrs, mat, pbr):
        positions = self.attribute(attrs["POSITION"], "VEC3")
        normals = self.attribute(attrs["NORMAL"], "VEC3")
        tangents = self.attribute(attrs["TANGENT"], "VEC4")
        uvs = self.attribute(attrs["TEXCOORD_0"], "VEC2")
        if "COLOR_0" in attrs:
            index = attrs["COLOR_0"]
            shape = self.doc["accessors"][index]["type"]
            if shape not in ("VEC3", "VEC4"):
                raise ValueError("Expected RGB or RGBA vertex colors")
            colors = self.attribute(index, shape)
        else:
            colors = [(1, 1, 1)] * len(positions)
        if any(len(a) != len(positions) for a in (normals, tangents, uvs, colors)):
            raise ValueError("Mismatched vertex counts")
        ext = mat.get("extensions", {})
        strength = ext.get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1)
        # Saturate strength rather than RGB channels to preserve the hue of bright lamps.
        emit = [unorm(c * min(strength / 4, 1)) for c in mat.get("emissiveFactor", (0, 0, 0))]
        # The fourth emission byte marks painted surfaces for the game's colour selector.
        cobalt = mat.get("name", "").split("/")[0].strip() == "Cobalt"
        paint = 255 if cobalt or mat.get("extras", {}).get("cxPartPaint") else 0
        factors = (pbr.get("metallicFactor", 1), pbr.get("roughnessFactor", 1),
                   ext.get("KHR_materials_clearcoat", {}).get("clearcoatFactor", 0),
                   # The cockpit uses analytic material normals. Reuse the normal-map
                   # scale slot for the surface tag on these unbumped primitives.
                   mat["normalTexture"].get("scale", 1) if "normalTexture" in mat
                   else mat.get("extras", {}).get("cxSurface", 1))
        base = pbr.get("baseColorFactor", (1, 1, 1, 1))
        # A scrolling LED display is unlit. Its stationary mask occupies two material floats.
        mask_uv = None
        if 'cxMarqueeMask' in mat.get('extras', {}):
            mask_uv = self.attribute(attrs['TEXCOORD_1'], 'VEC2')
            if len(mask_uv) != len(positions):
                raise ValueError('Missing LED coordinates')
        for i, (pos, normal, tangent, uv, color) in enumerate(zip(positions, normals, tangents, uvs, colors)):
            if mask_uv is not None:
                factors = (*mask_uv[i], 0, 0)
            if not all(map(math.isfinite, (*pos, *normal, *tangent, *uv, *color, *factors))):
                raise ValueError("Non-finite vertex data")
            r, g, b, a = (x * y for x, y in zip(base, (*color, 1)))
            dst.extend(VERTEX.pack(*pos, *normal, *tangent, *uv, srgb(r), srgb(g), srgb(b), unorm(a),
                                   *emit, paint, *factors))
        return len(positions)


def unorm(x):
    return round(max(0, min(x, 1)) * 255)


def srgb(x):
    return unorm(12.92*x if x <= 0.0031308 else 1.055*x**(1/2.4) - 0.055)


def pack(source, output):
    model = Model(source)
    images = model.doc.get("images", [])
    batches = model.batches()
    triangles = 0
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        path = Path(tmp) / output.name
        with path.open("wb") as stream:
            m = model.machine
            cabin = model.doc.get('extras', {}).get('cxCockpit')
            magic = b"CX03" if cabin else b"CX02" if m is not None else b"CX01"
            stream.write(struct.pack("<4sII", magic, len(images), len(batches)))
            if cabin:
                palette = cabin['paint']
                if (m is not None or not 0 <= cabin['id'] < 66 or cabin['id'] == 6 or images or
                        len(batches) != 2 or sorted(key[3] for key in batches) != [0, BLEND] or
                        len(palette) != 4 or any(len(rgb) != 3 for rgb in palette)):
                    raise ValueError('Invalid cockpit assembly')
                stream.write(struct.pack('<I', cabin['id']))
                for rgb in palette:
                    stream.write(bytes(rgb))
            if m is not None:
                pivots, jets = m['pivots'], m['jets']
                # 41..90 are interchangeable bodies/canopies, 91..115 are boosters.
                module = m['id'] >= 41
                need_jets = not module or m['id'] >= 91
                if (not 0 <= m['id'] < 116 or m['id'] == 6 or len(pivots) > (0 if module else 3)
                        or bool(jets) != need_jets or len(jets) > 8
                        or len(images) > 96 or len(batches) > 64):
                    raise ValueError('Invalid machine assembly')
                stream.write(struct.pack('<III', m['id'], len(pivots), len(jets)))
                for pivot in pivots:
                    stream.write(struct.pack('<3f', *pivot))
                for jet in jets:
                    stream.write(struct.pack('<7f', *jet))
                if module and jets:
                    axes = m.get('axes', [])
                    if len(axes) != len(jets):
                        raise ValueError('Missing booster axes')
                    for axis in axes:
                        if len(axis) != 3 or not (axis[2] > .1 and abs(math.hypot(*axis)-1) < 1e-4):
                            raise ValueError('Expected a rearward unit vector')
                        stream.write(struct.pack('<3f', *axis))
            for image in images:
                png = model.image(image)
                stream.write(struct.pack("<I", len(png)))
                stream.write(png)
            # Opaque geometry first, then decals, then HUD and glass.
            for key in sorted(batches, key=lambda k: (k[3] & BLEND, k[0] == -1)):
                vertices, indices = batches[key]
                stream.write(struct.pack("<IIiiiI", len(vertices) // VERTEX.size, len(indices), *key))
                stream.write(vertices)
                stream.write(struct.pack(f"<{len(indices)}I", *indices))
                triangles += len(indices) // 3
        path.replace(output)
    print(f"{output}: {triangles} triangles, {len(images)} images, {len(batches)} batches")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    pack(args.source, args.output)
