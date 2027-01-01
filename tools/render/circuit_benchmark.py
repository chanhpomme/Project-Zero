#!/usr/bin/env python3
"""Measure the shipped game's enhanced cockpit with isolated saves, real presentation and no screenshot stalls."""
import argparse
import csv
import math
import os
from pathlib import Path
import re
import statistics
import subprocess

CUPS = ((1, 16, 26, 8, 5), (14, 7, 11, 13, 3), (15, 10, 29, 9, 27),
        (24, 25, 17, 21, 28), (31, 32, 33, 34, 35, 36))
COURSES = [course for cup in CUPS for course in cup]
SETTINGS = """[general]
version = 3
[launcher]
show_at_start = 1
[fzero_cx]
blue_falcon_2026 = 1
energy_recharge = combined
cockpit_view = 1
cockpit_boost = 1
twist_road = 1
[graphics]
backend = vulkan
window_mode = windowed
window_width = 2520
window_height = 1080
internal_scale = 2
vsync = 1
edge_smoothing = msaa4
post_smoothing = fxaa
shadow_quality = very_high
aspect_ratio = 21:9
frame_rate = fixed60
"""


def tap(frame, button="A"):
    return f"{frame} {button}\n{frame + 10}\n"


def boot():
    script = tap(700) + tap(1000) + tap(1040, "LEFT") + tap(1080) + tap(1150, "LEFT") + tap(1190) + tap(1440)
    return script + "2050 !wide-screen\n" + tap(2100, "START")


def practice(course, frames):
    """Choose Practice, cup and circuit. Measure after the race-start and camera switches."""
    cup = next(i for i, row in enumerate(CUPS) if course in row)
    track = CUPS[cup].index(course)
    script = boot()
    if cup >= 3:
        script += "2300 !unlock-all\n"
    script += tap(2400, "DOWN") + tap(2450)
    script += "".join(tap(2500 + i * 25, "RIGHT") for i in range(cup)) + tap(2600)
    script += "".join(tap(2660 + i * 26, "RIGHT") for i in range(track))
    script += "".join(tap(n) for n in (2800, 2950, 3100, 3250, 3400))
    script += """3700 A
4094 !wait-race
4105 A
4110 A UP
4114 A
4140 A UP
4144 A
4170 P2:X !debug-keys
4171 A !debug-keys-off
4200 !car=start
"""
    # Real-time operating system scheduling may move the wait-race anchor.
    return script + f"{4200 + frames} !car=finish\n{4201 + frames} !end\n"


def story(chapter, frames, chase):
    """Play a Normal mission on a fresh save. Anchor inputs to the movie, briefing and race transitions."""
    script = boot() + "2300" + "".join(f" !story-unlock=0-{i}" for i in range(1, chapter + 1)) + "\n"
    script += tap(2400, "DOWN") + tap(2450, "RIGHT") + tap(2500)
    script += "".join(tap(2900 + i * 40, "RIGHT") for i in range(chapter))
    select = 2960 + 40 * chapter
    script += tap(select) + f"{select + 34} !wait-scene=SMD_MOVIE_MPEG\n" + tap(select + 94, "START")
    script += f"{select + 104} !wait-scene=SMD_STORY_MISSION\n" + tap(select + 604) + tap(select + 1304)
    go = select + (2229 if chapter == 4 else 2179)
    script += f"{select + 2004} A\n{go} !wait-race\n{go + 4} A\n"
    if not chase:
        for offset in (11, 46):
            script += f"{go + offset} A UP\n{go + offset + 4} A\n"
    # Switch cameras before handing off steering. The escape tube has no
    # AI racing line, so hold the accelerator through its opening gates.
    drive = " !autopilot" if chapter not in (1, 5) else ""
    if chapter in (1, 4, 7, 8, 9):
        drive += " !pilot"
    first = go + 106
    script += f"{go + 76} A{drive}\n{first} A !car=start\n"
    return script + f"{first + frames} A !car=finish\n{first + frames + 1} !end\n"


def benchmark(args, course):
    d = args.output.resolve() / str(course)
    save = d / "save"
    save.mkdir(parents=True, exist_ok=False)
    (save / "settings.ini").write_text(SETTINGS)
    chapter = course - 36 if course > 36 else 0
    script = story(chapter, args.frames, args.chase) if chapter else practice(course, args.frames)
    (d / "input.txt").write_text(script)
    env = dict(os.environ, FZGX_LAUNCHER_TEST="start:4", FZGX_TEST_VIRTUAL_PAD="none", SDL_S2UDP_DISABLE="1")
    cmd = [args.exe.resolve(), "--data", args.data.resolve(), "--save", save, "--renderer", "vulkan",
           "--frame-rate", "fixed60", "--watchdog", "120", "--null-audio", "--input", d / "input.txt",
           "--frames", str((6500 if chapter else 4800) + args.frames), "--perf-csv", d / "perf.csv"]
    with (d / "game.log").open("w") as log:
        subprocess.run(cmd, env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    log = (d / "game.log").read_text(errors="replace")
    mode = "Story" if chapter else "Practice"
    name = re.search(rf'start: {mode} .*?course {course} "([^"]+)"', log)
    start = re.search(r"\[frame (\d+)\] script: race ", log)
    markers = ("car start:", "car finish:", "script: end", "graphics API: Vulkan",
               "window: 2520x1080", "vsync (FIFO)", "internal_scale=2", "MSAA 4x", "blue_falcon_2026=1",
               "twist_road=1", "post_smoothing=fxaa", "shadow_quality=very_high", "aspect_ratio=21:9")
    if not name or not start or not all(m in log for m in markers) or ("CX cockpit entered" in log) == args.chase:
        raise SystemExit(f"Could not verify the run in {d / 'game.log'}")
    if chapter and re.search(r"race: state SMD_GAME_(?:FAIL_RESULT|RACE_RESULT)|CX cockpit exited", log):
        raise SystemExit(f"Mission or camera ended during measurement in {d}. Try a shorter --frames interval.")
    first = int(start[1]) + 106
    with (d / "perf.presents.csv").open() as f:
        intervals = sorted(float(r["interval_ms"]) for r in csv.DictReader(f)
                           if first <= int(r["frame"]) < first + args.frames)
    if len(intervals) != args.frames:
        raise SystemExit(f"Incomplete presentation log in {d}")
    p99 = intervals[math.ceil(0.99 * len(intervals)) - 1]
    late = sum(t > 1.5 * 1001 / 60 for t in intervals)
    label = f"Chapter {chapter}" if chapter else name[1]
    print(f"{course:2d} {label:18} {1000 / statistics.mean(intervals):5.2f} fps   "
          f"p99 {p99:5.2f} ms   max {max(intervals):6.2f} ms   {late}/{len(intervals)} over 1.5 retraces", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path, help="path to the executable inside the app or build directory")
    parser.add_argument("data", type=Path, help="extracted game data")
    parser.add_argument("output", type=Path, help="fresh folder for logs and test saves")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--courses", type=int, nargs="+", choices=COURSES, default=COURSES)
    group.add_argument("--story", type=int, nargs="*", choices=range(1, 10), help="Story chapters (default all nine)")
    parser.add_argument("--chase", action="store_true", help="use the chase camera in Story Mode")
    parser.add_argument("--frames", type=int, help="game frames per course (1200 in Practice, 600 in Story)")
    args = parser.parse_args()
    if args.story is not None:
        args.courses = [36 + n for n in args.story or range(1, 10)]
    elif args.chase:
        parser.error("--chase requires --story")
    if args.frames is None:
        args.frames = 600 if args.story is not None else 1200
    if args.frames < 1:
        parser.error("--frames must be positive")
    for course in args.courses:
        benchmark(args, course)


if __name__ == "__main__":
    main()
