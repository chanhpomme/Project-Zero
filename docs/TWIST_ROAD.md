# Mute City circuits

Use **F-ZERO CX → Courses → Enhanced circuits** to switch the visual upgrade
on or off for [all 26 race circuits and nine Story chapters](CIRCUITS.md). The existing
`[fzero_cx] twist_road` setting controls the group, so saved preferences carry over.
It works independently of the machine, cockpit and energy recharge settings.
The default is off.

| Course | Cup | Features to look for |
|---|---|---|
| Twist Road | Ruby | Recessed steel grating, glass towers, neon rails and 820 amber lamps through the inversion |
| Serial Gaps | Sapphire | 846 fitted lamps, tapering shoulders, copper tunnel panels, recessed cyan strips and reflective tunnel floors |
| Sonic Oval | AX | 600 fitted lamps, perforated decking and curved towers alongside the casino displays, searchlights and roulette wheel |

Mute City uses race archives 1, 3 and 36. Story Chapter 7 shares its
skyline and towers, with a separate start grid and road in archive 43.

## Night lighting and cockpit

For the view in the mockup, select **F-ZERO CX → Camera → Cockpit view**
as well. Start a solo Time Attack in the Blue Falcon, switch to widescreen
and press D-pad Up past first person. D-pad Down returns to the previous
camera. The instruments, map, lap timer and steering still come from the race.

The mockup gets its depth from three layers. A pale, distant city recedes into
blue haze. Rounded towers break the skyline and warmer windows show the size
of each floor. In the foreground, the sharp carbon weave, rubber grips and
brushed trim give the pilot a stable frame of reference while the course rolls.
The red and pink rails lead into the next turn. Broken streaks of reflected
light carry their colours onto the dark metal deck.

The existing GX renderer draws the rails, lamps and city again from a
reflected viewpoint. Each continuous tube casts a band of colour on the
shoulder. The amber lamps, windows and gaps between rail sections break up
the image. Only the light sources themselves can animate independently of
the camera. The disc image, extracted artwork, driving surface and collision
stay unchanged.

## Twist Road lap review

At racing speed the barriers, cyan lane lights, yellow dash plates and
purple energy strips should stand out even when the small details fade.

| Section in the reference lap | Work | What to check in motion |
|---|---|---|
| Grid and launch, 0–2 s | Give the dark grate a recessed interior, beveled edges and fine seams. Keep the start markings and countdown intact. | Check grid alignment at rest and the onset of shimmer under acceleration. |
| Opening towers and banking, 2–9 s | Pick out bays behind the glass, shell joints and scrolling signs. Fit small marker housings below the red barriers. | Look for stable building detail through changes of viewing angle and distance. |
| Dash plate and recharge bend, 9–16 s | Continue the shoulder hardware around the bend and carry surface detail up to the edge of the strip. | Verify that the strip boundary, dash plate arrows and recharge effect stay legible. |
| Underpass and climb, 16–22 s | Carry the material response onto the underside and let highlights move with the grade. | Check dark sections for crushed detail and any gaps where the road changes mesh. |
| Twist and return to the grid, 22–28 s | Keep lamps attached to both sills through the roll. Preserve the horizon, course signs and finish line. | Inspect both sides during inversion and check the transition to lap two. |

Times are approximate for a Blue Falcon Time Attack run with automatic steering.
Use course landmarks when testing with another machine.

## Rendering

* **Road** — `cx_road.glsl` and `cx_twist.glsl` use the course UVs for the
  recessed grate, brushed shoulders, fasteners, neon tubes and glass over
  the recharge cells. Fine detail fades with pixel coverage.
  `cx_twist_geometry.c` fits chamfered marker housings and opaque supports
  to the existing strips. For Serial Gaps and Sonic Oval it matches the steel
  sill to the adjacent red kerb to exclude the narrow skirt and end caps.
  It subdivides long straights and culls the resulting hardware for each view.
* **Reflections** — `cx_reflections.cpp` collects the road, rail and background
  draws for each view, including the translucent glass and tubes. It mirrors
  the eye across the tangent at the closest deck or recharge triangle, renders
  the surroundings to a 1152 × 448 target and stores inverse depth with the
  colour. Frame interpolation rebuilds this view from the interpolated draws.
  The road shader reflects each viewing ray about the local surface normal,
  uses depth to correct for changes of slope and filters the image along
  the brushed metal. Only visible road samples receive the result. The
  recharge glass gets a weaker reflection. Serial Gaps uses the flat span
  between the tunnel walls to set the mirror plane. The original shared
  normals turn up at both edges. Sonic Oval uses its original deck alpha to
  suppress highlights in the openings. Each view and the shadow buffers keep their own render targets.
* **Architecture** — `cx_city_geometry.c` rebuilds the communications tower
  and spires with rounded profiles. `cx_city.glsl` shades the glass, mullions,
  lit interiors and metal cladding while retaining animated signs. Sonic Oval
  uses a separate texture table and a five-layer skyline with extra glare.
  Switching off the course option restores the original mesh headers.
* **Sky and streets** — `cx_sky.glsl` projects a shared view direction across
  the dome and horizon. With the panorama bound, `gx_vertex.cpp` pulls the
  upper ring of the open sky mesh to an apex before recording the draw.
  This covers the top of the sky when banking on Sonic Oval. The street
  grid below the race follows the ground mesh
  during the inversion. Both [environment textures](../src/render/art/README.md)
  ship in `fzero-cx`. If either is absent its layer uses the original GX art.
* **Cockpit lighting** — `cx_twist_geometry.c` intersects each rail strip
  with its luminous centreline. It integrates nearby segments into an upper
  and lower light on each side and tracks the six closest amber lenses.
  Their directions and falloff still update as they pass the camera.
  `cx_reflections.cpp` reuses the deck capture on Twist Road and Sonic Oval
  and estimates light from nearby window bands by their projected area. On
  Serial Gaps it samples the driver's view throughout the lap, since the
  mirrored camera can sit outside the tunnel lining.
  `cx_material.glsl` uses each surface normal and roughness to spread the
  highlights. This approximates the light reaching the cabin without tracing
  shadows from each window. With the upgrade off or on other courses,
  the [cockpit](game/machines.md) combines the venue lights with a separate
  capture of the visible track and surroundings each frame.
* **Windscreen** — All CX cockpit views render the lit console and live
  readouts from two mirrored viewpoints into a shared 1152 × 448 image.
  The glass samples the matching half on each side. The clear centre,
  low reflectance and depth test preserve the sightline and instrument text.
* **Lens** — `cx_lens.glsl` spreads the brightest coloured lights at display
  copy time on frames that drew the deck. It reduces scatter on green text.
  Vulkan and OpenGL share the material and lens code.

The mirror geometry is exact on a plane. One reflected view per camera
approximates curved sections. The reflection fades where the loop bends
too far for a reliable sample. Geometry culled by the game for that view
cannot appear in its reflection. The sky provides distant colour at the
edges of the capture. The pass does not trace secondary reflections or
add dynamic shadows.

## Acceptance checks

1. Use identical input, scale, anti-aliasing, machine and camera on both runs. Compare
   the full lap side by side and inspect original-resolution stills at the landmarks above.
2. Compare the recorded race state frame by frame. Check that the setting leaves
   mission rules unchanged and restores each original course when disabled.
3. Measure frame and GPU times with no other test running. Exclude loading and capture
   stalls. Target 60 Hz within a 16.7 ms frame budget at 2× internal resolution.
4. Run both graphics backends' scene tests, the shader sync test, the settings round trip
   and the launcher script. Check cockpit visibility separately from the chase view.
   The `mirror_left` and `mirror_right` scenes in `test_gx_scene.cpp` move
   the camera across a single lamp, check its projected reflection and
   verify that the old position stays dark and a foreground quad occludes
   the reflection. The halfway replay checks the lamp and its reflection
   at screen centre with both previous positions dark.
   The `oval_solid` and `oval_open` scenes test the same light over opaque
   and transparent texels. The `serial_tunnel` scene checks its position
   on a flat tunnel floor with tilted edge normals.

### Checking Serial Gaps and Sonic Oval

Use solo Practice with the Blue Falcon in Free Run. Select Sapphire Cup
race 5 or AX Cup race 6. The AX test save needs Sonic Oval unlocked. Use
the same settings and driver inputs for both versions. Cycle up twice
after the countdown and let the computer steer. These reference frames
use a race start at frame 4094 and automatic steering from frame 4170.

| Frame | Serial Gaps | Sonic Oval |
|---|---|---|
| 4320 | Check the lamps against the narrowing left shoulder. | Check the welcome sign above the track and its reflection below. |
| 4590 | Inspect the seams as the floor turns up the tunnel. | Look above the right rail for a gap in the aurora at maximum bank. |
| 4680 | Check the ceiling lights, copper panels and blue strip ahead. | Check the searchlights and the gaps between the bars of the deck. |
| 4860 | Check the change of exposure on leaving the tunnel. | Look for the roulette wheel and casino lights through the roll. |

### Reproducing the Twist Road lap

Start with two fresh test saves. Keep their options identical except for
`[fzero_cx] twist_road`. Use the first part of the existing
[Time Attack scenario](../tests/scenarios/time_attack_pause_fall.txt) through
`4194 !wait-race`, then replace the rest with these commands.

```text
4200 !autopilot
7260 !end
```

Run both with `--virtual-time --null-audio --frames 7261 --scale 2 --edge-smoothing msaa4`
and the same `--input` script. Write separate `--state-log` files and compare them with
`python3 tools/test/state_log.py compare off.fzst on.fzst`. For visual review use
`--dump` with `--dump-from 3720 --dump-every 60`. For timing, use `--perf-csv`
without frame dumps and inspect frames 4201 through 7200.

### Matching the cockpit reference

To compare two builds in the same scene, enable Enhanced circuits, the Blue Falcon
2026, cockpit view and combined recharge effects in both test saves. Insert
`2050 !wide-screen` before the title menu and replace the commands after
`4194 !wait-race` with the following input.

```text
4200 A
4210 A UP
4214 A
4240 A UP
4244 A
4260 !autopilot
7260 !end
```

Frame 4560 is the first right-hander at 1,100 km/h and 00:06.083 on the
dashboard. Use `--dump-from 4560 --dump-every 120` to capture it. Both sides
of the comparison use 2× and 4× MSAA. The larger still and silent lap video
use 3× and 4× MSAA. The video starts just after launch, passes through the
inversion and ends on lap two.

### Scene reflection results

The packaged Mac app ran the cockpit scenario above at 2× with 4× MSAA
on the M2 Max using Vulkan through MoltenVK. The two runs used identical
inputs. All 3,428 recorded race states matched. The figures below cover
frames 4201–7200 without capture. Frame times include presentation.

| Metric | Earlier night lighting | Scene reflections |
|---|---:|---:|
| Median frame | 8.33 ms | 8.85 ms |
| 95th percentile frame | 9.33 ms | 13.10 ms |
| Median GPU | 5.84 ms | 8.75 ms |
| 95th percentile GPU | 8.61 ms | 10.43 ms |
| Longest frame | 39.29 ms | 19.92 ms |
| Frames over 16.67 ms | 7 / 3,000 | 12 / 3,000 |

For motion review, compare frames 4250–6180 at 59.94 Hz. In the first
right turn, watch the posts interrupt the bands on the right while the
distant windows stay above their reflections on the left. Near lamps
still cross the frame quickly at 1,100 km/h. The change addresses where
the reflections come from. It does not impose a speed limit on them.

### Earlier night lighting results

The table compares the previous CX cockpit build with the upgraded Mac
app on an Apple M2 Max. Both drove the widescreen scenario above in virtual
time with Vulkan through MoltenVK, 2× internal resolution and 4× MSAA.
The measurements cover frames 4201–7200, with no image capture in that
interval. Frame time includes presentation. This is a solo run on one Mac.

| Metric | Previous CX | Night lighting |
|---|---:|---:|
| Median frame | 8.35 ms | 8.33 ms |
| 95th percentile frame | 9.20 ms | 9.33 ms |
| Median GPU | 5.06 ms | 5.84 ms |
| 95th percentile GPU | 6.34 ms | 8.61 ms |
| Longest frame | 11.17 ms | 39.29 ms |
| Frames over 16.67 ms | 0 / 3,000 | 7 / 3,000 |

All 3,428 race states matched. The Mac worker prepared the additional
pipeline states before the race. No new key was learned during the run.
Seven frames in the measured interval exceeded the 60 Hz budget.

Two separate checks covered the scope of the effect. All seven sampled
Twist Road images with the option off were byte-identical to the previous
build, and all 1,168 race states matched. On Split Oval, 19 of 24 images
were identical. In the remaining five, a total of 29 pixels differed by at
most one level per channel out of 255. All 672 race states matched.

### Earlier course pilot

On an Apple M2 Max with Vulkan through MoltenVK, the initial paired test gave
the following results across 3,000 racing frames per setting. The renderer selected
4× MSAA when asked for 8×. These are local virtual-time measurements, including
presentation. They do not predict frame rates on other machines.

| Metric | Original course | CX course |
|---|---:|---:|
| Median frame | 8.33 ms | 8.35 ms |
| 95th percentile frame | 9.12 ms | 9.13 ms |
| 95th percentile GPU | 6.36 ms | 6.25 ms |
| Frames over 16.7 ms | 0 | 0 |

All 3,428 recorded race states matched. The 820 marker housings across the ten
road sections added one visible batch per racing frame and no extra texture uploads.
The cockpit comparison also matched all 2,048 recorded states. With the upgrade
disabled, all 60 sampled Twist Road images matched the previous build byte for byte.
With it enabled, all 24 sampled Split Oval images still matched the previous build.

## Course archive differences

For later courses, survey their own models, material slots and physical dimensions.
Check the stage and background archives separately. Serial Gaps shares the Twist Road
background but changes the road texture slots, including a section whose road and
guardrail names are interchanged. Sonic Oval changes both archives.
