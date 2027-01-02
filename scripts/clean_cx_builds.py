#!/usr/bin/env python3
"""Retain the current ProjectZero release and three distinct, tested CX backups.

Run --verify to boot new builds with disposable saves, then --apply to prune
extra apps idle for 24 hours. With no flags this only previews. A .keep file
protects a subtree. Never deletes the release or creates additional backups.
"""

import argparse
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import stat
import subprocess
import tempfile
import time

from clean_cx_captures import ROOT, PROTECTED, check_cx_tree, identity, linked_inputs


CX = ROOT / "build/cx"
RELEASE = ROOT / "build/release/ProjectZero/ProjectZero.app"
VERIFIED = ROOT / "build/.cx-verified-boots.json"
EXECUTABLE = "Contents/MacOS/ProjectZero"
REQUIRED = {EXECUTABLE, "Contents/Info.plist", "Contents/Frameworks/libMoltenVK.dylib",
            "Contents/Frameworks/libSDL3.0.dylib"}
KEEP = 3
DAY = 24 * 3600

# Only the layout emitted by tools/package/make_app_macos.sh. Never remove a
# bundle with a save, an extra executable, or other unrecognized local files.
PACKAGED = re.compile(
    r"Contents/(?:Info\.plist|MacOS/ProjectZero|Frameworks/(?:libSDL3\.0|libMoltenVK)\.dylib|"
    r"_CodeSignature/CodeResources|Resources/(?:ProjectZero\.icns|licenses/[^/]+\.txt|"
    r"fzero-cx/(?:preview\.rgba|twist-(?:night|district)\.png|(?:blue-falcon|cockpit)\.cx|"
    r"(?:machines(?:/parts)?|cockpits)/[0-9]{2}\.cx)))"
)


@dataclass
class Bundle:
    path: Path
    built: int
    latest: float
    snapshot: dict


def fail(error):
    raise error


def inspect_bundle(path, linked):
    if path.resolve() != path or not path.is_dir():
        return None
    snapshot = {}
    latest = 0
    for folder, dirs, files in os.walk(path, onerror=fail):
        for item in [Path(folder), *(Path(folder) / name for name in files + dirs)]:
            s = item.lstat()
            name = item.relative_to(path).as_posix()
            if identity(s) in linked or item.name in (".keep", ".git") or stat.S_ISLNK(s.st_mode):
                return None
            if not stat.S_ISDIR(s.st_mode):
                if not stat.S_ISREG(s.st_mode) or s.st_nlink != 1 or not PACKAGED.fullmatch(name):
                    return None
            snapshot[name] = (identity(s), s.st_ctime_ns, s.st_mtime_ns, s.st_size)
            latest = max(latest, s.st_mtime, s.st_ctime)
    if not REQUIRED.issubset(snapshot):
        return None
    try:
        info = plistlib.loads((path / "Contents/Info.plist").read_bytes())
    except (ValueError, plistlib.InvalidFileException):
        return None
    if (not isinstance(info, dict) or info.get("CFBundleIdentifier") != "io.github.FZGX-Project.ProjectZero"
            or info.get("CFBundleExecutable") != "ProjectZero" or info.get("CFBundlePackageType") != "APPL"):
        return None
    return Bundle(path, snapshot[EXECUTABLE][2], latest, snapshot)


def backups(linked):
    for folder, dirs, files in os.walk(CX, onerror=fail):
        if {".keep", ".git"}.intersection(dirs + files) or identity(os.stat(folder)) in linked:
            dirs.clear()
            continue
        dirs.sort()
        for name in dirs.copy():
            path = Path(folder) / name
            if name in PROTECTED or name.startswith((".", "save")) or path.is_symlink():
                dirs.remove(name)
            elif name.endswith((".app", ".app.backup", ".app.staging")):
                dirs.remove(name)
                bundle = inspect_bundle(path, linked)
                if bundle:
                    yield bundle


def signed_id(bundle):
    # The signed executable includes the seal for the bundle's resources.
    result = subprocess.run(["/usr/bin/codesign", "--verify", "--deep", "--strict", bundle.path],
                            capture_output=True, timeout=60)
    if result.returncode:
        return None
    return hashlib.sha256((bundle.path / EXECUTABLE).read_bytes()).hexdigest()


def boot(bundle):
    print("Checking", bundle.path.relative_to(ROOT), flush=True)
    with tempfile.TemporaryDirectory(prefix="pz-check-") as work:
        result = subprocess.run(
            [bundle.path / EXECUTABLE, "--headless", "--no-launcher", "--virtual-time", "--renderer", "vulkan",
             "--frames", "60", "--watchdog", "30", "--data", CX / "data", "--save", Path(work) / "save"],
            cwd=work, env={**os.environ, "FZGX_TEST_VIRTUAL_PAD": "none", "SDL_S2UDP_DISABLE": "1"},
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
    if b"no usable Vulkan" in result.stdout or b"Metal is not available" in result.stdout:
        raise SystemExit("Metal unavailable. Run --verify with GPU access. No apps removed.")
    return result.returncode == 0 and b"MD_TITLE" in result.stdout and b"[frame 60]" in result.stdout


def select(release, candidates, verified, verify):
    """Rank by executable modification time, never by folder name or copy time."""
    current = signed_id(release)
    if not current or (current not in verified and not (verify and boot(release))):
        raise SystemExit("Current release not verified. No apps removed.")
    seen = {current}
    keep, extra = [], []
    for bundle in sorted(candidates, key=lambda b: (b.built, b.path), reverse=True):
        if len(keep) == KEEP or bundle.path.name.endswith(".app.staging"):
            extra.append(bundle)
            continue
        key = signed_id(bundle)
        if not key or key in seen:
            extra.append(bundle)
        elif key in verified or (verify and boot(bundle)):
            keep.append(bundle)
            seen.add(key)
        else:
            print("Preserving unverified build", bundle.path.relative_to(ROOT))
    return keep, extra if len(keep) == KEEP else [], seen


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--verify", action="store_true", help="record successful boots without deleting apps")
    mode.add_argument("--apply", action="store_true", help="prune using previously verified builds only")
    args = parser.parse_args()
    check_cx_tree(ROOT)
    release = inspect_bundle(RELEASE, set())
    if not release:
        raise SystemExit("Missing or unexpected release. No apps removed.")
    candidates = list(backups(linked_inputs()))
    if VERIFIED.is_symlink():
        raise SystemExit("Refusing to use a linked verification file.")
    verified = set(json.loads(VERIFIED.read_text())) if VERIFIED.exists() else set()
    keep, extra, passed = select(release, candidates, verified, args.verify)
    print("Protected release:", RELEASE.relative_to(ROOT))
    for bundle in keep:
        print("Verified backup:", bundle.path.relative_to(ROOT))
    if args.verify and passed != verified:
        with tempfile.NamedTemporaryFile("w", dir=VERIFIED.parent, delete=False) as out:
            json.dump(sorted(passed), out)
        os.replace(out.name, VERIFIED)
    if len(keep) < KEEP:
        raise SystemExit("Fewer than three distinct verified backups. No apps removed.")
    expired = [b for b in extra if b.latest < time.time() - DAY]
    if args.apply and expired:
        check_cx_tree(ROOT)
        # Recheck the release, rollback choices, protected paths and all candidate
        # contents after validation, including changes made by a concurrent build.
        if inspect_bundle(RELEASE, set()) != release or list(backups(linked_inputs())) != candidates:
            raise SystemExit("Builds changed during verification. No apps removed.")
        if not shutil.rmtree.avoids_symlink_attacks:
            raise SystemExit("Safe bundle removal unavailable.")
        for bundle in expired:
            active = subprocess.run(["/usr/sbin/lsof", "-nP", "-t", bundle.path / EXECUTABLE],
                                    capture_output=True, timeout=30)
            if active.returncode != 1 or active.stderr or active.stdout:
                print("Skipping possibly active build", bundle.path.relative_to(ROOT))
                continue
            if inspect_bundle(bundle.path, set()) != bundle:
                raise SystemExit("Build changed. Stopping cleanup.")
            shutil.rmtree(bundle.path)
            print("Removed", bundle.path.relative_to(ROOT))
    else:
        for bundle in expired:
            print("Would remove", bundle.path.relative_to(ROOT))
    if not expired:
        print("No old app bundles eligible.")


if __name__ == "__main__":
    main()
