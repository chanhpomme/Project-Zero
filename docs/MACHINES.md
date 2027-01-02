# Building race machines

The **F-ZERO CX → Enhanced machines** setting loads optional exterior models for 40 named machines and all 75 Garage parts. **Blue Falcon 2026** still controls the original custom Race Edition. Existing settings files that have no `enhanced_machines` key inherit `blue_falcon_2026`. Restart after changing either model option.

## Rebuild Samurai Goroh's Fire Stingray

Run these commands at the repository root with Python 3, a C++20 compiler and a configured CMake build. The data root must contain your extracted `files/vehicle` folder. A full rebuild also uses `files/vehicle_parts`. This example uses the local macOS build.

```sh
python3 tools/fzero_cx/fleet.py --data build/cx/data --machine fsting
cmake --build build/macos-clang --target fzgx test_gx_scene test_settings -j 10
ctest --test-dir build/macos-clang -R '^(fzero_cx_pack|fzero_cx_fleet|render_machines|render_machines_gl|app_settings)$' --output-on-failure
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

### Fit armor and artwork

The standard build leaves each hull exposed. Use the machine's own graphics, vents and grille
locations. The 40 named builds use the `jet` and `joints` fields of
[fairings.json](../tools/fzero_cx/fairings.json) alongside the machine recipe.
Check the flame pattern on Fire Stingray, the stripes on Sonic Phantom and the camouflage
on Green Panther. All should remain visible from a rear three-quarter view.

For Black Bull, run `python3 tools/fzero_cx/fleet.py --data build/cx/data --machine bbull`.
The output is `29.cx` for race number **30**. Black Bull uses the `exposed` shell. Keep the
original textured shoulder panels (B02), rear engine shroud (B04) and small deck vents visible.
Check the broad, uninterrupted black panels from a rear three-quarter view. The extra detail
comes from the recessed joints, worn paint edges and turbine vanes.

For an offline comparison with the earlier raised panels, use
`python3 tools/fzero_cx/fleet.py --machine fsting --armor --out build/cx/armor`.
This option also enables Garage body latches when building parts. Black Bull always keeps
its exposed shell. Keep any optional fittings clear of moving fins, glass, signs and boost effects.

| Field | How to tune it |
| --- | --- |
| `panel`, `duct` | Each plane uses `[x, z, y, width, length, dy/dx, dy/dz]` in cm on the positive X side. The generator mirrors the slope and raises the foot to meet the curved deck. Check both sides. |
| `shell` | Choose `rib` for exposed rails, `dart` for an offset insert, `edge` or `arc` for different corner cuts. |
| `art` | Pick a motif, then hex colours for base, trim and lettering. [vehicle_livery.py](../tools/fzero_cx/vehicle_livery.py) draws the name and race number on separate sides so they both read correctly. |
| `joints` | Set a lateral rail position in cm, rake and four longitudinal stations in cm. [vehicle_panels.h](../tools/fzero_cx/vehicle_panels.h) projects the seams and fasteners into the hull texture using the original triangle positions. |
| `jet` | Choose `drum`, `iris`, `fan` or `ring`. The engine mouth and exhaust remain aligned to `bells`. |

### Paint and memory

Each named build writes three hull maps to `out/Machines/Finishes/<key>/`. The hull keeps the
original artwork and adds surface detail at 4096 pixels on the long edge. Machines with optional
fairings write three more maps for their shared 4096 × 1024 sheet. Each set contains base colour,
tangent-space normal and ORM
(occlusion, roughness and metallic in the red, green and blue channels). Local contrast identifies
recesses so uniformly dark paint stays smooth. Contact shading includes the new hardware.
Moving parts bake separately in their own local frames.

The game loads the numbered packs once. For the primary hull the race pack uses a 2048-pixel
colour map and 1024-pixel material maps. Other paint schemes use a 1024-pixel main atlas.
Optional fairings use 2048 × 512 or 1024 × 256 depending on the plate width. Garage parts keep
their shared paint maps and original light gradients. A narrow bevel follows the panel edge,
including the diagonal on triangular panels. Vulkan submits uploads
after three machines or twelve modules so temporary staging allocations can be reused before
the whole collection has loaded. Full-resolution master files stay outside the app.

### Rebuild scratches and paint chips

Start with Black Bull (`--machine bbull`) and inspect the two nose panels in profile. The broken
silver trails should follow the panel edges. Rotate the model to check the highlights on the
chipped paint and verify the grip texture and lamp edges are intact.

[WORN_PAINT](../tools/fzero_cx/vehicle_glb.py) lists the original paint sheets that need repair.
Only add a sheet after checking its artwork for silver lettering, lights and trim.
[vehicle_wear.h](../tools/fzero_cx/vehicle_wear.h) finds the direction of old silver streaks,
fills them with nearby pigment and draws individual chips and tapered scratches. The same cut
determines colour, surface relief, roughness and metal exposure. The base livery guides all
four colours so the damage stays in place. New seams fade back on light paint and skip sharp
changes in the artwork. Blue Falcon keeps new wear inside its original chips. All this work
runs during conversion.

The full fleet command covers 40 named builds and 75 Garage parts. Blue Falcon has its own
Race Edition artwork. Rebuild its hull and fins separately with libpng. On Apple Silicon with
Homebrew, run the following commands at the repository root.

```sh
python3 tools/fzero_cx/fleet.py --data build/cx/data --all --jobs 6
python3 tools/fzero_cx/falcon_wear.py --libpng /opt/homebrew/opt/libpng
cmake -S . -B build/macos-clang
cmake --build build/macos-clang --target fzgx -j 10
```

The local build prefers `out/Machines/Blue-Falcon.glb` when present. Regenerate that copy
after editing `out/Blue-Falcon-Race/Blue-Falcon-Race.glb`. The original stays intact.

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

- `fzero_cx_fleet` checks that the standard build retains each machine's own fittings and keeps
  optional covers and latches off. It also checks the optional lettering and mounts. With a
  C++20 compiler it tests paint repair, Garage shading and seam depth using synthetic tiles.
- Measure a 30-machine Grand Prix with `--perf-csv`. Use the race start from the session log
  and count frames above 16.67 ms as well as the 99th percentile. Save comparison screenshots
  in a separate run because PNG encoding stalls the game.
- Use `FZGX_TEST_DUMP=/path/to/an/existing/folder` with the renderer tests to keep the game shader captures. When Fire Stingray is installed the tests draw every installed model in all four colours on Vulkan and OpenGL, compare paints and exercise the Stingray's dorsal fin and Groovy Taxi's scrolling roof display. Garage tests draw each part in two colours and fire the angled BST06 outlets independently.
- Check the machine selection screen and a chase-camera race. Verify engine alignment at rest, under acceleration and during boost. In particular check Fire Stingray turning, White Cat's paired outlets and Rainbow Phoenix opening its wings.
- Check a crowded Grand Prix with the normal graphics preset. The game retains distant GX models, original shadow masks, wrecks and the emblem editor. Cockpit selection stays independent of the exterior upgrade.
- For a close comparison, turn **Enhanced machines** off, restart and repeat the same race. A missing or unreadable local pack falls back to the GX model for that one machine.

## Implementation

[vehicle_source.py](../tools/fzero_cx/vehicle_source.py) reads the high-detail rigid GX geometry, texture references and part positions. [fleet.py](../tools/fzero_cx/fleet.py) shares edge positions across texture seams and limits curvature on sharp joins. It fits canopy trim, engine hardware and [surface fittings](../tools/fzero_cx/vehicle_fittings.py). [vehicle_ao.cpp](../tools/fzero_cx/vehicle_ao.cpp) samples nearby geometry in 48 directions and bakes the resulting occlusion into the vertex colours. [vehicle_surface.cpp](../tools/fzero_cx/vehicle_surface.cpp) uses the game's tiled texture decoder to reconstruct the paint and derive normal, occlusion, roughness and metal maps. [vehicle_glb.py](../tools/fzero_cx/vehicle_glb.py) builds tangent frames and embeds those maps.

[pack.py](../tools/fzero_cx/pack.py) retains CX01 for Blue Falcon and the cockpit. CX02 adds a machine ID, ordered rest translations and engine sockets. The draw batches encode independent wrap modes and a four-image paint range. The renderer reuses the race edition's material shader and the original game part poses. All preparation runs offline or at load time.
