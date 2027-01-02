#!/usr/bin/env python3
"""Build a race machine from local Project Zero game data. See docs/MACHINES.md."""

import argparse
import concurrent.futures
import json
import math
import os
import struct
import subprocess
import tempfile
from collections import defaultdict
from pathlib import Path

from cockpit_fleet import profile
from pack import pack
from vehicle_armor import fairings, garage_locks
from vehicle_fittings import fittings
from vehicle_livery import race_finish
from vehicle_glb import Glb, cross, dot, sub, unit
from vehicle_source import NAMES, ROOT, TITLES, machine, models, read, triangles

PARTS = [f'{kind}{i:02}' for kind in ('bdy', 'cpt', 'bst') for i in range(1, 26)]
RECIPES = Path(__file__).with_name('machines.json')
# Metal response, roughness multiplier and clear coat.
FINISH = {'candy': (0.37, 1.06, 0.54), 'alloy': (0.67, 1.18, 0.35),
          'enamel': (0.22, 1.00, 0.26),
          'satin': (0.56, 1.52, 0.24), 'pearl': (0.29, 1.05, 0.48)}
WHITE = (1, 1, 1, 1)


def average(a, b):
    return tuple((x+y)*0.5 for x, y in zip(a, b))


def refine(groups):
    # One edge position per part, even where an atlas seam splits vertex indices.
    # Stay linear on boundaries, creases, and joins with inconsistent endpoint normals.
    edges = {}
    for tris in groups.values():
        for tri in tris:
            for a, b in zip(tri, tri[1:] + tri[:1]):
                if a[0] > b[0]:
                    a, b = b, a
                key = a[0], b[0]
                if key not in edges:
                    edges[key] = a[1], b[1]
                    continue
                pair = edges[key]
                if pair is None or len(pair) != 2 or dot(pair[0], a[1]) < .995 or dot(pair[1], b[1]) < .995:
                    edges[key] = None
                    continue
                mid = average(*key)
                delta = sub(b[0], a[0])
                # Project the midpoint onto the two endpoint tangent planes.
                sa, sb = dot(delta, a[1]), dot(delta, b[1])
                if dot(a[1], b[1]) > .52 and sa*sb < 0:
                    lift = tuple(.12*(sb*y-sa*x) for x, y in zip(a[1], b[1]))
                    weight = .012 / max(.012, math.hypot(*lift))
                    mid = tuple(x+y*weight for x, y in zip(mid, lift))
                edges[key] = mid

    def half(a, b):
        p = edges[tuple(sorted((a[0], b[0])))]
        if not p or len(p) != 3:
            p = average(a[0], b[0])
        return p, unit(average(a[1], b[1]), a[1]), average(a[2], b[2]), average(a[3], b[3])

    for material, tris in groups.items():
        out = []
        for a, b, c in tris:
            ab, bc, ca = half(a, b), half(b, c), half(c, a)
            out.extend(((a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)))
        groups[material] = out


def shadow(glb, assembly):
    """One local accessibility sample per welded position/normal, across UV seams."""
    vertices, faces = {}, []
    surfaces = [(groups, mat) for groups in assembly for mat in groups
                if glb.doc['materials'][mat]['alphaMode'] != 'BLEND']
    for groups, mat in surfaces:
        for tri in groups[mat]:
            faces.extend(vertices.setdefault(v[:2], len(vertices)) for v in tri)
    if not vertices:
        return
    data = struct.pack('<2I', len(vertices), len(faces)//3)
    data += b''.join(struct.pack('<6f', *p, *n) for p, n in vertices)
    data += struct.pack(f'<{len(faces)}I', *faces)
    result = subprocess.run([glb.converter.with_name('ao')], input=data, capture_output=True, check=True)
    shade = struct.unpack(f'<{len(vertices)}f', result.stdout)

    def bake(v):
        p, n, c, uv = v
        k = shade[vertices[p,n]]
        return p, n, (c[0]*k,c[1]*k,c[2]*k,c[3]), uv

    for groups, mat in surfaces:
        groups[mat] = [tuple(map(bake, tri)) for tri in groups[mat]]


def hull(glb, surfaces, finish):
    groups = {}
    for s in surfaces:
        image, alpha = s['image'], s['alpha']/255
        glass = s['trans'] and alpha < 1 and not image
        paint = glb.module and s['tag'] == 1
        col = WHITE
        if glass:
            col = (.026, .112, .155, .58)
            metal, rough, coat = .48, .105, 1
        elif paint or image.startswith('B'):
            metal, rough, coat = FINISH[finish]
            if not glb.has_relief(image):
                rough *= .27
        elif image in ('C17', 'C18', 'C15'):
            metal, rough, coat = .77, .39, .15
        else:
            metal, rough, coat = .22, .35, .29
            if not image and not s['attrs'] & 0x800:
                col = tuple((v/255)**2.2 for v in s['color']) + (1,)
        name = 'Canopy' if glass else f"{image or 'Trim'} / {s['idx']}"
        tint = col[:3] + (col[3] if glass else alpha,)
        mat = glb.material(name, tint, metal, rough, coat, image=image, wrap=s['wrap'], blend=s['trans'])
        if paint:
            glb.doc['materials'][mat].setdefault('extras', {})['cxPartPaint'] = True
        if s['marquee']:
            glb.doc['materials'][mat]['extras']['cxMarqueeMask'] = glb.maps(s['marquee'])[0]

        def vertex(v):
            p, n, rgba, uv = v
            color = tuple((c/255)**2.2 for c in rgba[:3]) + (rgba[3]/255,)
            return p, unit(n), color, uv

        groups[mat] = [tuple(vertex(v) for v in tri) for tri in triangles(s)]
    for _ in range(2):
        refine(groups)
    return groups


def mechanical(glb):
    return {
        'seal': glb.material('Ceramic / black', (.008,.011,.019,1), .32, .48),
        'gun': glb.material('Oxidised steel', (.082,.095,.135,1), .85, .29, .2),
        'lip': glb.material('Turned titanium', (.57,.62,.7,1), .86, .23, .35),
        'heat': glb.material('Tempered bronze', (.4,.19,.066,1), .82, .33, .22),
        'coil': glb.material('Induction ring', (.015,.055,.29,1), .35, .25, emission=(.025,.34,1)),
        'arc': glb.material('Plasma injector', (.08,.36,.91,1), .17, .17, emission=(.19,.7,1)),
        'lamp': glb.material('Amber repeater', (.85,.21,.012,1), .14, .14, emission=(1,.12,.005)),
    }


def turbine(glb, materials, jet, index, petals, axis, style):
    x, y, z, radius = jet[:4]
    groups = defaultdict(list)
    right = unit(cross((0,1,0),axis))
    up = cross(axis,right)

    def rotate(a, b, c):
        return tuple(a*r+b*u+c*d for r,u,d in zip(right,up,axis))

    def point(r, depth, angle, dr, dz):
        u, v = math.cos(angle), math.sin(angle)
        offset = rotate(r*u, r*v, depth)
        pos = tuple(p+radius*d for p,d in zip((x,y,z),offset))
        return pos, unit(rotate(dz*u,dz*v,-dr)), WHITE, (0, 0)

    def band(a, b, mat, start=0, end=math.tau, count=petals*3):
        dr, dz = b[0]-a[0], b[1]-a[1]
        for i in range(count):
            lo, hi = (start+(end-start)*k/count for k in (i, i+1))
            p, q = (point(*a, angle, dr, dz) for angle in (lo, hi))
            r, s = (point(*b, angle, dr, dz) for angle in (lo, hi))
            groups[materials[mat]].extend(((p, q, s), (p, s, r)))

    # The collar overlaps the GX bell. The iris, heat shield and injector sit at distinct depths.
    a = (.95, -.47)
    for r, depth, mat in [(1.025,-.30,'gun'), (1.025,-.24,'lip'), (.975,-.21,'seal'),
                          (.975,.08,'gun'), (.94,.13,'lip'), (.87,.13,'lip'), (.83,.09,'heat'),
                          (.79,-.025,'seal'), (.74,-.025,'coil'), (.7,-.12,'gun'), (.46,-.13,'seal'),
                          (.42,-.11,'lip'), (.38,-.105,'arc'), (.34,-.065,'gun'), (.29,-.042,'coil'),
                          (.25,-.02,'arc'), (.17,.01,'gun'), (.12,.02,'heat'), (0,.02,'seal')]:
        band(a, (r, depth), mat)
        a = (r, depth)
    if style=='drum':
        band((1.049,-.18),(1.066,-.15),'heat')
        band((1.066,-.15),(1.066,-.01),'gun')
        band((1.066,-.01),(1.041,.018),'lip')
    elif style=='ring':
        band((.658,-.03),(.609,-.03),'coil')
        band((.609,-.03),(.579,-.052),'lip')
    for i in range(petals):
        def sector(a, b, mat, gap):
            band(a, b, mat, math.tau*(i+gap)/petals, math.tau*(i+1-gap)/petals, 3)
        sector((1.045,-.20), (1.01,.07), 'heat' if i % 3 == 0 else 'gun', .042)
        sector((1.01,.07), (.969,.11), 'lip', .042)
        if style=='iris':
            sector((.79,.04),(.755,.08),'lip',.045)
            sector((.755,.08),(.608,.16),'gun',.066)
            sector((.608,.16),(.573,.112),'heat',.07)
            sector((.581,.119),(.565,.08),'coil',.12)
        elif style=='drum':
            sector((1.068,-.07),(1.044,.07),'gun',.19)
            sector((1.044,.07),(.973,.126),'heat',.19)
        elif style=='fan':
            sector((.84,.12),(.728,.01),'heat',.20)
        # Swept turbine vanes with a honed leading edge and a dark return.
        pitch = math.tau/petals
        hand = -1 if x < 0 else 1
        for root, tip, tilt, mat in ((.04,.09,.015,'lip'),(.09,.69,.01,'gun'),(.69,.78,-.056,'seal')):
            def vane(t, raise_by):
                angle = hand*(i+t)*pitch
                return (point(.714,-.052+raise_by,angle,1,-.28),
                        point(.458,-.096+raise_by,angle+hand*pitch*(.88 if style=='fan' else .42),1,-.28))
            u,v = vane(root,tilt)
            p,q = vane(tip,tilt-.018)
            groups[materials[mat]].extend(((u,v,p),(v,p,q)))
        sector((.91,.132),(.892,.132),'seal',.15)
        sector((.91,.135),(.892,.135),'heat' if i%2 else 'lip',.32)
    glb.mesh(f'Turbine {index+1:02d}', groups)


def trim(glb, groups, materials):
    """Follow the welded perimeter of each window, including twin and triple canopies."""
    faces = defaultdict(list)
    for mat, tris in groups.items():
        if glb.doc['materials'][mat]['name'] != 'Canopy':
            continue
        edges = {}
        for tri in tris:
            for a, b in zip(tri, tri[1:] + tri[:1]):
                key = tuple(sorted((a[0], b[0])))
                edges[key] = None if key in edges else (a, b)
        neighbors = defaultdict(list)
        for edge in edges.values():
            if edge:
                a, b = edge
                neighbors[a[0]].append(b[0])
                neighbors[b[0]].append(a[0])

        profile = [(-.019,-.003),(-.014,.009),(-.005,.014),(.005,.014),(.014,.009),(.019,-.003)]
        layers = ['seal','gun','lip','gun','seal']

        def section(v, other, sign):
            p, n = v[:2]
            prev = next((q for q in neighbors[p] if q != other), p)
            tangent = sub(other, prev) if sign > 0 else sub(prev, other)
            side = unit(cross(tangent, n))
            return [(tuple(c+u*x+v*y for c, x, y in zip(p,side,n)), n, WHITE, (0,0))
                    for u, v in profile]

        for edge in edges.values():
            if not edge:
                continue
            a, b = edge
            lo, hi = section(a, b[0], 1), section(b, a[0], -1)
            for i, layer in enumerate(layers):
                faces[materials[layer]].extend(((lo[i],hi[i],lo[i+1]), (lo[i+1],hi[i],hi[i+1])))
    if faces:
        glb.mesh('Canopy / titanium surround and seal', faces)


def tail_lights(glb, materials, rail):
    # The Fire Stingray has a thin bridge below the moving dorsal fin.
    inner, outer, height, depth = rail
    faces = defaultdict(list)
    for sign in (-1, 1):
        def plate(x0, x1, y, z, layer):
            corners = [((sign*x, height+h, depth+z), (0,0,1), WHITE, (0,0))
                       for x, h in ((x0,-y),(x1,-y),(x1,y),(x0,y))]
            a,b,c,d = corners
            faces[materials[layer]].extend(((a,b,c), (a,c,d)))

        plate(inner, outer, .014, 0, 'lip')
        plate(inner+.002, outer-.002, .012, .001, 'seal')
        for i in range(5):
            x = inner+(outer-inner)*i/5
            plate(x+.005, x+(outer-inner)/5-.005, .006, .002, 'lamp')
    glb.mesh('Tail / segmented lamps', faces)


def louvers(glb, groups, materials, vent):
    # Project a pair of flanged cooling grilles onto the actual curved deck.
    x, z, width, length, count = vent
    deck = []
    for tris in groups.values():
        for a, b, c in tris:
            p, q, r = a[0], b[0], c[0]
            if min(abs(p[0]), abs(q[0]), abs(r[0])) > x+width or max(map(abs, (p[0],q[0],r[0]))) < x-width:
                continue
            if min(p[2],q[2],r[2]) <= z+length and max(p[2],q[2],r[2]) >= z-length:
                n = cross(sub(q,p), sub(r,p))
                if abs(n[1]) > 1e-8:
                    deck.append((p, q, r, n))

    def top(u, v, lift):
        hits = []
        for a, b, c, n in deck:
            l = ((v-a[2])*(c[0]-a[0]) - (u-a[0])*(c[2]-a[2])) / n[1]
            m = ((u-a[0])*(b[2]-a[2]) - (v-a[2])*(b[0]-a[0])) / n[1]
            if min(l, m, 1-l-m) >= -1e-6:
                hits.append(a[1]+l*(b[1]-a[1])+m*(c[1]-a[1]))
        if not hits:
            raise ValueError(f'{glb.key}: vent outside deck at {u}, {v}')
        return (u, max(hits)+lift, v)

    for sign in (-1, 1):
        faces = defaultdict(list)

        def strip(u0, u1, v0, v1, h0, h1, mat):
            def corner(u, v, h):
                return top(sign*(x+u*width), z+v*length, h)
            a, b = corner(u0, v0, h0), corner(u1, v0, h0)
            c, d = corner(u1, v1, h1), corner(u0, v1, h1)
            for tri in ((a,b,c), (a,c,d)):
                n = unit(cross(sub(tri[2],tri[0]), sub(tri[1],tri[0])))
                if n[1] < 0:
                    n = tuple(-v for v in n)
                faces[materials[mat]].append(tuple((p,n,WHITE,(0,0)) for p in tri))

        for i in range(count):
            a, b = i/count-.5, (i+1)/count-.5
            strip(-.5,.5,a,b,.005,.005,'seal')
            strip(-.41,.41,a+.12/count,b-.15/count,.006,.02,'gun')
            strip(-.41,.41,b-.15/count,b-.06/count,.02,.018,'lip')
            for side in (-1, 1):
                strip(side*.45,side*.5,a,b,.01,.01,'heat')
        for side in (-1, 1):
            for end in (-1, 1):
                u, v = sign*(x+side*.469*width), z+end*.47*length
                p = top(u, v, .016)
                for i in range(6):
                    def tip(j):
                        t = math.pi*j/3
                        return (p[0]+.006*math.cos(t), p[1]-.003, p[2]+.006*math.sin(t))
                    faces[materials['lip']].append(tuple((a,(0,1,0),WHITE,(0,0)) for a in (p,tip(i),tip(i+1))))
        glb.mesh('Port cooling' if sign < 0 else 'Starboard cooling', faces)


def build(task):
    directory, output, converter, tmp, key, recipe = task
    if key in PARTS:
        mid = 41 + PARTS.index(key)
        source = directory.parent / 'vehicle_parts' / ('parts_' + key)
        meshes = [next(models(source.with_suffix('.gma').read_bytes()))]
        pivots, burners = [], []
        if key.startswith('bst'):
            f = source.with_suffix('.fmi').read_bytes()
            burners = [read(f, 0x44+j*56, '3f') for j in range(f[3])]
    else:
        mid = NAMES.index(key)
        meshes, pivots, burners = machine(directory, key)
    jets, axes = [], []
    for i, (x, y, z, radius) in enumerate(recipe.get('bells', [])):
        yaw, pitch = (map(math.radians, recipe['tilt'][i]) if 'tilt' in recipe else (0,0))
        for u in (-x, x) if x else (0,):
            axes.append((math.sin(yaw)*math.cos(pitch)*(-1 if u < 0 else 1),
                         math.sin(pitch), math.cos(yaw)*math.cos(pitch)))
            lip = (u, y, z)
            anchor = min(burners, key=lambda a: math.dist(a[:3], lip))
            jets.append((*lip, radius, *anchor[:3]))
    if key in PARTS and sorted(j[4:] for j in jets) != sorted(burners):
        raise ValueError(f'{key}: expected one bell per exhaust socket')
    assembly = dict(id=mid, pivots=pivots, jets=jets)
    if key.startswith('bst'):
        assembly['axes'] = axes
    glb = Glb(directory, converter, tmp, key, assembly, output)
    spec = recipe.get('fairing')
    if spec:
        glb.register_panels(meshes[0][1], spec['joints'])
    for joint, (name, surfaces) in enumerate(meshes):
        groups = hull(glb, surfaces, recipe['finish'])
        glb.mesh(name, groups, joint, pivots[joint-1] if joint else None)
        if not joint:
            materials = mechanical(glb)
            trim(glb, groups, materials)
            if 'lock' in recipe:
                garage_locks(glb, materials, groups, recipe['lock'])
            if key.startswith(('bdy','bst')):
                fittings(glb, materials, recipe, recipe.get('style','tank'), (148,167,186), 8)
            else:
                cabin = profile(key)
                # Exposed decks keep their original grip panels and small vents.
                if spec and spec['shell'] != 'exposed':
                    number = 0 if key == 'darks' else int(name.split('_')[0])
                    small = spec['panel'][3] < 24
                    materials['art'] = race_finish(glb, output, number, TITLES[mid], spec['art'], small)
                    fairings(glb, materials, groups, spec)
                    recipe = {k:v for k,v in recipe.items() if k != 'vent'}
                fittings(glb, materials, recipe, cabin.style, cabin.trim, cabin.vanes)
            if 'lamps' in recipe:
                tail_lights(glb, materials, recipe['lamps'])
            for i, jet in enumerate(jets):
                style = spec['jet'] if spec else ('drum' if jet[3]>.23 else 'fan' if jet[3]<.16 else 'iris')
                turbine(glb, materials, jet, i, recipe['petals'], axes[i], style)
            for vent in recipe.get('vents', []):
                louvers(glb, groups, materials, vent)
    if key in PARTS:
        output = output / 'parts'
        path = output / (key + '.glb')
        mid -= 41
    else:
        path = output / (TITLES[mid].replace(' ', '-') + '.glb')
    # Bake occlusion after fitting the armor and jets. Child poses are in
    # their own local frames and must never shadow the rest of the vehicle.
    shadow(glb, [g for _,g,joint,_ in glb.pending if not joint])
    for _,g,joint,_ in glb.pending:
        if joint:
            shadow(glb, [g])
    glb.save(path)
    pack(path, output / f'{mid:02d}.cx')


def load_recipes(path, armor=False):
    """Keep the original paint and fittings visible on every standard build."""
    recipes = json.loads(path.read_text())
    for key, spec in json.loads(RECIPES.with_name('fairings.json').read_text()).items():
        if key in recipes:
            if not armor:
                # Surface joints and the internals of each nozzle are independent
                # of the raised covers, extra ducts and secondary artwork.
                spec = dict(shell='exposed', joints=spec['joints'], jet=spec['jet'])
            recipes[key]['fairing'] = spec
    parts = json.loads(RECIPES.with_name('parts.json').read_text())
    if not armor:
        for part in parts.values():
            part.pop('lock', None)
    recipes.update(parts)
    return recipes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, default=ROOT/'build/cx/data')
    parser.add_argument('--out', type=Path, default=ROOT/'out/Machines')
    parser.add_argument('--recipes', type=Path, default=RECIPES)
    parser.add_argument('--armor', action='store_true',
                        help='Include optional raised fairings, secondary artwork and Garage latches')
    parser.add_argument('--jobs', type=int, default=4)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--all', action='store_true')
    group.add_argument('--part', choices=PARTS)
    group.add_argument('--parts', action='store_true', help='only build all Garage parts')
    group.add_argument('--list', action='store_true', help='show the machine IDs, keys and finishes')
    group.add_argument('--machine', choices=[n for n in NAMES if n != 'bfalcon'])
    args = parser.parse_args()
    recipes = load_recipes(args.recipes, args.armor)
    if args.list:
        print('ID  Key       Machine              Finish')
        for mid, key in enumerate(NAMES):
            finish = 'Race Edition (separate)' if key == 'bfalcon' else recipes[key]['finish']
            print(f'{mid:02d}  {key:9} {TITLES[mid]:20} {finish}')
        return
    keys = [args.machine] if args.machine else [n for n in NAMES if n != 'bfalcon']
    if args.parts or args.part:
        keys = [args.part] if args.part else PARTS
    elif args.all:
        keys += PARTS
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    if not (args.data/'files/vehicle/carcmntex.tpl').is_file():
        parser.error(f'Expected extracted files/vehicle under {args.data}. Set --data to your data folder.')
    for key in keys:
        recipe = recipes[key]
        if recipe['finish'] not in FINISH:
            parser.error(f'{key}: unknown finish')
        if key not in PARTS or key.startswith('bst'):
            if not recipe.get('bells') or not 4 <= recipe.get('petals', 0) <= 32:
                parser.error(f'{key}: check bells and petals (4 to 32)')
        for x, y, z, radius in recipe.get('bells', []):
            if not (0 <= x <= 8 and abs(y) <= 8 and abs(z) <= 8 and 0 < radius < 1):
                parser.error(f'{key}: check bell placement and radius')
    args.out.mkdir(parents=True, exist_ok=True)
    if any(k in PARTS for k in keys):
        (args.out/'parts').mkdir(exist_ok=True)
    gx = ROOT/'src/render/gx'
    with tempfile.TemporaryDirectory() as work:
        converter = Path(work)/'surface'
        if any(recipes[k].get('fairing', {}).get('art') for k in keys):
            subprocess.run([os.environ.get('CXX', 'c++'), '-O3', '-std=c++20',
                            RECIPES.with_name('vehicle_finish.cpp'), '-o', Path(work)/'finish'], check=True)
        subprocess.run([os.environ.get('CXX', 'c++'), '-O3', '-std=c++20', '-I', gx,
                        RECIPES.with_name('vehicle_surface.cpp'), gx/'texdecode.cpp', '-o', converter], check=True)
        subprocess.run([os.environ.get('CXX', 'c++'), '-O3', '-std=c++20',
                        RECIPES.with_name('vehicle_ao.cpp'), '-o', Path(work)/'ao'], check=True)
        tasks = [(args.data/'files/vehicle', args.out, converter, work, k, recipes[k]) for k in keys]
        if len(tasks) == 1:
            build(tasks[0])
        else:
            with concurrent.futures.ProcessPoolExecutor(args.jobs) as pool:
                list(pool.map(build, tasks))


if __name__ == '__main__':
    main()
