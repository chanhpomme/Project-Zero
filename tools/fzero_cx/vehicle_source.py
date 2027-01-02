"""Read the high-detail GX hull, ordered child models and FMI hardpoints from an extracted disc."""

from pathlib import Path
import re
import struct

ROOT = Path(__file__).resolve().parents[2]
CAR = (ROOT / 'src/game/main/car.c').read_text()
NAMES = re.findall('"([^"]+)"', CAR.split('static const char* s_car_file_names')[1].split('};')[0])
TITLES = re.findall(r'\{\s*"([^"]+)"', CAR.split('const s_car_display_names')[1].split('};')[0])
table = CAR.split('static const GmaTexRemap s_car_common_tex_remap')[1].split('};')[0]
COMMON = {int(a, 16): int(b, 16) for a, b in re.findall(r'\{(0x[0-9A-F]+),\s*(0x[0-9A-F]+)\}', table)}


def read(data, offset, fmt):
    return struct.unpack_from('>' + fmt, data, offset)


def string(data, offset):
    return data[offset:data.index(0, offset)].decode('ascii')


def archive(path):
    data = path.read_bytes()
    size, expected = struct.unpack_from('<II', data)
    if size > len(data) - 8 or expected > 16 << 20:
        raise ValueError(f'Invalid machine archive {path}')
    out = bytearray()
    ring = bytearray(4096)

    def push(b):
        ring[(len(out) + 0xfee) % 4096] = b
        out.append(b)

    p = 8
    while p < size + 8:
        flags = data[p]
        p += 1
        for bit in range(8):
            if p >= size + 8:
                break
            if flags & (1 << bit):
                push(data[p])
                p += 1
            else:
                lo, hi = data[p:p+2]
                p += 2
                start = lo + ((hi & 0xf0) << 4)
                for i in range((hi & 15) + 3):
                    push(ring[(start + i) % 4096])
    magic, root = read(out, 0, 'II')
    if len(out) != expected or magic != 0x55aa382d:
        raise ValueError(f'Bad archive {path}')
    count, = read(out, root + 8, 'I')
    files = {}
    for i in range(1, count):
        entry, offset, size = read(out, root + i*12, 'III')
        if not entry >> 24:
            files[string(out, root + 12*count + entry)] = out[offset:offset+size]
    return files


def machine(directory, key):
    files = archive(directory / (key + '_p.arc.lz'))
    fmi = files[key + '.fmi']
    pivots = [read(fmi, 0x208 + i*20, '3f') for i in range(fmi[2])]
    # car_model_pose_parts_rest stores Rainbow Phoenix's steering before its two wings at LOD 0.
    if key == 'rainp':
        pivots = [pivots[2], pivots[0], pivots[1]]
    burners = [read(fmi, 0x44 + i*56, '13f') for i in range(fmi[3])]
    # The game binds parts by index. Sonic Phantom includes an unused steering model.
    meshes = list(models(files[key + '.gma']))[:1 + len(pivots)]
    if len(meshes) != 1 + len(pivots):
        raise ValueError(f'{key}: missing moving parts')
    return meshes, pivots, burners


def models(data):
    count, base = read(data, 0, 'II')
    for idx in range(count):
        off, nm = read(data, 8 + idx*8, 'II')
        name = string(data, 8 + count*8 + nm)
        if off == 0xffffffff or name.startswith('pos_'):
            continue
        model = data[base + off:]
        nt, opaque, translucent, matrices, _, p = read(model, 24, '3H2BI')
        if model[:4] != b'GCMF' or read(model, 4, 'I') != (1,) or matrices:
            raise ValueError(f'{name}: expected rigid, fixed-point geometry')
        textures = []
        for i in range(nt):
            flags, tid = read(model, 64 + i*32, 'IH')
            key = 'C%02d' % COMMON.get(tid, tid) if flags & 0x200000 else 'B%02d' % tid
            textures.append((key, flags))
        surfaces = []
        for j in range(opaque + translucent):
            m = model[p:p+96]
            maps = [textures[i] for i in read(m, 22, '3H')[:m[18]]]
            # Reflection, projection and highlight stages are replaced by the CX shader.
            base_map = next(((k, f) for k, f in maps if not f & 0x50a003), ('', 0))
            marquee = base_map[1] & 0x20000 and maps[0][1] & 0x2000
            front, back = read(m, 40, 'II')
            p += 96
            surfaces.append(dict(idx=j, tag=m[21], attrs=read(m, 28, 'I')[0], image=base_map[0],
                                 marquee=maps[0][0] if marquee else None,
                                 wrap=((base_map[1] >> 2) & 3, (base_map[1] >> 4) & 3),
                                 color=tuple(m[4:7]), alpha=m[17], trans=j >= opaque,
                                 lists=(model[p:p+front], model[p+front:p+front+back])))
            p += front + back
        yield name, surfaces


def triangles(surface):
    attrs = surface['attrs']
    color = bool(attrs & 0x800)
    n_uv = bin(attrs >> 13).count('1')
    fmt = struct.Struct('>6h' + ('4B' if color else '') + 'hh'*n_uv)
    for dl in surface['lists']:
        p = 0
        while p < len(dl):
            cmd = dl[p]
            p += 1
            if cmd == 0:
                continue
            n, = read(dl, p, 'H')
            p += 2
            verts = []
            for _ in range(n):
                vals = fmt.unpack_from(dl, p)
                p += fmt.size
                xyz = tuple(v/8192 for v in vals[:3])
                normal = tuple(v/16384 for v in vals[3:6])
                col = vals[6:10] if color else (255,)*4
                coords = vals[10 if color else 6:]
                # The taxi sign has a stationary LED mask and a scrolling colour layer.
                uv = coords[2:4] + coords[:2] if surface['marquee'] else coords[:2]
                uv = tuple(v/8192 for v in uv)
                verts.append((xyz, normal, col, uv))
            if cmd == 0x99:
                faces = ((i+(i&1), i+1-(i&1), i+2) for i in range(n-2))
            elif cmd == 0xa1:
                faces = ((0, i, i+1) for i in range(1, n-1))
            elif cmd == 0x91:
                faces = ((i, i+1, i+2) for i in range(0, n, 3))
            elif cmd == 0x81:
                faces = (f for i in range(0, n, 4) for f in [(i, i+1, i+2), (i, i+2, i+3)])
            else:
                raise ValueError(f'Unsupported GX command {cmd:#x}')
            for a, b, c in faces:
                yield verts[a], verts[b], verts[c]
