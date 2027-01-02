"""Optional local Blender studio. Run from the repository root with --background --python."""

import argparse
import html
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).parent))
from vehicle_source import TITLES, ROOT, read


def aim(obj, focus):
    obj.rotation_euler = (Vector(focus) - obj.location).to_track_quat('-Z', 'Y').to_euler()


def studio():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.use_denoising = True
    scene.world = bpy.data.worlds.new('Studio')
    scene.world.use_nodes = True
    sky = scene.world.node_tree.nodes.get('Background')
    sky.inputs[0].default_value = (.31, .40, .65, 1)
    sky.inputs[1].default_value = .58
    scene.view_settings.look = 'AgX - Medium High Contrast'
    for pos, size, rgb, watts in [((-3,-3,5), (5,.65), (.64,.77,1), 510),
                                  ((2,2,6), (5,3), (1,.9,.82), 560),
                                  ((4,-3,2), (4,1), (.4,.6,1), 330),
                                  ((-4,1,.6), (4,.3), (1,.44,.25), 140)]:
        bpy.ops.object.light_add(type='AREA', location=pos)
        obj = bpy.context.object
        aim(obj, (0,0,.52))
        obj.data.shape = 'RECTANGLE'
        obj.data.size, obj.data.size_y = size
        obj.data.energy, obj.data.color = watts, rgb
    bpy.ops.mesh.primitive_plane_add(size=200, location=(0,0,-.17))
    floor = bpy.data.materials.new('Floor')
    floor.diffuse_color, floor.roughness = (.02,.027,.047,1), .32
    bpy.context.object.data.materials.append(floor)
    bpy.ops.object.camera_add()
    scene.camera = bpy.context.object
    scene.camera.data.lens = 55
    return scene


def garage_parts(directory, data, i):
    # Pair same-number modules so one sweep displays every part once. Body
    # sockets come from FMI in the same order used by sel_machine_disp_draw.
    body = (data/'files/vehicle_parts'/f'parts_bdy{i:02}.fmi').read_bytes()
    colors = ('2675cf', 'c32e37', 'ffb32f', '148482', '624ca6')
    yield directory/f'bdy{i:02}.glb', (0,0,0), colors[(i-1)%len(colors)]
    yield directory/f'cpt{i:02}.glb', read(body,0x208+20,'3f'), 'c1cedd'
    yield directory/f'bst{i:02}.glb', read(body,0x208,'3f'), colors[(i-1)%len(colors)]


def import_model(path, mount, swatch):
    bpy.ops.import_scene.gltf(filepath=str(path.resolve()))
    objects = list(bpy.context.selected_objects)
    x,y,z = mount
    for ob in objects:
        if not ob.parent:
            ob.location += Vector((x,-z,y))
    if swatch:
        # Tint the panel textures only. Keep seals, glass and engine hardware intact.
        painted = {m for obj in objects if obj.type == 'MESH' for m in obj.data.materials
                   if m and m.get('cxPartPaint')}
        if not painted:
            raise ValueError(f'No paint surfaces in {path}')
        for mat in painted:
            tree = mat.node_tree
            base = next(n for n in tree.nodes if n.type == 'BSDF_PRINCIPLED').inputs['Base Color']
            mix = tree.nodes.new('ShaderNodeMixRGB')
            mix.blend_type = 'MULTIPLY'
            mix.inputs[0].default_value = 1
            mix.inputs[2].default_value = tuple((c/255)**2.2 for c in bytes.fromhex(swatch)) + (1,)
            tree.links.new(base.links[0].from_socket, mix.inputs[1])
            tree.links.new(mix.outputs[0], base)
    bpy.context.view_layer.update()
    return [obj.matrix_world @ v.co for obj in objects if obj.type == 'MESH' for v in obj.data.vertices]


def preview(name, models, output, detail):
    scene = studio()
    points = [p for model in models for p in import_model(*model)]
    bounds = [(min(axis), max(axis)) for axis in zip(*points)]
    target = Vector(tuple(.5*(a+b) for a,b in bounds))
    length = max(b-a for a,b in bounds)
    scene.cycles.samples = 20 if detail else 4
    scene.render.resolution_x = 1600 if detail else 640
    scene.render.resolution_y = 1000 if detail else 400
    scene.render.resolution_percentage = 100
    for side, direction in [('front', (-.99,1.61,.80)), ('back', (1.03,-1.62,.92))]:
        scene.camera.location = target + Vector(direction)*length
        aim(scene.camera, target)
        # Frame the actual projected silhouette. Long fins and asymmetrical wings
        # can otherwise leave the picture even when the hull is centred.
        bpy.context.view_layer.update()
        inverse = scene.camera.matrix_world.inverted()
        local = [inverse @ p for p in points]
        u, v = zip(*[(-p.x/p.z, -p.y/p.z) for p in local])
        extent = max(max(u)-min(u), 1.6*(max(v)-min(v)))
        lens = scene.camera.data
        lens.lens = lens.sensor_width*.84/extent
        lens.shift_x = .5*(max(u)+min(u))*lens.lens/lens.sensor_width
        lens.shift_y = .5*(max(v)+min(v))*lens.lens/lens.sensor_width
        folder = output.parent if detail else output
        scene.render.filepath = str(folder / f'{name}-{side}.png')
        bpy.ops.render.render(write_still=True)
    if detail:
        bpy.ops.file.pack_all()
        bpy.ops.wm.save_as_mainfile(filepath=str(output / (name + '.blend')))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dir', type=Path, default=ROOT/'out/Machines')
    parser.add_argument('--detail', help='Render one model at full size and save a packed .blend')
    parser.add_argument('--garage-data', type=Path, help='Also assemble all 75 Garage parts using this data root')
    args = parser.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else [])
    out = args.dir.resolve() / 'Studio'
    out.mkdir(exist_ok=True)
    cards, options = [], []

    def card(name, title, models):
        if args.detail and name != args.detail:
            return
        preview(name, models, out, bool(args.detail))
        label = html.escape(title)
        options.append(f'<option value="{name}">{label}</option>')
        cards.append(f'<section id="{name}"><h2>{label}</h2>'
                     f'<img alt="{label} front" src="{name}-front.png">'
                     f'<img alt="{label} rear" src="{name}-back.png"></section>')

    for i, title in enumerate(TITLES):
        name = title.replace(' ', '-')
        path = args.dir/(name + '.glb')
        if i == 6 and not path.exists():
            path = args.dir.parent/'Blue-Falcon-Race/Blue-Falcon-Race.glb'
        if path.exists():
            card(name, f'{i:02}  /  {title}', [(path, (0,0,0), None)])
    if args.garage_data:
        for i in range(1,26):
            card(f'Garage-{i:02}', f'Garage  /  BDY {i:02} + CPT {i:02} + BST {i:02}',
                 garage_parts(args.dir/'parts', args.garage_data, i))
    if not cards:
        raise ValueError('No matching machine GLBs')
    if not args.detail:
        (out/'Gallery.html').write_text("""<!doctype html><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Machine studio</title>
<style>body{background:#090f1d;color:#eef6ff;font:16px system-ui;margin:auto;max-width:1280px}
header{display:flex;align-items:center;justify-content:space-between;position:sticky;top:0;background:#090f1d}
h1,h2{padding:.5em}h1{font-size:20px}h2{border-top:1px solid #3c526a;color:#a6e2fc;font-size:18px}
select{font:inherit;background:#182d4b;color:white;padding:.5em;max-width:52%;margin-right:1em}
section{scroll-margin-top:96px}img{width:50%;aspect-ratio:8/5}
@media(max-width:680px){img{width:100%}}</style><header><h1>Project Zero / Machine studio</h1>
<select aria-label="Jump to machine" onchange="location.hash=this.value">"""
                                      + ''.join(options) + '</select></header>' + ''.join(cards))


if __name__ == '__main__':
    main()
