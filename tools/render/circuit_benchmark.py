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


def practice(course, frames):
    """Choose Practice, cup and circuit. Measure after the race-start and camera switches."""
    def tap(frame, button="A"):
        return f"{frame} {button}\n{frame + 10}\n"

    cup = next(i for i, row in enumerate(CUPS) if course in row)
    track = CUPS[cup].index(course)
    script = tap(700) + tap(1000) + tap(1040, "LEFT") + tap(1080) + tap(1150, "LEFT") + tap(1190) + tap(1440)
    script += "2050 !wide-screen\n" + tap(2100, "START")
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


def benchmark(args, course):
    d = args.output.resolve() / str(course)
    save = d / "save"
    save.mkdir(parents=True, exist_ok=False)
    (save / "settings.ini").write_text(SETTINGS)
    (d / "input.txt").write_text(practice(course, args.frames))
    env = dict(os.environ, FZGX_LAUNCHER_TEST="start:4", FZGX_TEST_VIRTUAL_PAD="none", SDL_S2UDP_DISABLE="1")
    cmd = [args.exe.resolve(), "--data", args.data.resolve(), "--save", save, "--renderer", "vulkan",
           "--frame-rate", "fixed60", "--watchdog", "120", "--null-audio", "--input", d / "input.txt",
           "--frames", str(4800 + args.frames), "--perf-csv", d / "perf.csv"]
    with (d / "game.log").open("w") as log:
        subprocess.run(cmd, env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    log = (d / "game.log").read_text(errors="replace")
    name = re.search(rf'start: Practice .*?course {course} "([^"]+)"', log)
    start = re.search(r"\[frame (\d+)\] script: race ", log)
    markers = ("CX cockpit entered", "car start:", "car finish:", "script: end", "graphics API: Vulkan",
               "window: 2520x1080", "vsync (FIFO)", "internal_scale=2", "MSAA 4x", "blue_falcon_2026=1",
               "twist_road=1", "post_smoothing=fxaa", "shadow_quality=very_high", "aspect_ratio=21:9")
    if not name or not start or not all(m in log for m in markers):
        raise SystemExit(f"Could not verify the run in {d / 'game.log'}")
    first = int(start[1]) + 4200 - 4094
    with (d / "perf.presents.csv").open() as f:
        intervals = sorted(float(r["interval_ms"]) for r in csv.DictReader(f)
                           if first <= int(r["frame"]) < first + args.frames)
    if len(intervals) != args.frames:
        raise SystemExit(f"Incomplete presentation log in {d}")
    p99 = intervals[math.ceil(0.99 * len(intervals)) - 1]
    late = sum(t > 1.5 * 1001 / 60 for t in intervals)
    print(f"{course:2d} {name[1]:18} {1000 / statistics.mean(intervals):5.2f} fps   "
          f"p99 {p99:5.2f} ms   max {max(intervals):6.2f} ms   {late}/{len(intervals)} over 1.5 retraces", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path, help="path to the executable inside the app or build directory")
    parser.add_argument("data", type=Path, help="extracted game data")
    parser.add_argument("output", type=Path, help="fresh folder for logs and test saves")
    parser.add_argument("--courses", type=int, nargs="+", choices=COURSES, default=COURSES)
    parser.add_argument("--frames", type=int, default=1200, help="game frames to measure per course")
    args = parser.parse_args()
    if args.frames < 1:
        parser.error("--frames must be positive")
    for course in args.courses:
        benchmark(args, course)


if __name__ == "__main__":
    main()
