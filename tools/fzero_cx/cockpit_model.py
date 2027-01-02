#!/usr/bin/env python3
"""Build the Blue Falcon pilot mesh and steering assembly from measured profiles.

The two console wings and raked steering wheel have independent depth
profiles. Dimensions below are drafting coordinates on the 1500 x 1049 reference
with axial distances in millimetres. Convert to metres in eye space for glTF.
The steering node's rest transform is also the pivot in draw_cockpit_model.
"""
import argparse
import json
import math
import struct
import sys
from collections import defaultdict
from pathlib import Path

if __package__:
    from .cockpit_ao import ambient
else:
    from cockpit_ao import ambient

FOCUS = 696
# The 312 mm spindle and its tilt also define the hinge frame in cx.cpp.
HUB_Y = 827
TILT = (HUB_Y-524.5)/FOCUS
PIVOT = (0, -0.312*TILT, -0.312)

# Shader ID, sRGB pigment, metalness, roughness, clear coat. Keep the IDs stable
# for existing CX assets. The old overhead light used ID 11.
SURFACES = {
    "Graphite housing": (1, (39, 39, 43), .42, .27, .65),
    "Machined aluminium": (2, (191, 191, 196), .81, .34, .18),
    "Instrument glass": (3, (4, 17, 10), .08, .13, .32),
    "Rubber seal": (4, (18, 19, 23), .01, .86, 0),
    "Pebbled rubber": (5, (40, 39, 41), .02, .63, 0),
    "Yellow strafe paddle": (6, (247, 171, 13), .38, .32, .62),
    "Boost lens": (7, (5, 65, 212), .12, .14, .94),
    "Energy lamps": (8, (234, 28, 12), .05, .25, .48),
    "Carbon twill": (9, (31, 37, 47), .32, .42, .28),
    "Dark titanium": (10, (81, 85, 95), .78, .35, .18),
    "Console lamps": (12, (19, 248, 91), .05, .22, .45),
    "Speed lamps": (13, (12, 208, 247), .05, .25, .48),
    "Recess": (14, (9, 10, 14), .03, .85, 0),
    "Silkscreen": (15, (243, 244, 246), .03, .55, 0),
    "Sapphire windscreen": (16, (52, 97, 143), 0, .10, .82),
    "Enamel fairing": (17, (16, 54, 138), .58, .24, .81),
    "Dash top": (18, (40, 47, 59), .33, .50, .20),
}
(SHELL, ALLOY, GLASS, RUBBER, GRIP, GOLD, DOME, ENERGY, CARBON, TITANIUM,
 GREEN, SPEED, RECESS, WHITE, WINDSCREEN, FAIRING, DECK) = SURFACES
PADDLES = ("Strafe left", "Strafe right")
BODY, INLAY = "Hull paint", "Trim inlay"


def normalize(v):
    scale = math.hypot(*v)
    if scale < 1e-12:
        raise ValueError(f"Degenerate vector {v}")
    return tuple(a / scale for a in v)


def cross(a, b):
    return tuple(a[i-2] * b[i-1] - a[i-1] * b[i-2] for i in range(3))


def subtract(a, b):
    return tuple(x-y for x, y in zip(a, b))


def dash(x, y):
    return 490 / (1 + 0.00055 * (y-700) + 0.00047 * max(0, abs(x-750)-180))


def wheel(x, y):
    # The spindle runs directly from the hub to the driver's eye.
    return 312 / (1 + (y-HUB_Y)*TILT/(FOCUS*(1+TILT*TILT)))


class Mesh:
    def __init__(self, name, surface, cabin=None):
        self.name = name
        self.surface = surface
        self.faces = defaultdict(list)
        self.mirror = False
        self.cabin = cabin

    def vertex(self, x, y, raise_mm, u=None, v=None):
        u, v = x if u is None else u, y if v is None else v
        if self.mirror:
            x, u = 1500-x, 1500-u
        distance = (self.surface(x, y)-raise_mm) / 1000
        pos = ((x-750)*distance/FOCUS, (524.5-y)*distance/FOCUS, -distance)
        if self.surface == wheel:
            pos = subtract(pos, PIVOT)
            u -= 350
        # These coordinates carry radial lens position or lamp number, never a picture.
        return pos, (u/2048, v/1024)

    def tri(self, finish, a, b, c):
        # Hard normals at seams and chamfers. Tangents are orthogonal to the
        # normal even on the end caps where the texture folds over the lip.
        p, q, r = a[0], b[0], c[0]
        n = normalize(cross(subtract(q, p), subtract(r, p)))
        eye = subtract((0,0,0),PIVOT) if self.surface == wheel else (0,0,0)
        if sum(x*y for x, y in zip(n, subtract(p,eye))) > 0:
            b, c = c, b
            n = tuple(-x for x in n)
        t = normalize(cross((0, 1, 0) if abs(n[1]) < 0.96 else (0, 0, 1), n))
        self.faces[finish].extend((xyz, n, (*t, -1), uv) for xyz, uv in (a, b, c))

    def band(self, finish, a, b, loop=False):
        assert len(a) == len(b)
        for i in range(0 if loop else 1, len(a)):
            self.tri(finish, a[i-1], a[i], b[i])
            self.tri(finish, b[i], b[i-1], a[i-1])

    def loft(self, outline, layers, cap=None, center=None):
        """Nested extrusions. Each layer has radial scale, relief and finish."""
        if center is None:
            center = tuple(sum(axis)/len(outline) for axis in zip(*outline))
        cx, cy = center
        previous = None
        for sx, sy, height, finish in layers:
            ring = [self.vertex(cx+(x-cx)*sx, cy+(y-cy)*sy, height) for x, y in outline]
            if previous:
                self.band(finish, previous, ring, True)
            previous = ring
        if cap:
            middle = self.vertex(cx, cy, height)
            for i, vertex in enumerate(ring):
                self.tri(cap, middle, ring[i-1], vertex)

    def bolt(self, x, y, radius, height, squash=1, segments=12):
        outline = [(x+radius*math.cos(i*math.tau/segments), y+radius*squash*math.sin(i*math.tau/segments))
                   for i in range(segments)]
        self.loft(outline, [(1,1,height,RUBBER), (.88,.88,height+.6,ALLOY), (.65,.65,height+1.5,ALLOY),
                            (.46,.46,height+1.5,ALLOY), (.4,.4,height+.35,RUBBER)], RUBBER)


def windscreen(cabin=None):
    """Front pane and side facets, measured on the Race Edition canopy glass."""
    m = Mesh("Canopy glass", None)
    # Eye (0, .73, -.665) looking five degrees down. The two folds run from
    # the roof to the nose. Keep each shared edge watertight, with no rails.
    c, s = math.cos(math.radians(5)), math.sin(math.radians(5))
    previous = None
    for i in range(13):
        t = i / 12
        depth = .0231 + .7359*t
        half = .1094 + .0006*t
        if cabin:
            half *= cabin.pane
        lip = .0649 - .2783*t
        crown = .0086 * 4*t*(1-t)
        if cabin:
            crown *= cabin.curve
        side_width = .36 - .10*t*t
        half_row = []
        for j in range(15):
            # A shallow arch flows into the two more steeply raked sides.
            if j <= 6:
                x = half * (j/6)
                y = lip + crown*(1-(j/6)**2)
            else:
                u = (j-6)/8
                x = half + side_width*u
                y = lip
            # Extend the two side facets above the new outer rails. The
            # renderer mirrors the panel around this plane in eye space.
            # Turn the very edge down into the sill, out of the side view.
            drop = .20 if j == 14 else 0
            rake = cabin.rake if cabin else .17
            half_row.append((x, c*y+s*depth-rake*max(0, x-half)-drop, s*y-c*depth))
        points = [(-x,y,z) for x,y,z in half_row[:0:-1]] + half_row
        # U measures the lateral distance in units of the centre pane half-width.
        row = [(p, (p[0]/half, t)) for p in points]
        if previous:
            m.band(WINDSCREEN, previous, row)
        previous = row
    return m


def dashboard(cabin=None):
    if __package__:
        from .cockpit_console import console
    else:
        from cockpit_console import console
    m = Mesh("Instrument panel", dash, cabin)
    console(m, sys.modules[__name__])
    return m


def yoke():
    if __package__:
        from .cockpit_hub import hub
        from .cockpit_grips import handles
    else:
        from cockpit_hub import hub
        from cockpit_grips import handles
    m = Mesh("Steering controls", wheel)
    hub(m, sys.modules[__name__])
    handles(m, sys.modules[__name__])
    m.mirror = False
    # Local spindle axis lies on the eye-to-hub ray. Seat the wide bearing
    # behind the centre bridge and carry the shaft back into the dashboard.
    length = math.hypot(PIVOT[1], PIVOT[2])
    s, c = -PIVOT[1]/length, -PIVOT[2]/length
    last = None
    # The centre casting hides the bearing. Keep its shoulder and shaft.
    for depth, radius, finish in [(18,23,RUBBER), (26,36,RUBBER), (34,36,TITANIUM),
                                  (43,21,ALLOY), (190,21,RUBBER)]:
        ring = []
        for i in range(6):
            a = math.tau*i/6
            x, y = radius*math.cos(a), radius*math.sin(a)
            xyz = (x*.001, (c*y-s*depth)*.001, (-s*y-c*depth)*.001)
            ring.append((xyz, ((400+x)/2048, (713+y)/1024)))
        if last:
            m.band(finish, last, ring, True)
        last = ring
    return m


def paddle_mesh(right):
    if __package__:
        from .cockpit_grips import paddle
    else:
        from cockpit_grips import paddle
    m = Mesh(PADDLES[right], wheel)
    m.mirror = right
    paddle(m, sys.modules[__name__])
    return m


def smooth(mesh):
    # Angle-weight adjacent faces. Preserve deliberate breaks at the edge of
    # a bezel or switch while smoothing the shoulders and rounded palm swells.
    for name, verts in mesh.faces.items():
        neighbors = defaultdict(list)
        angle = 66 if name in (GRIP, SHELL, GOLD, DOME) else 47
        limit = math.cos(math.radians(22 if name == WINDSCREEN else angle))
        for i in range(0,len(verts),3):
            face = verts[i:i+3]
            for j,(p,n,_,_) in enumerate(face):
                a = normalize(subtract(face[j-1][0],p))
                b = normalize(subtract(face[j-2][0],p))
                theta = math.acos(max(-1,min(1,sum(x*y for x,y in zip(a,b)))))
                neighbors[p].append((n,theta))
        for i,(p,n,_,uv) in enumerate(verts):
            weighted = [(d,w) for d,w in neighbors[p] if sum(a*b for a,b in zip(n,d)) > limit]
            normal = normalize(tuple(sum(d[j]*w for d,w in weighted) for j in range(3)))
            tangent = normalize(cross((0,1,0) if abs(normal[1]) < .96 else (0,0,1),normal))
            verts[i] = p, normal, (*tangent,-1), uv


def export(path, cabin=None):
    """Emit the same indexed, embedded GLB subset as the race model."""
    buf = bytearray()
    doc = {"asset": {"version": "2.0", "generator": "F-ZERO CX cockpit"},
           "scenes": [{"nodes": []}], "scene": 0, "nodes": [], "meshes": [], "bufferViews": [],
           "accessors": [], "materials": [], "extensionsUsed": ["KHR_materials_clearcoat"]}

    def view(data):
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(buf), "byteLength": len(data)})
        buf.extend(data)
        buf.extend(bytes(-len(buf) % 4))
        return len(doc["bufferViews"])-1

    def attribute(values, shape):
        index = shape == "SCALAR"
        data = struct.pack(f"<{len(values)}H", *values) if index else b"".join(
            struct.pack(f"<{len(v)}f", *v) for v in values)
        acc = {"bufferView": view(data), "componentType": 5123 if index else 5126,
               "type": shape, "count": len(values)}
        if not index:
            acc.update(min=list(map(min, zip(*values))), max=list(map(max, zip(*values))))
        doc["accessors"].append(acc)
        return len(doc["accessors"])-1

    surfaces = SURFACES.copy()
    if cabin:
        doc["extras"] = {"cxCockpit": {"id": cabin.index, "paint": cabin.paint}}
        surfaces[BODY] = (19, (255, 255, 255), .19, .39, .42)
        surfaces[INLAY] = (20, cabin.trim, .35, .35, .48)
    for name, (surface_id, pigment, metal, rough, coat) in surfaces.items():
        transparent = name == WINDSCREEN
        rgb = [(c/255/12.92 if c <= 10 else ((c/255+.055)/1.055)**2.4) for c in pigment]
        doc["materials"].append({"name": name, "doubleSided": True,
            "extras": {"cxSurface": surface_id},
            "alphaMode": "BLEND" if transparent else "OPAQUE",
            "pbrMetallicRoughness": {"baseColorFactor": [*rgb,.08 if transparent else 1],
                                     "roughnessFactor": rough,
                                     "metallicFactor": metal},
            "extensions": {"KHR_materials_clearcoat": {"clearcoatFactor": coat}}})
    # The exterior roof frame sits above the driver's forward field of view.
    moving = () if cabin else (yoke(), paddle_mesh(False), paddle_mesh(True))
    for mesh in (dashboard(cabin), *moving, windscreen(cabin)):
        node = {"name": mesh.name, "mesh": len(doc["meshes"])}
        if mesh.surface == wheel:
            node["translation"] = PIVOT
        doc["scenes"][0]["nodes"].append(len(doc["nodes"]))
        doc["nodes"].append(node)
        parts = []
        smooth(mesh)
        ao = None if WINDSCREEN in mesh.faces else ambient(mesh)
        for finish, vertices in mesh.faces.items():
            unique = {}
            indices = [unique.setdefault(v, len(unique)) for v in vertices]
            p, n, t, uv = zip(*unique)
            # V selects the stationary console or moving wheel. U is the fill
            # position on the dash (0..1), the wheel lamp index / 25.6 or
            # the dome radius * 640/2048. On a grip it selects the groove lip.
            if finish != WINDSCREEN:
                group = 0.5 if mesh.surface == wheel else 0.0
                if finish == FAIRING:
                    # Distance around the clear-coated outer bead.
                    uv = [(u, group) for u, _ in uv]
                elif not group and finish not in (ENERGY, GREEN):
                    # Occlusion for the reflected light on stationary trim.
                    # Legacy exports had zero in this slot (fully exposed).
                    uv = [(1-ao[pos,normal], group) for pos,normal in zip(p,n)]
                else:
                    uv = [(u if finish in (ENERGY, SPEED, DOME, GRIP) else 0.0, group) for u, _ in uv]
            colours = [(ao[pos,normal] if ao is not None else 1.0,)*3 for pos,normal in zip(p,n)]
            attrs = {"POSITION": attribute(p,"VEC3"), "COLOR_0": attribute(colours,"VEC3"), "NORMAL": attribute(n,"VEC3"),
                     "TANGENT": attribute(t,"VEC4"), "TEXCOORD_0": attribute(uv,"VEC2")}
            parts.append({"material": list(surfaces).index(finish), "attributes": attrs,
                          "indices": attribute(indices,"SCALAR")})
        doc["meshes"].append({"name": mesh.name, "primitives": parts})
        print(mesh.name, sum(map(len,mesh.faces.values()))//3, "triangles")
    doc["buffers"] = [{"byteLength": len(buf)}]
    meta = json.dumps(doc, separators=(",",":")).encode()
    meta += b" " * (-len(meta) % 4)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack("<4sIII4s", b"glTF", 2, 28+len(buf)+len(meta), len(meta), b"JSON")
                     + meta + struct.pack("<I4s",len(buf),b"BIN\0") + buf)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    export(args.output)
