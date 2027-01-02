"""Editable glTF 2.0 with embedded GX paint variants and CX assembly metadata."""

import json
import math
import struct
import subprocess
import zlib
from pathlib import Path

from vehicle_source import read


def png(width, height, rgba):
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))

    header = struct.pack('>2I5B', width, height, 8, 6, 0, 0, 0)
    rows = b''.join(b'\0' + rgba[i:i+4*width] for i in range(0, len(rgba), 4*width))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) + chunk(b'IDAT', zlib.compress(rows, 5)) + chunk(b'IEND', b'')


def unit(v, fallback=(0, 1, 0)):
    length = math.hypot(*v)
    return tuple(x/length for x in v) if length > 1e-8 else fallback


def sub(a, b):
    return a[0]-b[0], a[1]-b[1], a[2]-b[2]


def dot(a, b):
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]


def cross(a, b):
    return a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]


def indexed(triangles):
    # Split mirrored islands. Accumulate tangents across each continuous UV chart.
    lookup, positions, normals, uvs, colors, tangent, indices = {}, [], [], [], [], [], []
    for a, b, c in triangles:
        u, v = sub(b[0], a[0]), sub(c[0], a[0])
        face = cross(u, v)
        if dot(face, face) < 1.e-19:
            continue
        du, dv = b[3][0]-a[3][0], b[3][1]-a[3][1]
        eu, ev = c[3][0]-a[3][0], c[3][1]-a[3][1]
        det = du*ev-eu*dv
        sign = 1 if det >= 0 else -1
        direction = unit(tuple((x*ev-y*dv)*sign for x, y in zip(u, v)), (0, 0, 0))
        if dot(face, a[1]) < 0:
            b, c = c, b
            sign *= -1
        for vertex in (a, b, c):
            p, n, col, uv = vertex
            i = lookup.setdefault((vertex, sign), len(lookup))
            if i == len(positions):
                positions.append(p)
                normals.append(n)
                colors.append(col)
                uvs.append(uv)
                tangent.append([0, 0, 0, sign])
            for j in range(3):
                tangent[i][j] += direction[j]
            indices.append(i)
    for i, n in enumerate(normals):
        t = tangent[i]
        projection = dot(t, n)
        fallback = unit(cross((0, 1, 0) if abs(n[1]) < 0.9 else (1, 0, 0), n))
        t[:3] = unit(tuple(t[j] - n[j]*projection for j in range(3)), fallback)
    data = dict(POSITION=positions, NORMAL=normals, TANGENT=tangent, COLOR_0=colors, TEXCOORD_0=uvs)
    if uvs and len(uvs[0]) == 4:
        data['TEXCOORD_0'] = [uv[:2] for uv in uvs]
        data['TEXCOORD_1'] = [uv[2:] for uv in uvs]
    return data, indices


class Glb:
    def __init__(self, directory, converter, tmp, key, machine):
        self.directory, self.converter, self.tmp, self.key = directory, converter, tmp, key
        self.doc = dict(asset=dict(version='2.0', generator='Project Zero / race machines'),
                        scene=0, scenes=[dict(nodes=[])], extras=dict(cxMachine=machine),
                        extensionsUsed=['KHR_materials_clearcoat', 'KHR_materials_emissive_strength'],
                        buffers=[], bufferViews=[], accessors=[], images=[], samplers=[], textures=[],
                        nodes=[], meshes=[], materials=[])
        self.images = {}
        self.buf = bytearray()
        self.module = machine['id'] >= 41
        if self.module:
            self.areas = []
            return
        tpl = (directory / key / (key + '.tpl')).read_bytes()
        self.areas = [math.prod(read(tpl, 12 + i*16, 'HH')) for i in range(read(tpl, 0, 'I')[0])]

    def add(self, table, entry):
        entries = self.doc[table]
        entries.append(entry)
        return len(entries)-1

    def view(self, data):
        offset = len(self.buf)
        self.buf.extend(data)
        self.buf.extend(b'\0'*(-len(data) % 4))
        return self.add('bufferViews', dict(buffer=0, byteOffset=offset, byteLength=len(data)))

    def accessor(self, name, values):
        if name == 'indices':
            data = struct.pack(f'<{len(values)}I', *values)
            entry = dict(type='SCALAR', componentType=5125)
        else:
            width = len(values[0])
            data = struct.pack(f'<{width*len(values)}f', *(x for v in values for x in v))
            entry = dict(type=f'VEC{width}', componentType=5126)
            if name == 'POSITION':
                entry.update(min=list(map(min, zip(*values))), max=list(map(max, zip(*values))))
        return self.add('accessors', dict(entry, count=len(values), bufferView=self.view(data)))

    def maps(self, key):
        if key in self.images:
            return self.images[key]
        local, tid = key[0] == 'B', int(key[1:])
        files = [self.directory / 'carcmntex.tpl']
        if local:
            files = [self.directory / self.key / (self.key + suffix + '.tpl')
                     for suffix in ('', '_cv1', '_cv2', '_cv3')]
        # Bodywork is split between atlases. B00 can be a small instrument sheet.
        relief = self.has_relief(key)
        raw = Path(self.tmp) / (self.key + '.rgba')
        colors, detail = [], []
        for i, file in enumerate(files):
            w, h = read(file.read_bytes(), 12 + tid*16, 'HH')
            scale = 1
            if relief and not local:
                scale = 4
            elif relief and tid == self.areas.index(max(self.areas)) and max(w, h) <= 512:
                scale = 2
            emboss = relief and i == 0
            subprocess.run([self.converter, file, str(tid), str(scale), '2' if emboss and not local else str(int(emboss)), raw], check=True)
            data = raw.read_bytes()
            stride = 4*w*h*scale*scale
            encoded = [png(w*scale, h*scale, data[p:p+stride]) for p in range(0, len(data), stride)]
            colors.append(encoded[0])
            detail.extend(encoded[1:])
        if len(set(colors)) == 1:
            colors = colors[:1]
        images = [self.add('images', dict(name=f'{key} {i}', bufferView=self.view(blob), mimeType='image/png'))
                  for i, blob in enumerate(colors + detail)]
        self.images[key] = images[0], len(colors) == 4, images[len(colors):]
        return self.images[key]

    def has_relief(self, image):
        if self.module:
            return image in ('C52', 'C53', 'C54', 'C55')
        return image.startswith('B') and self.areas[int(image[1:])] >= 128*256

    def material(self, name, color, metal, rough, coat=0, emission=None, image='', wrap=(0, 0), blend=False):
        ext = dict(KHR_materials_clearcoat=dict(clearcoatFactor=coat, clearcoatRoughnessFactor=0.15))
        pbr = dict(baseColorFactor=color, metallicFactor=metal, roughnessFactor=rough)
        mat = dict(name=name, doubleSided=True, pbrMetallicRoughness=pbr, extensions=ext,
                   alphaMode='BLEND' if blend else 'OPAQUE')
        if emission:
            ext['KHR_materials_emissive_strength'] = dict(emissiveStrength=4)
            mat['emissiveFactor'] = emission
        if image:
            base, variants, extra = self.maps(image)
            mode = (33071, 10497, 33648)
            sampler = self.add('samplers', dict(wrapS=mode[wrap[0]], wrapT=mode[wrap[1]], minFilter=9987))

            def texture(index):
                return dict(index=self.add('textures', dict(source=index, sampler=sampler)))

            mat['extras'] = dict(cxLiveries=variants)
            pbr['baseColorTexture'] = texture(base)
            if extra:
                mat['normalTexture'] = texture(extra[0])
                pbr['metallicRoughnessTexture'] = mat['occlusionTexture'] = texture(extra[1])
        return self.add('materials', mat)

    def mesh(self, name, groups, joint=0, pivot=None):
        primitives = []
        for material, tris in groups.items():
            arrays, indices = indexed(tris)
            if indices:
                attrs = {k: self.accessor(k, v) for k, v in arrays.items()}
                primitives.append(dict(material=material, attributes=attrs, indices=self.accessor('indices', indices)))
        if not primitives:
            raise ValueError(f'No faces in {name}')
        node = dict(name=name, mesh=self.add('meshes', dict(name=name, primitives=primitives)))
        if joint:
            node.update(translation=pivot, extras=dict(cxJoint=joint))
        self.doc['scenes'][0]['nodes'].append(self.add('nodes', node))

    def save(self, path):
        self.doc['buffers'] = [dict(byteLength=len(self.buf))]
        doc = json.dumps(self.doc, separators=(',', ':'), allow_nan=False).encode()
        doc += b' '*(-len(doc) % 4)
        blob = struct.pack('<4sIII4s', b'glTF', 2, 28+len(doc)+len(self.buf), len(doc), b'JSON')
        path.write_bytes(blob + doc + struct.pack('<I4s', len(self.buf), b'BIN\0') + self.buf)
