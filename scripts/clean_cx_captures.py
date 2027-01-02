#!/usr/bin/env python3
"""Preview expired CX frames, state logs, render tests and timing CSVs. Pass --apply to delete them.

Only deletes files under build/cx in this checkout. A run must be idle for 24 hours.
Place a .keep file in a run or experiment directory to preserve its subtree.
"""

import argparse
from collections import Counter
import os
from pathlib import Path
import re
import stat
import subprocess
import time


ROOT = Path(__file__).resolve().parents[1]
FRAME = re.compile(r"frame_[0-9]{6}\.png")
RENDER_DIRS = {"tests", "tests2", "validation", "final-tests", "final", "recheck", "check-vk", "check-gl"}
# Restrict even a recognized suite to generated image names. A manually named
# comparison or reference can sit beside its inputs.
RENDER_IMAGE = re.compile(r"[0-9]{2,3}_([a-z][a-z0-9_]*)\.png")
RENDER_NAMES = set("""
    alpha_test blast_clear blast_dry blast_fire blast_occluded blast_replay blast_smoke blend
    bomb_countdown bomb_countdown_hard bomb_normal bomb_very_hard booster_left booster_right
    cabin_#_# cabin_fallback canyon_join canyon_road canyon_rock ci_mip_swap clear cockpit_load
    cockpit_road_clearance copy_reuse copy_tex copy_twice copy_unused course_dark course_dark_after_left
    course_left course_left_again course_right cull depth display_list edge_alpha_edge edge_off_alpha_edge
    edge_off_triangle edge_on_again_alpha_edge edge_on_again_triangle edge_triangle exhaust_boost
    exhaust_cruise exhaust_idle fin_banked fin_rest float_frac fog indirect indirect_dynamic lighting
    lightning_deck lightning_recess lines_points machine_#_# mirror_left mirror_right movie_yuv
    other_thread_back oval_open oval_solid part_#_# perspective phantom_open pilot_brass pilot_cloth
    pilot_cuff pilot_cuff_pose pilot_inlay pilot_metal pilot_original pilot_other_image pilot_plain
    pilot_portrait pilot_prop pilot_restored pilot_seated pilot_seated_plain plant_ax plant_deck
    plant_original practice_first practice_improved practice_second road_lamp_# scale# serial_tunnel
    spot_light story_bomb story_bomb_final story_bomb_reset story_bomb_zero story_open_# story_speed_normal
    story_speed_very_hard story_tunnel story_tunnel_midpoint taxi_scroll tev_konst texture texture_rewrite
    texture_rewrite_new texture_rewrite_same time_attack time_attack_best vertex_color ztex_dstalpha_xf
""".split())
RENDER_PAIRS = (
    {"01_clear.png", "02_vertex_color.png"},
    {"01_cockpit_load.png", "02_practice_first.png"},
    {"01_machine_00_0.png", "02_machine_00_1.png"},
)
TIMINGS = {
    "perf.csv": (b"frame,frame_ms,cpu_ms,vertices_ms,draws_ms,textures_ms,copies_ms,readback_ms,"
                 b"present_ms,gpu_ms,primitives,batches,texture_uploads\n"),
    "perf.presents.csv": b"present,time_ms,interval_ms,kind,t,index,cost_ms,late_ms,frame\n",
}
PNG = b"\x89PNG\r\n\x1a\n"
STATE = b"FZST"
PROTECTED = {"assets", "bin", "data", "fzero-cx", "out", "rom", "userdata"}


def identity(info):
    # macOS can spell the same location differently, for example /var and /private/var.
    return info.st_dev, info.st_ino


def linked_inputs():
    """Some preview sheets use symlinks to individual test images or whole runs."""
    protected = set()
    for path, dirs, files in os.walk(ROOT):
        if ".git" in dirs:
            dirs.remove(".git")
        for name in dirs + files:
            link = os.path.join(path, name)
            if os.path.islink(link):
                try:
                    protected.add(identity(os.stat(link)))
                except FileNotFoundError:
                    pass  # Dangling symlink.
    return protected


def collect(fd, cutoff, *, frames=False, render=False):
    """Return matching files only if this directory is idle. Never follow links."""
    entries = os.listdir(fd)
    if ".keep" in entries or ".git" in entries or os.fstat(fd).st_mtime >= cutoff:
        return None
    render = render and any(pair.issubset(entries) for pair in RENDER_PAIRS)
    result = []
    for name in entries:
        info = os.lstat(name, dir_fd=fd)
        if info.st_mtime >= cutoff:
            return None
        if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
            continue
        image = RENDER_IMAGE.fullmatch(name) if render else None
        if (frames and FRAME.fullmatch(name)) or (image and re.sub(r"[0-9]+", "#", image[1]) in RENDER_NAMES):
            signature = PNG
        elif not frames and name in TIMINGS and "save" in entries:
            signature = TIMINGS[name]
        elif not frames and name in ("race.fzst", "run.fzst") and "save" in entries:
            signature = STATE
        elif (not frames and name in ("base.fzst", "remap.fzst", "scale.fzst")
              and "save_" + Path(name).stem in entries):
            signature = STATE
        else:
            continue
        # An interrupted state logger can leave an empty file.
        with os.fdopen(os.open(name, os.O_RDONLY | os.O_NOFOLLOW, dir_fd=fd), "rb") as stream:
            if stream.read(len(signature)) != signature and not (signature == STATE and info.st_size == 0):
                continue
        result.append((fd, name, info))
    return result


def check_cx_tree(root):
    cx = root / "build" / "cx"
    if cx.resolve() != cx:
        raise SystemExit("Refusing to clean through a linked build directory.")
    if subprocess.check_output(["git", "ls-files", "--", "build/cx"], cwd=root):
        raise SystemExit("Refusing to clean a build/cx tree containing tracked files.")
    if subprocess.run(["git", "check-ignore", "-q", "build/cx/"], cwd=root).returncode:
        raise SystemExit("Refusing to clean unless Git ignores build/cx/.")


def clean(cutoff, apply=False):
    counts = Counter()
    allocated = 0
    if not (ROOT / "build" / "cx").exists():
        return counts, allocated
    check_cx_tree(ROOT.resolve())

    # Keep directory descriptors through unlink so a path cannot redirect into out/ or a save.
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
    linked = linked_inputs()
    build = os.open(ROOT / "build", flags)
    try:
        for path, dirs, files, fd in os.fwalk("cx", dir_fd=build, follow_symlinks=False):
            folder = ROOT / "build" / path
            if identity(os.fstat(fd)) in linked or {".keep", ".git"}.intersection(dirs + files):
                dirs.clear()
                continue
            frames = "frames" in dirs and stat.S_ISDIR(os.lstat("frames", dir_fd=fd).st_mode)
            dirs[:] = [d for d in dirs if d != "frames" and d not in PROTECTED
                       and not d.startswith((".", "save")) and not d.endswith((".app", ".app.backup", ".app.staging"))]
            render = folder.name in RENDER_DIRS
            if path == "cx" or not (frames or render or any(f in TIMINGS or f.endswith(".fzst") for f in files)):
                continue
            if frames and identity(os.lstat("frames", dir_fd=fd)) in linked:
                continue
            run = collect(fd, cutoff, render=render)
            if run is None:
                continue
            frame_fd = os.open("frames", flags, dir_fd=fd) if frames else None
            try:
                if frames:
                    captures = collect(frame_fd, cutoff, frames=True)
                    if captures is None:
                        continue
                    run.extend(captures)
                for parent, name, info in run:
                    if identity(info) in linked:
                        continue
                    if apply:
                        current = os.lstat(name, dir_fd=parent)
                        if (not os.path.samestat(info, current) or current.st_nlink != 1
                                or current.st_ctime_ns != info.st_ctime_ns or current.st_mtime >= cutoff):
                            continue
                        os.unlink(name, dir_fd=parent)
                    counts[Path(name).suffix] += 1
                    allocated += info.st_blocks * 512
            finally:
                if frame_fd is not None:
                    os.close(frame_fd)
    finally:
        os.close(build)
    return counts, allocated


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true", help="delete eligible test outputs")
    args = parser.parse_args()
    counts, size = clean(time.time() - 24 * 3600, args.apply)
    action = "Deleted" if args.apply else "Would delete"
    print(f"{action} {counts['.png']} test images, {counts['.fzst']} state logs "
          f"and {counts['.csv']} timing CSVs ({size / 2**30:.3f} GiB).")
