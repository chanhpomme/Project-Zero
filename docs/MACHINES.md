# Building race machines

The **F-ZERO CX → Enhanced machines** setting loads optional exterior models for 40 named machines and all 75 Garage parts. **Blue Falcon 2026** still controls the original custom Race Edition. Existing settings files that have no `enhanced_machines` key inherit `blue_falcon_2026`. Restart after changing either model option.

## Rebuild Samurai Goroh's Fire Stingray

Run these commands at the repository root with Python 3, a C++20 compiler and a configured CMake build. The data root must contain your extracted `files/vehicle` folder. A full rebuild also uses `files/vehicle_parts`. This example uses the local macOS build.

```sh
python3 tools/fzero_cx/fleet.py --data build/cx/data --machine fsting
cmake --build build/macos-clang --target fzgx test_gx_scene test_settings -j 10
ctest --test-dir build/macos-clang -R '^(fzero_cx_pack|render_machines|render_machines_gl|app_settings)$' --output-on-failure
```

The example writes `out/Machines/Fire-Stingray.glb` and `out/Machines/04.cx`. The hull wears **05**. The filename uses the zero-based game ID **04**. The build copies only numbered packs into `src/app/fzero-cx/machines` in the build tree. Launch the rebuilt executable to see the result. To update a local macOS app bundle, package the build again with `tools/package/make_app_macos.sh`. Public macOS releases omit these local packs.

## Apply the process to another machine

1. Run `python3 tools/fzero_cx/fleet.py --list` to match a name with its short key in [machines.json](../tools/fzero_cx/machines.json). Each recipe is independent. For instance, use `--machine wcat` for White Cat or `--machine rainp` for Rainbow Phoenix.
2. Choose a finish and fit the engine outlets to the rear view of the original model. Rebuild that key and inspect the GLB. Keep durable edits in the recipe or the generator. Use `--out` for a separate experiment or `--recipes` for a private copy of the JSON. Rebuilding the same key replaces its generated files.
3. Check both ends of the machine, then run the renderer tests and drive it. Once the recipe looks right, regenerate the set and rebuild.

```sh
python3 tools/fzero_cx/fleet.py --data build/cx/data --all --jobs 4
cmake --build build/macos-clang --target fzgx test_gx_scene test_settings -j 10
```

GLBs, CX packs, renders and Blender files are local outputs under the ignored `out/` directory. Only the generator, tests and recipes belong in version control. The original game files and `out/Blue-Falcon-Race` stay intact.

### Garage assemblies

The `--all` command builds the full set. Rebuild just the Garage with `--parts` or name a single module with `--part`.

```sh
python3 tools/fzero_cx/fleet.py --data build/cx/data --part bst06
python3 tools/fzero_cx/fleet.py --data build/cx/data --parts --jobs 4
cmake --build build/macos-clang --target fzgx test_gx_scene -j 10
```

[parts.json](../tools/fzero_cx/parts.json) contains 25 bodies (`bdy01`–`bdy25`), 25 canopy assemblies (`cpt01`–`cpt25`) and 25 boosters (`bst01`–`bst25`). The generator puts editable GLBs and packs numbered 00–74 in `out/Machines/parts`. Their internal CX02 IDs are 41–115. Bodies and canopies have no jets. Boosters store one unit vector per jet after the socket records. Fitting a new booster requires a one-to-one match between the physical outlets and its FMI burner positions.

In a race, each assembly uses the selected body's two FMI attachment points. The Garage paint follows the saved colour of material slot 1 on each part. Glass, seals and turbine inserts retain their own materials. Repeated PNGs share a GPU texture. A missing or unreadable part sends the whole race assembly and its flames back to GX. The emblem editor retains its original projection mesh.

### Fitting the details

Use the original model's local coordinates in metres for engine positions and Fire Stingray's bridge and grilles. The fitted panel measurements below use centimetres. X goes across the machine, Y is up and positive Z points aft. Blender imports this as X across, Z up and positive Y forward.

| Recipe field | How to tune it |
| --- | --- |
| `finish` | `candy`, `enamel`, `pearl`, `alloy` or `satin` controls metal, roughness and clear coat. Fire Stingray uses `enamel` for softer highlights over its four paint schemes. |
| `bells` | Each row is `[x, y, z, radius]` at the lip of an actual engine. Positive X automatically creates its mirror. Zero creates one central engine. Add a row per height for a vertical stack. |
| `petals` | Number of heat-shield segments around each engine. Use smaller counts on narrow outlets. |
| `tilt` | Optional pairs of yaw and elevation in degrees, in the same order as the booster's bells. The opposite side mirrors the yaw. The metal rings, illumination and exhaust share that axis. |
| `vent`, `bow`, `stern` | A pair of mirrored louvers or lights. Each entry gives `[lateral, second coordinate, surface depth, width, length, lateral slope, longitudinal slope]`. Distances are in cm. Vent coordinates are X, Z and height. Lamp coordinates are X, Y and outward depth (−Z at the bow). Slopes give depth change per unit distance. |
| `vents` | Optional rows of `[x, z, width, length, blade count]`. Each creates two grilles projected onto the topmost deck surface. Position them clear of glass, intakes, numbers and moving parts. |
| `lamps` | Optional `[inner x, outer x, y, z]` fitting a mirrored segmented lamp to a flat rear bridge. |

For Fire Stingray the two mouths are at X ±0.224, Y 0.455 and Z 1.744. Its game effect originates farther aft. The generator pairs each physical outlet with the closest original burner, allowing several outlets to share one effect. The game supplies power, boost and timing. The optional **Acceleration** and **Boost (Y)** controls apply to all upgraded machines.

Each enhanced engine uses the Blue Falcon halo shader at full drive. The renderer sets the radius at load time from the nozzle radius and the distance to the nearest other outlet. Closely paired engines keep separate bright cores. The flare fades with viewing angle and expands under boost.

### Cockpit shells

The [base cockpit](BUILDING.md#optional-f-zero-cx-model) supplies the Blue Falcon cabin and the moving controls for the entire fleet. The other 40 machines have individual shells. A garage build selects its shell by cockpit part, so changing the body or booster keeps the same instruments and steering. The 25 modules pick up the garage paint directly.

```sh
python3 tools/fzero_cx/cockpit_fleet.py fsting gfox cpt01
# Omit the keys to generate the entire set
python3 tools/fzero_cx/cockpit_fleet.py
cmake --build build/macos-clang --target fzgx test_gx_scene
ctest --test-dir build/macos-clang -R '^(fzero_cx_pack|render_cockpit|render_cockpit_gl)$' --output-on-failure
```

1. In [cockpit_fleet.py](../tools/fzero_cx/cockpit_fleet.py), find the machine key in `FITS` or the part key in `MODULES`. Measure half the width of the driver's pane and the distance from the nose to the front of the glass, in centimetres. For a garage part measure only the detachable module.
2. Choose the structural profile in [cockpit_shell.py](../tools/fzero_cx/cockpit_shell.py). Adjust the shoulder rise in millimetres, the outward sweep of the pillar (zero for a panoramic opening), and the number of demister vanes. Check both edges at full lean and under braking. Adjust the centre hood and instrument cases in `cockpit_console.py` without moving the display glass.
3. For a named machine, set the trim pigment and four body colours in selector order. The enamel inlays follow the actual geometry. Rebuild, enter the cockpit with D-pad Up and inspect the paint under track lights. Repackage the macOS application after changing local packs.

The generator writes editable GLBs and CX03 files under `out/Cockpits`. Files 00–40 use the chassis ID, except 06 which stays in the base cockpit. Files 41–65 represent cockpit parts 25–49. Each file has an ID, four RGB triples and two batches for the stationary geometry and glass. The runtime keeps the same five cockpit draws including the wheel and paddles. Missing or invalid shells fall back to the base cabin.

### Inspect a model in Blender

Blender is optional. The following commands create a packed Fire Stingray studio file and a two-angle HTML gallery of the GLBs present. The studio renders use separate lighting from the game.

```sh
BLENDER=/Applications/Blender.app/Contents/MacOS/Blender
"$BLENDER" -b --factory-startup --python-exit-code 1 --python tools/fzero_cx/preview_fleet.py -- --detail Fire-Stingray
"$BLENDER" -b --factory-startup --python-exit-code 1 --python tools/fzero_cx/preview_fleet.py -- --garage-data build/cx/data
```

Open `out/Machines/Studio/Fire-Stingray.blend` or `out/Machines/Studio/Gallery.html`. With `--garage-data`, the gallery pairs equal-numbered parts in 25 sample builds, each with a front and rear view. For a single combination use `--detail Garage-06 --garage-data build/cx/data`. Studio colours are examples. Use a GLB's filename stem after `--detail` to make the same working scene for another model. The studio is for inspection and mesh editing. A normal Blender re-export can discard unused paint images, CX metadata or their order. The supported game rebuild starts with the recipe.

## What to verify

- Use `FZGX_TEST_DUMP=/path/to/an/existing/folder` with the renderer tests to keep the game shader captures. When Fire Stingray is installed the tests draw every installed model in all four colours on Vulkan and OpenGL, compare paints and exercise the Stingray's dorsal fin and Groovy Taxi's scrolling roof display. Garage tests draw each part in two colours and fire the angled BST06 outlets independently.
- Check the machine selection screen and a chase-camera race. Verify engine alignment at rest, under acceleration and during boost. In particular check Fire Stingray turning, White Cat's paired outlets and Rainbow Phoenix opening its wings.
- Check a crowded Grand Prix with the normal graphics preset. The game retains distant GX models, original shadow masks, wrecks and the emblem editor. Cockpit selection stays independent of the exterior upgrade.
- For a close comparison, turn **Enhanced machines** off, restart and repeat the same race. A missing or unreadable local pack falls back to the GX model for that one machine.

## Implementation

[vehicle_source.py](../tools/fzero_cx/vehicle_source.py) reads the high-detail rigid GX geometry, texture references and part positions. [fleet.py](../tools/fzero_cx/fleet.py) shares edge positions across texture seams and limits curvature on sharp joins. It fits canopy trim, engine hardware and [surface fittings](../tools/fzero_cx/vehicle_fittings.py). [vehicle_ao.cpp](../tools/fzero_cx/vehicle_ao.cpp) samples nearby geometry in 48 directions and bakes the resulting occlusion into the vertex colours. [vehicle_surface.cpp](../tools/fzero_cx/vehicle_surface.cpp) uses the game's tiled texture decoder to reconstruct the paint and derive normal, occlusion, roughness and metal maps. [vehicle_glb.py](../tools/fzero_cx/vehicle_glb.py) builds tangent frames and embeds those maps.

[pack.py](../tools/fzero_cx/pack.py) retains CX01 for Blue Falcon and the cockpit. CX02 adds a machine ID, ordered rest translations and engine sockets. The draw batches encode independent wrap modes and a four-image paint range. The renderer reuses the race edition's material shader and the original game part poses. All preparation runs offline or at load time.
