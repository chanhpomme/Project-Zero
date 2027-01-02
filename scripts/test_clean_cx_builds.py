"""Exercise app retention without launching apps or touching the working build."""

import unittest
from unittest.mock import patch

import clean_cx_builds as builds


class RotationTests(unittest.TestCase):
    def setUp(self):
        self.release = builds.Bundle(builds.RELEASE, 0, 0, {})
        self.ids = {self.release.path: "release"}
        self.candidates = []
        signing = patch.object(builds, "signed_id", side_effect=lambda app: self.ids[app.path])
        signing.start()
        self.addCleanup(signing.stop)

    def add(self, name, built, key):
        bundle = builds.Bundle(builds.CX / name, built, 0, {})
        self.candidates.append(bundle)
        self.ids[bundle.path] = key
        return bundle

    def test_newest_distinct_working_backups(self):
        oldest = self.add("old.app", 1, "old")
        third = self.add("previous.app", 2, "third")
        second = self.add("pre-change.app", 3, "second")
        duplicate = self.add("copy.app", 4, "new")
        newest = self.add("ProjectZero.app.backup", 5, "new")
        broken = self.add("broken.app", 6, "broken")
        unsigned = self.add("unsigned.app", 7, None)
        release_copy = self.add("release.app", 8, "release")
        staging = self.add("ProjectZero.app.staging", 9, "staging")
        with patch.object(builds, "boot", side_effect=lambda app: app != broken) as launch:
            keep, extra, passed = builds.select(self.release, self.candidates, {"release", "second"}, True)
        self.assertEqual(keep, [newest, second, third])
        self.assertCountEqual(extra, [oldest, duplicate, unsigned, release_copy, staging])
        self.assertEqual(passed, {"release", "new", "second", "third"})
        self.assertEqual([call.args[0] for call in launch.call_args_list], [broken, newest, third])

    def test_missing_proof_cannot_evict_a_backup(self):
        self.add("one.app", 1, "a")
        self.add("two.app", 2, "b")
        self.add("copy.app", 3, "b")
        self.add("untested.app", 4, "unknown")
        with patch.object(builds, "boot") as launch:
            keep, extra, _ = builds.select(self.release, self.candidates, {"release", "a", "b"}, False)
            launch.assert_not_called()
        self.assertEqual(len(keep), 2)
        self.assertFalse(extra)

    def test_invalid_or_changed_release_stops_cleanup(self):
        with self.assertRaises(SystemExit):
            builds.select(self.release, [], {"previous-release"}, False)
        self.ids[self.release.path] = None
        with self.assertRaises(SystemExit):
            builds.select(self.release, [], {"release"}, True)


if __name__ == "__main__":
    unittest.main()
