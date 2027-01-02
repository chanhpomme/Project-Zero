# Machines

The machines of a race: their records, display models, controls, where each one is on the course, the ranking, and the
parts drawn with them (jet flames, the markers over other machines). Their physics (contact with the course, drive,
walls, collisions between machines) is in [collision](collision.md); the computer drivers that steer the computer
machines are in [drivers](drivers.md); their effects (sparks, boost flames, smoke) in [effects](effects.md); the pilots
sitting in them in [pilots](pilots.md).

## What it does

`main/car.c` holds the display models of the machines (loading, colours, levels of detail, drawing body and parts), the
race's machines (`cars_create`, the per-machine events), the start grid, placing a machine on the track, where each
machine is on the course (`car_course_update`), the ranking (`car_rank_update`), the getters other modules use
(`car_get_*`), the machine views of the menus (`car_view_*`) and the story mode's extra models.

## Main structures

- `Car` (main/car.h): one machine of the race (car.c's array `s_cars`): flags (`flags`, `flags2`, `flags3`), its index
  and controller port (`player`), position, momentum, orientation and the drawn transform (`body_mtx`), speed, energy,
  the camera that follows it (`camera_index`), its four contact points (`CarContactPoint`) and four wall corners
  (`CarWallCorner`), its track queries, and pointers to its course record (`course`) and, for a computer machine, its
  driving state (`cpu`).
- `CarCourse`: where a machine is on the course - its track node, the lap distance, the start / goal line crossings
  and laps, the lap and race times (`CarTime`) and the last safe position, kept up to date by `car_course_update`;
  also its rank, which the ranking (`car_rank_update`) sets.
- `CarCpu`: the driving state of a computer-driven machine, filled by enemy_ctrl.c or by the scripted drivers
  ([drivers](drivers.md)).
- `CarModelParams`: what to load for a machine (machine id, model slots `gma_mask`, colours `color_mask`, custom parts);
  `SelMachineModel` (main/archive.h) is the loaded display model.
- `CarView`: a view rendered into a texture (`car_view_render`), for example the machine views of the menus.
- `CarRaceInfo` (`g_car_race_info`): race information the winning and interview modules read.

## Entry points and the flow of a race

1. game.c's `game_create_cars` calls `cars_create`: the machines' records and parameters (`coli_car_init`), the
   controller port of each player's machine, a "CarCalc" event per machine, and for the computer machines their driving
   state and the "EnemyControlMain" event.
2. `car_models_create` loads the machines' display models (`car_models_load_race`), creates the burners and the kind-1
   effect of each machine, its shadow, and the emblem views of the modes that show emblems, and adds the events
   "CarShadowCalc", "CarShadowPreRend" and, per model, "CarDisp". `car_events_init` adds "CarUpdate". game.c calls both
   in `game_setup_racers` for the title's race and a Grand Prix race, and in `game_course_view_exit` (the end of the
   race state "course_view") for the races that are not Grand Prix races; the winning module calls them for its own
   race.
3. "CarCalc" (`car_calc_event`): the machine's controls (a player's from its controller, a computer machine's through
   `enemy_car_apply_input`, none with `CAR_FLAG_NO_INPUT`), the side and spin attack requests, the machine hook
   (`car_set_hook`; game.c installs `game_car_hook`), then the physics (`coli_car_update`).
4. "CarUpdate" (`car_update_event`): the collisions between the machines, the walls, then `car_course_update` for every
   machine (track node, off-course and wrong-way tests, lap distance, line crossings, lap times, last safe position),
   the goal check, and - unless the race set-up has `GAME_SETTINGS_FLAG_NO_CARS` - the ranking (`car_rank_update`,
   after `car_rank_init` the first time) and the positions of the players' machines and of the best-ranked other
   machine in `GameSettings.car_pos`; finally the update function passed to `car_events_init` (game.c:
   `game_car_update`).
5. In a race of game.c the events "CarCalc", "CarUpdate" and "Burner" are on the race's event list, which `game_draw`
   does not run while the race is paused or over; the winning module runs its own race with its own event lists.
6. "CarDisp" (`car_disp_event`): the ambient light (darker in dark areas of the course), the machine with its model slot
   and alpha, its pilot (driver.c), the crash model of a destroyed machine, and its shadow (shadowmap.c).
7. Levels of detail: `car_models_measure_lod` measures the draw time of every loaded model slot when game.c sets the
   machines' models up; game.c's "SetAllCarLOD" event (`car_models_budget_lod`) picks each machine's slot and, while
   the sum of the measured times is above a budget (or emblem views are shown), hides small machines or steps machines
   down to other loaded slots.
8. Placing: game.c's `game_start_race` puts the machines on the start grid (`car_grid_place_all_still`, or with a
   rolling start `car_grid_place_all_speed`); during the respawn of a machine that left the course stcoli.c finds its
   place on the middle of the track with `car_place_on_track_center` ([collision](collision.md)).

## Enhanced exteriors

The [local machine build guide](../MACHINES.md) covers CX02 packs, paint variants, movable parts and
the procedure for fitting engine outlets. The 40 models share the Blue Falcon material path. Each
packs its own rest translations in slot 0 order. Near racers and menu views use the original pose
functions in that order. The two distant race slots keep the original geometry and burner sprites.

The [exterior recipes](../MACHINES.md#fit-armor-and-artwork) preserve the original paintwork,
small vents and grilles. They specify the panel joints and turbine style for each model.
Raised covers and extra markings are optional during conversion. The same rigid joint carries
the hull and fittings. The offline build bakes their contact shadows together. The game loads
reduced maps at startup and keeps them resident during races.

Garage models use the same material path for 25 bodies, 25 cockpit modules and 25 boosters.
The CX02 ID is 41 plus the part number. In races, `car_port_uses_cx` checks all three records
together. The original FMI attachments position the cockpit and booster relative to the body.
The booster transform also positions the exhaust. Each nozzle stores its own direction for
splayed clusters. Both draw paths read the same saved paint through `machine_color_resolve`.

## Burners and markers

- `main/burner.c`: the jet flames at the back of the machines. `car_models_create` creates one `Burner` per burner
  record of the machine's .fmi data (`burner_create_car`; ghost.c uses it for the ghosts' machines too). game.c adds
  the events "Burner" (`burner_update_all`) and "BurnerDisp" (`burner_draw_all`) with the models: the flames follow
  their machine, glow up while it boosts or flashes, and are drawn through the ordering table.
  The F-ZERO CX page groups changes by what players see. Use GX as the reference for size, motion, timing and
  colour. Compare the same camera and race frames with each effect switched on and off.
  The 2026 Blue Falcon can use GX or CX exhaust independently for acceleration and boost. With CX exhaust,
  each burner draws two depth-tested plasma jets after the road shadows.
  A shared white halo over each pair brightens toward the chase camera and fades from side views.
  During boost the halos widen to a green-white glow and the original moving particles form a broad wake around
  the jets. The four core lights and exhaust share the same burner power, flash, boost and simulation frame.
  Trail history and random draws continue between boosts so other effects keep their timing.
- `main/car_marker.c`: the markers of the race screens, added by game.c outside the title and replay modes (events
  "Check" and "CheckDisp"): an arrow at the bottom of a screen pointing at the nearest machine behind (the "chaser"),
  plates over the other players' machines and - when ranks are shown (in the story mode only with
  `g_race_mode.show_ranks`) - over the first three, and the ghosts' names. The winning module draws plates with
  `car_marker_draw_plate`.

## F-ZERO CX cockpit

Enable **F-ZERO CX → Camera → Cockpit view** in the launcher or in-game menu. In a solo race press D-pad Up
once beyond GX's first-person view. Down returns to that view. With the default starting camera, two taps of
Up enter the cockpit. The usual camera assignments still apply if the player remapped them.

The cockpit uses GX's first-person seat, hill tracking and speed-dependent field of view.
The interior has a separate lens that places the dashboard in the lower third of the picture.
Switching between the two first-person views preserves the position of the road.

Every machine shares the AX steering wheel, hub, lights and two paddles from `cockpit.cx`.
The [shells](../MACHINES.md#cockpit-shells) in `fzero-cx/cockpits` supply the fixed dashboard,
side rails, frame and glass. Each follows the selected machine and its paint. Garage builds
use the fitted cockpit part and its saved colour. The three displays stay at the same mounting
points for legibility. The exterior model choice stays independent.

Blue Falcon uses the original shell in `cockpit.cx`, with tapered rails about 81 cm apart and a
shallow arched windscreen. It also serves as the fallback for a missing shell.
Without `cockpit.cx`, the camera cycle stays unchanged. Split screen, cinematic cameras and replays keep
the original views. The cockpit selection lasts through rescues and retries within the race.

All nine Story missions support this camera. The windscreen keeps mission prompts, targets
and the final ghost marker. The left display shows the chapter when there is no position.
Chapter 5 marks progress through the escape tube in tenths on the right display.
In Chapter 6 the left display shows the minimum speed for the current difficulty.
The segments beside the speedometer show the remaining margin up to 300 km/h above
the minimum. They turn amber near the threshold and red at or below it.

**F-ZERO CX → Camera → Boost effects** controls the boost pulse and speed streaks.
Each successful Y boost or dash plate sends a pulse from the wheel to the dashboard.
The trails radiate from the centre of the road view. GX's normal boost zoom applies with
either setting, while the instrument field of view stays fixed.

- `main/camera.c` keeps a separate selection bit on the existing seat camera. GX sees its regular zoom
  index for effects, audio and memory card data. Camera transitions signal a cut to frame interpolation.
- `main/enemy_ctrl.c` reads the driver's controls and race data and traces the loaded course checkpoints.
  The dashboard replaces the regular race HUD and portrait. Countdown, wrong-way and finish notices still
  use the game's message system.
- The [cockpit GLB](../BUILDING.md#optional-f-zero-cx-model) has five draw batches. The renderer
  depth-tests the windscreen behind the instruments, keeping the readouts clear. The dashboard
  is fixed to the machine. The pilot leans up to 32 mm into turns and moves up to 14 mm
  against the seat on acceleration or 10 mm forward under braking. Narrow displays limit
  this travel to keep the readouts in view. The camera applies this motion only to the
  interior. The AX wheel rotates up to 21 degrees around the steering shaft.
  Push the stick forward to move the wheel down and toward the dash. Pull back to bring it
  toward the driver. Pitch moves the wheel up to 20 mm fore and aft and tilts it up to 9 degrees.
  Both axes ease back to centre at the simulation rate. The machine receives the original input.
  Each yellow paddle travels up to 17 degrees around its own pin on the rotating wheel. Travel
  follows the machine's left and right strafe commands. Squeezing both triggers pulls both paddles.
- The driver's spin attack uses GX's first-person trail. The cockpit projects the low part of
  the arc just above the dashboard so it remains visible through the windscreen.
- On every course the cockpit responds to the venue lights, the machine's orientation and
  the surrounding scene. The renderer samples the view before drawing the cockpit so the
  dashboard cannot light itself through the next frame. The shader estimates directional
  light from the visible sky, scenery and track, dims the venue lighting in dark zones and
  filters reflections according to the surface finish. Lights outside the view generally
  drop out. The [enhanced Mute City circuits](../TWIST_ROAD.md) also track nearby rail
  strips and lamps as they pass out of view.
- Each side of the windscreen reflects the lit panel and live instruments. The renderer mirrors
  them across the glass before applying the pilot's head movement. Filtering softens small text
  and the reflection fades out toward the centre of the driving view.
- In Practice the left screen keeps three clocks visible, including at the finish line.
  TIME counts the entire run, LAP TIME counts the current lap and BEST TIME shows the fastest
  completed lap of this run. It reads `--:--.---` until the first lap is complete. The header
  shows the lap and, when racing rivals, position. In other races the completed lap and gap
  briefly replace the running times at the finish line.
- The centre screen shows speed. The right screen traces
  course checkpoints and shows rival positions in white and the driver's direction in yellow.
- The fixed bar above the left screen shows remaining energy, with marks at 25%, 50% and 75%.
  Its bright edge moves right as the machine recharges. The bar and the seven lamps to the left
  of the hub stay rainbow once boost unlocks, including while coasting or cooling down.
  Before that, they are red except during a boost from a dash plate.
  Both blue boost buttons light up when boost is available or
  in use. The right arc illuminates from bottom to top in 200 km/h increments up to 1,400 km/h.

The `app_cockpit_view` scenario exercises the live option and camera transitions on Split Oval when the
CX model is packaged. It uses a separate test save. With the cockpit model available,
`render_cockpit` and `render_cockpit_gl` check the Practice readouts and the response to
changing illumination on Vulkan and OpenGL.

## Steering wheels (main.dol)

`dol/steering.c` and `dol/steer_force.c` are the steering wheel library: wheel channels that are read and calibrated,
and force feedback effects (constant, ramp, periodic waves, spring and damper). Its users: dol/main.c starts it
(`steer_init`) and reads it (`steer_read`); main/_prolog.c opens and reads the wheels (`pad_read`, `pad_poll_buttons`);
main/ranking.c creates, starts, stops and destroys its force effects; main/reset.c shuts it down. Natively no wheel
is ever connected, so `steer_open` fails and `steer_read` reports every port as empty
([INPUT_AND_SAVES](../INPUT_AND_SAVES.md) "PAD and SI").

## The port's differences

- A machine's .fmi data is converted into the native `MachineFmi` (`fmi_file_read`) instead of being read as bytes
  ([files](files.md)).
- The measured model draw times are stored as 0 unless a development switch asks for the measured ones, so the levels of
  detail, and the race with them, do not differ from PC to PC ([TESTING](../TESTING.md)).
- Ultrawide pictures draw race machines that are outside the game's view but inside the widened picture
  ([WIDESCREEN](../WIDESCREEN.md)).
- The machines, their shadows, their body's texture scroll, the burners and the markers are tagged for the frame
  interpolation of unlocked frame rates ([FRAMERATE](../FRAMERATE.md) "Tags (0.2.0)").
- When every burner slot is in use, a new burner is not created (the original copies it to address 0); a few values the
  original leaves unset get a defined value.

See also [program start](program.md) (event lists), [ARCHITECTURE](../ARCHITECTURE.md) (execution model) and
[RENDERER](../RENDERER.md) (the shadow pass).
