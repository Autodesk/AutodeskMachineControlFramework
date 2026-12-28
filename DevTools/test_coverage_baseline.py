"""Exercise late push baselines without calling GitHub."""

import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import coverage_baseline as baseline


SUCCESS = {"headSha": "base", "databaseId": 123, "status": "completed", "conclusion": "success"}


@patch("coverage_baseline.time.sleep")
@patch("coverage_baseline.subprocess.run")
@patch("coverage_baseline.subprocess.check_output")
class LookupTests(unittest.TestCase):
    def test_waits_for_matching_push(self, listing, download, sleep):
        listing.side_effect = [json.dumps([dict(SUCCESS, status="in_progress")]), json.dumps([SUCCESS])]

        def write_artifact(command, **kwargs):
            self.assertEqual(command[3], "123")
            (Path(command[-1]) / "coverage-summary.json").write_text('{"revision": "base"}')

        download.side_effect = write_artifact
        self.assertEqual(baseline.find_baseline("base"), {"revision": "base"})
        sleep.assert_called_once_with(30)

    def test_no_fallback_to_unrelated_or_failed_run(self, listing, download, sleep):
        listing.return_value = json.dumps([dict(SUCCESS, headSha="other"), dict(SUCCESS, conclusion="failure")])
        self.assertIsNone(baseline.find_baseline("base"))
        download.assert_not_called()
        sleep.assert_not_called()

    def test_bounded_download_retries(self, listing, download, sleep):
        listing.return_value = json.dumps([SUCCESS])
        download.side_effect = subprocess.TimeoutExpired("gh", 30)
        self.assertIsNone(baseline.find_baseline("base"))
        self.assertEqual(download.call_count, 5)
        self.assertEqual(sleep.call_count, 4)


@patch("coverage_baseline.find_baseline")
class ComparisonTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.output = Path(tmp.name)
        self.path = self.output / "coverage-summary.json"
        self.report = dict(schema=1, eligible=True, revision="current", base="base", groups={}, files={},
                           scope="unit", filters=[], toolchain={}, test_exit=0, dirty=False, errors=[],
                           tests=dict(mandatory=["A/B"], total=1, seconds=1, filtered=False,
                                      errors=0, failures=0, skipped=0))
        self.path.write_text(json.dumps(self.report))

    def test_applies_late_comparison(self, lookup):
        lookup.return_value = dict(self.report, revision="base")
        baseline.compare_capture(self.output, "current", "base")
        self.assertEqual(json.loads(self.path.read_text())["baseline_revision"], "base")
        self.assertIn("Compared with", (self.output / "coverage-summary.md").read_text(encoding="utf-8"))

    def test_inventory_loss_still_fails(self, lookup):
        lookup.return_value = dict(self.report, revision="base", files={"Implementation/UnitTest/amc_unittest_console.cpp": {}})
        with self.assertRaisesRegex(SystemExit, "Previously measured"):
            baseline.compare_capture(self.output, "current", "base")
        self.assertFalse(json.loads(self.path.read_text())["eligible"])

    def test_does_not_use_stale_capture(self, lookup):
        with self.assertRaises(SystemExit):
            baseline.compare_capture(self.output, "other", "base")
        lookup.assert_not_called()


if __name__ == "__main__":
    unittest.main()
