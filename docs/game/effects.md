# Effects

The particles of the race: sparks, boost flames and arcs, smoke, explosions, debris, the boost heat haze, the course
effects of some venues, and the effects the backgrounds spawn. The machines that cause most of them are in
[machines](machines.md); the screen-wide effects (fog, flashes, the course map) are in [courses](courses.md) and
[cameras](cameras.md).

## What it does

`main/effect.c` keeps two pools of `Effect` records (`EFFECT_NUM` and `EFFECT_B_NUM`) from `effect_init` to
`effect_free`. An effect is spawned by copying a filled-in template into a free record; its kind
(`EFFECT_KIND_*`, `EFFECT_KIND_NUM` kinds) selects four functions from the kind tables: init when it is spawned,
update at each run of `effect_update` (see below), draw once per screen, and free when its life runs out or it is
killed. Kind 0 and the kinds from 40 on do nothing.

`main/effect_car.c` holds the effects of the machines: one kind-1 effect per machine whose update follows the
machine and spawns its particles, four kind-4 collision effects per machine, and the spawners for collisions,
attacks, damage, explosions and the course-specific effects.

The F-ZERO CX **Energy recharge** setting can keep the original GX effect, send a sweep of orange light along
the hull, draw sharper rings or combine the sweep and rings.
Each machine starts its own 36-frame cycle when it enters the pit and fades over 20 frames after leaving.
The machine shader follows the local Z axis and picks out surfaces at grazing angles. The repair glow (kind 14)
adds soft light along the same path. The original flares (kind 17) keep their orbit and random draws in all
modes. In **Sweep + rings**, the rings use 72% brightness and the moving lights use 45% of their usual gain.
The sweep supplies the glow so there is no second wash of light over the hull. Changes apply when play resumes.

For a before-and-after comparison, keep the same machine and camera and replay the same inputs on a purple strip.
Match the first and last `CAR_FLAG3_PIT` frames, check that energy rises identically and include the fade after
the machine leaves. Compare the size, colour and motion against GX at normal speed before reviewing slow motion.

## Machine destruction

With **Enhanced circuits** enabled, `effect_car_explode` records the position,
motion and orientation of the machine. The kind-1 update advances one clock
per destroyed machine. The renderer uses the same clock and seed in every
view, including split screen. The original effect pools still handle sound,
camera shake and debris collisions. The new draw replaces the fire, large
smoke puffs and yellow line sparks with a flash, expanding fire and smoke,
trailing sparks and tumbling fragments.

The light at the base of the fire follows the local road plane only within
2.5 metres of the ground. In Chapter 6 the renderer also projects the hot
parts of the fire onto that plane to approximate a reflection on wet asphalt.
The mission triggers destruction when timer 2 reaches 60. The bomb and
cockpit displays subtract that last second, which belongs to the aftermath.

## Main structures

- `Effect` (main/effect.h): one particle - whether it is active or dying, its kind, flags (`EFFECT_FLAG_*`), life in
  frames, position (`pos`) and the previous frame's position (`prev_pos`), velocity, scale, the screens it is shown
  on (`screen_mask`), the machine it belongs to (`car_index`), and a model or work block (`model_or_work`,
  `owner_or_work`); many fields are unions whose meaning depends on the kind.
- `EffectKindFuncs` and the kind tables (`s_effect_init_funcs`, `s_effect_update_funcs`, ...): the four functions of
  each kind; `g_effect_kind_names` names the kinds.
- Some effects draw models of the effect model archive (`g_efcmdl_gma`, loaded by game.c's `game_load_efcmdl`), for
  example the glows, the flares, the heat haze, the missiles, the bombs and the UFO.

## Entry points and the per-frame flow

1. game.c's `game_setup_racers` calls `effect_init` and, unless the race runs behind the title module's card screen
   (`GAME_SETTINGS_FLAG_TITLE_CARD`), adds the events "Effect" (`effect_update`) and "EffectDisp" (`effect_draw`),
   plus "EffectDispBefore" and "EffectDispAfter" for the two passes of the heat haze. The winning scene calls
   `effect_init` for its own race too.
2. `effect_update` does nothing while the race is in its state "race_start" (`SMD_GAME_RACE_START`, the start
   grid and countdown). Otherwise it counts down every effect's life, frees the ones whose life ran out or that are
   dying, and calls the update function of the others (after keeping their previous position).
3. `effect_draw` draws the effects of the current screen (each view of a split screen draws its own).
4. Spawning: `effect_spawn` (first pool), `effect_spawn_car` (machine effects) and `effect_spawn_car_b` (second pool).
   Nothing is spawned while the race runs behind the title module's card screen, and nothing through `effect_spawn_car`
   / `effect_spawn_car_b` while game.c forbids them (`game_set_effects_enabled`, `GAME_SETTINGS_FLAG_NO_EFFECTS`; the
   game-over state and the attract demo).
5. `effect_reset` ends the effects, except the machine effects (kinds 1 and 4); game.c calls it in
   `game_reset_race` (the race's start or restart), in the inits of the race states "course_intro" and "customize",
   and in the game-over state. `effect_kill_kind` frees every effect of one kind at once.

The machine effects: car.c spawns the kind-1 effect of each machine when the race's machine models are loaded.
`effect_car_init` then spawns the machine's four kind-4 collision effects (one per wall corner), and
`effect_car_update` follows the machine and spawns its effects by its state - the low-energy warning and smoke,
boost flames and arcs, scrape and landing sparks, the course effects of Green Plant (leaves) and Big Blue (water
spray and mist), attack blurs, the recovery UFO, explosions and wrecks. Machines far from every camera or drawn
small get fewer effects. car.c calls `effect_car_collide` (two machines touch) and stcoli.c calls
`effect_car_bomb_hit` (a bomb hits a machine).

Some backgrounds spawn effects of their own through the same functions (bg_aur.c, bg_lig.c), and the burners do too
(burner.c).

## The heat haze (kind 25)

A boost start can spawn a heat-haze ring (`effect_car_boost_warp`). It is drawn in two passes around the other
effects: `effect_hboard_plane_pre_draw` draws its mask, `effect_hboard_plane_draw` copies the viewport at half size
and draws it warped through the mask. A second such effect updated in the same frame is ended (it dies at the
next update).

## Random numbers

The effects have their own random number generator (`effect_rand`, the ANSI one) with a seed of their own; some
effects also draw from the game's main seed.

## The port's differences

- The draws of the effects are tagged for the frame interpolation of unlocked frame rates (`effect_port_interp_begin`,
  [FRAMERATE](../FRAMERATE.md) "Tags (0.2.0)").
- The heat haze's screen copy gets a buffer of its own; on the console it is written over the start-up logo image's
  memory, and natively copy destinations are renderer handles ([RENDERER](../RENDERER.md)).
- Colour components are stored as the console's quantised stores do (clamped to 0..255, then truncated:
  `effect_quantize_u8`), so the colours stay bit-exact ([TESTING](../TESTING.md)).
- `effect_get_rand_seed` / `effect_set_rand_seed` are helpers of the frame-by-frame comparison with the original
  (the effects' seed goes into the state log).
- Kind 23's trail block is one entry larger, because its update writes one entry past the console's allocation.
- A few values the original leaves unset (a count for a NaN speed, an unused vector, a length the original computes
  from an unset local) get a defined value, and one kind returns where the original reads a model pointer from
  address 0.

See also [program start](program.md) (event lists) and [ARCHITECTURE](../ARCHITECTURE.md) (execution model).
