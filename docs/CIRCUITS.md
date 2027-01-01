# Enhanced circuits

**F-ZERO CX → Courses → Enhanced circuits** applies to all 26 races in the
five cups. Switch it off for the original course graphics. The option takes
effect when you return to the race. Existing saves keep their
`[fzero_cx] twist_road` preference. The default on a fresh save is off.

Machine graphics, cockpit view and recharge effects have separate controls.
The renderer leaves the disc files, race rules, collision meshes and camera
paths intact. Story stages with their own archives keep their original art.

## Where to try each finish

| Venue | Courses | What changes |
|---|---|---|
| [Mute City](TWIST_ROAD.md) | Twist Road, Serial Gaps, Sonic Oval | Night skyline, rounded towers, steel grating, glass neon rails and copper tunnel lining |
| Casino Palace | Split Oval, Double Branches | Diamond inlays on the transparent deck, warm marquee lights and lit brass trim |
| Sand Ocean | Surface Slide, Lateral Shift | Ceramic slabs, violet markers, stratified rock, wind ripples and sunlit dust |
| Lightning | Loop Cross, Half Pipe, Thunder Road | Recessed copper chevrons, amber lamps and cool shadows in the storm clouds |
| Aeropolis | Multiplex, Dragon Slope, Screw Drive | Chamfered metal, fasteners, window mullions and luminous tower interiors |
| Big Blue | Drift Highway, Ordeal | Glazed aquamarine panels, twin seals and wave crests driven by the original ocean animation |
| Port Town | Aero Dive, Long Pipe, Cylinder Wave | Grooved flight decks, metal gantries and warm light on the docks |
| Green Plant | Mobius Ring, Intersection, Spiral | Honeycomb panels, cool forest shadows and sunlit leaf edges |
| Fire Field | Cylinder Knot, Undulation | Recessed cooling slots, heat-darkened steel and lava glowing along the cliff faces |
| Cosmo Terminal | Trident | Triple channels, amber guidance lights, metal cladding and starlight |
| Phantom Road | Slim-line Slits | Faceted glass, illuminated cube edges and the original scrolling color layers |
| Outer Space | Meteor Stream | Graphite heat shields, satellite panels, meteor relief and nebula detail |

## How it works

The race archive ID, model name and first texture layer identify the material.
The same texture slot can have different roles on different courses.
`cx_surfaces.c` selects track surfaces and `cx_venues.c` selects scenery from
both the stage and background archives. The renderer records the course and
material with each draw so a replay uses the same finish. The original
textures, animated layers, visibility masks, fog and opacity still apply.

`cx_verges.c` fits running lights to the static shoulders and guardrails.
It reads the stage transforms, merges coincident placements and tests each
view's active areas before drawing. The housings follow existing supports.
A bare tube or cylinder may only have fixtures near the start. The race's
barriers and driving line do not move.

Vulkan and OpenGL share `cx_circuits.glsl` and `cx_venues.glsl`. Panel
spacing follows the local texture coordinates. Phantom Road uses model
coordinates for the cuts so the animation stays under the glass.
A filtered 1024 × 1024 texture supplies sky and terrain detail. The renderer
generates it once and reuses it across views.

The [reflection pass](TWIST_ROAD.md#rendering) reprojects visible lamps,
barriers and scenery using the nearest road tangent, surface normals and
depth. Perforations use the original opacity. A single reflected view
approximates curved sections. Detail fades at steep bends and outside the
capture. Geometry the game culled cannot appear in the mirror. Mute City
has its own distant panorama. The other courses use the scene in each
view and light the cockpit from the driver's actual surroundings.

## Verification

The 23 additional stages were checked against their game archives, including
the split and overlapping course objects. The hardware pass placed 22,885
unique lamps across the 23 layouts, before visibility culling.

For each new course, the same scripted Blue Falcon Practice start was run
with original and enhanced scenery. The comparison covered eight matching
21∶9 frames per course from presentation frames 4140 through 4770 and
1,038 recorded race states per run, including the opening demo. A private
capture build skipped drawing unsampled intervals while continuing simulation.
All 23,874 states matched the previous build and the option-off runs.
This check covered the opening sections of each course.

A separate run of the packaged macOS game on Aero Dive produced eight
byte-identical images at the same frames. On an Apple M2 Max with Vulkan,
21∶9, 2× internal scale and 4× MSAA, 1,425 frames without readback between
4140 and 5580 took a median 14.37 ms. The 95th percentile was 17.90 ms.
This virtual-time sample includes presentation. Frame times vary with
the course, other GPU work and shader compilation.

The renderer scene tests check a moving light, occlusion, a reflection
across a groove and its raised face, transparent cutouts, changing the
archive while a texture stays bound and restoring the original surface.

## Timing the Mac app

Run the [circuit benchmark](../tools/render/circuit_benchmark.py) against
an extracted game folder. This example selects Intersection and Ordeal.
Omit `--courses` to test all 26 courses in cup order.

```sh
python3 tools/render/circuit_benchmark.py \
  build/release/ProjectZero/ProjectZero.app/Contents/MacOS/ProjectZero \
  "$FZGX_DATA" build/circuit-benchmark --courses 10 27 --frames 1200
```

Each course gets a fresh test save under the output directory. Choose a new
output directory for the next run. The script starts the normal executable
in a hidden 2520 × 1080 window with VSync and the fixed 60 setting. It
selects the enhanced Blue Falcon cockpit, 21∶9, 2× internal scale, 4× MSAA,
FXAA and very high shadows. It runs Practice in real time, with audio output
disabled. Allow time for the startup sequence and menus on each course.

The summary counts intervals longer than 1.5 game retraces, following the
game's frame pacer. The native cadence is 60,000/1,001 Hz. The presentation
log measures the game's calls to present. The display's scanout timing is
outside that measurement. For individual frame costs and readback stalls,
inspect `perf.csv` alongside `perf.presents.csv` in the course directory.
