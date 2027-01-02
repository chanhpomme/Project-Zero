"""Exercise cleanup against disposable captures in an isolated Git checkout."""

import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest
from unittest.mock import patch

import clean_cx_captures as captures


@unittest.skipUnless(hasattr(os, "fwalk"), "cleanup requires directory file descriptors")
class CaptureTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.cx = self.root / "build/cx"
        self.git("init", "-q")
        (self.root / ".gitignore").write_text("/build/\n")
        checkout = patch.object(captures, "ROOT", self.root)
        checkout.start()
        self.addCleanup(checkout.stop)
        # Simulate the following day without depending on filesystem time precision.
        self.cutoff = time.time() + 3600

    def git(self, *args):
        subprocess.run(["git", *args], cwd=self.root, check=True)

    def put(self, name, data=captures.PNG):
        path = self.cx / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def files(self):
        return {p for p in self.cx.rglob("*") if p.is_file() or p.is_symlink()}

    def test_preview_apply_and_repeat(self):
        expired = {
            self.put("run/frames/frame_002345.png"),
            self.put("run/race.fzst", captures.STATE),
            self.put("suite/tests/01_clear.png"),
            self.put("suite/tests/02_vertex_color.png"),
            self.put("suite/tests/29_machine_12_3.png"),
        }
        for name, header in captures.TIMINGS.items():
            expired.add(self.put("run/" + name, header + b"0,1,2"))
            self.put("invalid/" + name, b"custom,csv")
        self.put("invalid/save/settings.ini", b"")
        self.put("run/save/card_a/save.gci", b"save")
        self.put("run/frames/frame_002346.png", b"invalid")
        self.put("run/run.fzst", b"invalid")
        self.put("run/preview.rgba")
        self.put("suite/tests/05_custom.png")
        self.put("suite/validation/01_clear.png")  # Missing its matching test image.

        before = self.files()
        preview = captures.clean(self.cutoff)
        self.assertEqual(preview[0], {".png": 4, ".fzst": 1, ".csv": 2})
        self.assertEqual(self.files(), before)
        self.assertEqual(captures.clean(self.cutoff, apply=True), preview)
        self.assertEqual(self.files(), before - expired)
        self.assertEqual(captures.clean(self.cutoff, apply=True), ({}, 0))

    def test_pins_links_and_recent_activity_protect_inputs(self):
        frame = "frames/frame_000001.png"
        for folder in ("data", "save", "pinned/nested", "recent", "game.app", "game.app.backup", "game.app.staging"):
            self.put(folder + "/" + frame)
        self.put("pinned/.keep", b"")
        fresh = self.put("recent/game.log", b"")
        os.utime(fresh, (self.cutoff + 1, self.cutoff + 1))
        out = self.root / "out"
        out.mkdir()
        os.link(self.put("gallery/" + frame), out / "shared.png")
        (out / "preview.png").symlink_to(self.put("tiles/" + frame))
        (out / "run").symlink_to(self.put("linked/" + frame).parent.parent)
        (self.cx / "alias").symlink_to(out)
        before = self.files()
        self.assertEqual(captures.clean(self.cutoff, apply=True), ({}, 0))
        self.assertEqual(self.files(), before)
        self.assertTrue((out / "preview.png").is_file())

    def test_refuse_tracked_files(self):
        frame = self.put("tracked/frames/frame_000001.png")
        self.git("add", "--force", "--", str(frame.relative_to(self.root)))
        with self.assertRaisesRegex(SystemExit, "tracked files"):
            captures.clean(self.cutoff, apply=True)
        self.assertTrue(frame.exists())


if __name__ == "__main__":
    unittest.main()
