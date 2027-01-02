# Enhanced circuits

**F-ZERO CX → Courses → Enhanced circuits** applies to all 26 races in the
five cups and all nine playable Story chapters. Switch it off for the original course graphics. The option takes
effect when you return to the race. Existing saves keep their
`[fzero_cx] twist_road` preference. The default on a fresh save is off.

Machine graphics, cockpit view and recharge effects have separate controls.
Enhanced circuits also changes the [vehicle destruction effect](game/effects.md#machine-destruction).
The disc files, race rules, collision meshes, Story movies and mission scripts are unchanged.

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

## Story Mode

The nine missions use separate stage archives, 37 through 45. Each one has
its own material selection and light placements. Difficulty levels share
the same scenery. The optional [cockpit view](game/machines.md#f-zero-cx-cockpit)
works in each playable chapter. Press D-pad Up twice from the normal chase view.

| Chapter | Details to look for |
|---|---|
| 1 · Captain Falcon Trains | Emerald simulator towers, polished grating and open panels beneath the capsules |
| 2 · Goroh | Fractured sandstone cliffs, chipped falling boulders and dry asphalt with worn yellow markings and dusty edges |
| 3 · High Stakes in Mute City | Gold and violet casino lighting, marquee reflections and diamond-cut glass with visible trusses below |
| 4 · Challenge of the Bloody Chain | Lit office floors along the quay and expansion joints across the dry highway |
| 5 · Save Jody! | Ribbed tunnel sleeves, amber wall lights and blue accents around the reactor gates |
| 6 · Black Shadow's Trap | A speed-sensitive bomb, firelight on rain-soaked blacktop, warm industrial lighting and cool shadows over Port Town |
| 7 · The F-ZERO Grand Prix | Mute City skyline and towers, a separate starting grid and steel decking |
| 8 · Secrets of the Champion Belt | Hot basalt, glowing lava and cooling fins on the Fire Field road |
| 9 · Enter the Creators | Glowing cube edges and stationary glass facets over shifting colours. Low studs mark the open drops |

In Chapter 6 the rear display on the bomb shows the minimum speed for the
selected difficulty (700, 750 or 800 km/h). When the alarm sounds it switches
to seconds and hundredths. The beacon pulses faster as the timer runs down.
In cockpit view the left instrument shows the countdown above the minimum
speed. The camera moves outside at detonation to keep the blast in view.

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
A bare tube or cylinder may only have fixtures near the start. The Story
archives supply 12,409 distinct lamp positions before culling. The race's
barriers and driving line do not move.

Vulkan and OpenGL share `cx_circuits.glsl` and `cx_venues.glsl`. Panel
spacing follows the local texture coordinates. Phantom Road uses model
coordinates for the cuts so the animation stays under the glass.
A filtered 1024 × 1024 texture supplies sky and terrain detail. The renderer
generates it once and reuses it across views.

Red Canyon (Story chapter 2, course 38) skips the road mirror. A separate
1024 × 1024 map stores surface normals, grit and fractures. The road uses
course coordinates for the aggregate and follows the painted lanes for wear.
Sandstone detail wraps around the cliffs and turns with each falling rock.
Cliffs, shoulders and riverbanks meet across separate draws. Their vertices
stay at the original positions so the seams stay closed on both sides.
Only the detached `IWA` boulder gets a subdivided, cached mesh in
`cx_canyon.cpp`. The original rock bodies still control collisions and
timing. The river and cockpit glass keep their own shading.

The [reflection pass](TWIST_ROAD.md#rendering) reprojects visible lamps,
barriers and scenery using the nearest road tangent, surface normals and
depth. Perforations use the original opacity. A single reflected view
approximates curved sections. Detail fades at steep bends and outside the
capture. Geometry the game culled cannot appear in the mirror. Mute City
has its own distant panorama. The other courses use the scene in each
view and light the cockpit from the driver's actual surroundings.

### Road lighting

The finish in `cx_circuits.glsl` controls both the strength and the spread
of reflected light. Rough panels scatter the light over a wider area and
show less glare at grazing angles. The shader uses the same 21 samples
and mip levels for all finishes. It limits the added light per colour channel
to preserve bright markings. A groove darkens both the surface and its
reflection. Its bevel inherits the finish of the surrounding panel.

| Surface | Where to check it | Expected appearance |
|---|---|---|
| Dry asphalt and rock | Goroh | No road mirror, even beside the river |
| Matte ceramic, graphite and highway aggregate | Sand Ocean, Outer Space, chapter 4 | Broad, faint highlights with visible grit and panel lines |
| Composite and heat-treated steel | Green Plant, Fire Field, chapter 8 | Soft patches of foliage or lava colour |
| Machined or grooved metal | Port Town, Cosmo Terminal, Aeropolis, chapter 5 | Soft reflections interrupted by channels and panel joints |
| Copper and polished steel | Lightning, Mute City, chapters 1 and 7 | Stronger highlights on raised faces, darker recesses and open grating |
| Glaze and glass | Big Blue, Casino Palace, Phantom Road, chapters 3 and 9, recharge panels | More distinct light shapes, with the original transparency and animations |
| Rain | Chapter 6 | Sharper reflections in the water film, softer patches over rough aggregate |

The two highways use different finishes. Only chapter 6 varies the water
film with the asphalt texture coordinates. In the Serial Gaps tunnel,
the reflected direction and the viewing angle for the Fresnel effect both
use the flat floor normal, even at the join with the curved walls.

## Verification

The road lighting comparison used four matching 16∶9 captures per camera
in the opening section of every course, with Enhanced circuits enabled
before and after the change. All 32,875 recorded chase states and 32,875
cockpit states matched. The capture build skipped rendering the menus.
The `render_gx_scene` and `render_gx_scene_gl` tests compare the light at
the centre and just outside a reflected lamp against an unlit patch at
the same distance. This checks both the strength and width of the highlight.

The packaged macOS build averaged 59.94 fps during a 450-frame cockpit
sample in chapter 6 on an M2 Max at 1920 × 1080 with Vulkan, VSync,
2× internal scale, 4× MSAA, FXAA and very high shadows. The 99th percentile
was 17.02 ms and the longest interval was 17.17 ms. This measurement
excludes loading, shader compilation and the countdown.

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

### Story checks

The nine Normal missions were run in both chase and cockpit views at
21∶9. With identical inputs, 10,237 recorded states per view matched
across original and enhanced scenery, including the opening demo.
`app_story_cockpit` switches views twice in Chapter 6, triggers the bomb
and checks that the camera releases and the chapter selector returns.
The Vulkan and OpenGL cockpit tests also check the Chapter 5 route
indicator and the Chapter 6 speed warning.

For the Red Canyon update, moving a test lamp left the asphalt and rock
samples unchanged on both renderers. The `canyon_join` scene checks for
exposed background pixels along the entire join between a four-texgen
wall and a separately drawn road. In a separate 16∶9 capture run, all
1,823 recorded states per camera matched the previous build. All five
chase-view frames captured with Enhanced circuits off were byte-identical.
The packaged update averaged 59.94 fps during a 600-frame cockpit sample
at 1920 × 1080 on the M2 Max with Vulkan, VSync, 2× internal scale, 4× MSAA,
FXAA and very high shadows. The 99th percentile was 17.00 ms and the longest
interval was 17.20 ms. The sample covers the opening 10 seconds after the
camera change and excludes loading and shader compilation.

On an Apple M2 Max, a private Vulkan test build skipped drawing the menus
and rendered every frame from before the start. With 2× internal scale,
4× MSAA, FXAA and very high shadows, it measured 600 frames per mission
per view in virtual time without screenshots. The 99th percentile was
8.80 ms in cockpit and 13.28 ms in chase. Five of 10,800 frames exceeded
16.68 ms, with a maximum of 22.10 ms. These are rendering costs for the
opening sections.

The packaged app also ran the following 600-frame samples in real time
with VSync at 2520 × 1080 on the same Mac. Each averaged 59.94 fps with
no intervals over 1.5 retraces during the sample.

| Chapter | Camera | 99th percentile | Longest interval |
|---|---|---:|---:|
| 6 · Black Shadow's Trap | Cockpit | 17.02 ms | 17.52 ms |
| 7 · The F-ZERO Grand Prix | Cockpit | 17.09 ms | 17.41 ms |
| 9 · Enter the Creators | Chase | 17.76 ms | 18.07 ms |

These intervals exclude startup, loading, movies and the countdown.
The samples cover Normal difficulty and do not measure complete missions.

## Timing the Mac app

Run the [circuit benchmark](../tools/render/circuit_benchmark.py) against
an extracted game folder. This example selects Intersection and Ordeal.
Omit `--courses` to test all 26 courses in cup order. The second command
tests all nine Story missions. Add chapter numbers after `--story` to
select specific missions or add `--chase` for the external camera.

```sh
python3 tools/render/circuit_benchmark.py \
  build/release/ProjectZero/ProjectZero.app/Contents/MacOS/ProjectZero \
  "$FZGX_DATA" build/circuit-benchmark --courses 10 27 --frames 1200
python3 tools/render/circuit_benchmark.py \
  build/release/ProjectZero/ProjectZero.app/Contents/MacOS/ProjectZero \
  "$FZGX_DATA" build/story-benchmark --story
```

Each course gets a fresh test save under the output directory. Choose a new
output directory for the next run. The script starts the normal executable
in a hidden 2520 × 1080 window with VSync and the fixed 60 setting. It
selects the enhanced Blue Falcon cockpit, 21∶9, 2× internal scale, 4× MSAA,
FXAA and very high shadows. It runs in real time with audio output
disabled. Allow time for the startup sequence and menus on each course.
Story runs skip the movie and measure 600 frames by default after the
camera change. The pilot holds the accelerator through the first gates
of Chapter 5. Longer runs may reach a wall or a mission failure.

The summary counts intervals longer than 1.5 game retraces, following the
game's frame pacer. The native cadence is 60,000/1,001 Hz. The presentation
log measures the game's calls to present. The display's scanout timing is
outside that measurement. For individual frame costs and readback stalls,
inspect `perf.csv` alongside `perf.presents.csv` in the course directory.
