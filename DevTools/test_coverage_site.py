"""Publication checks for the public Pages report, independent of LCOV and GitHub."""

import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from xml.etree import ElementTree

import coverage_site as site


class CoverageSiteTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.html = self.root / "coverage_html"
        self.html.mkdir()
        self.output = self.root / "public"
        self.revision = "a" * 40
        self.repo = "owner/AMCF"
        files = {
            "Implementation/Core/state.cpp": self.metrics(3, 5),
            "Drivers/ScanLab/scan.hpp": self.metrics(1, 3),
            "Implementation/UnitTest/suite.cpp": self.metrics(10, 10),
        }
        self.report = {
            "revision": self.revision, "schema": 1, "scope": "unit", "eligible": True,
            "measured_at": "2026-12-27T18:00:00+00:00", "dirty": False,
            "test_exit": 0, "errors": [], "filters": ["Implementation/*", "Drivers/*"],
            "toolchain": {"compiler": "g++", "flags": ["-I/home/runner/private"]},
            "tests": {"mandatory": ["PrivateCase"], "total": 2, "complete": True,
                      "filtered": False, "failures": 0, "errors": 0, "skipped": 0},
            "files": files, "groups": site.aggregate(files),
        }
        self.write("index.html", 'title="/home/runner/work/AMCF/AMCF/Implementation/Core"')
        self.write("gcov.css", "body {}")
        for path in files:
            self.write(path + ".gcov.html", "source")
        self.write("Implementation/Core/index-sort-b.html", "sorted")

    @staticmethod
    def metrics(hit, total):
        return {key: {"hit": hit, "total": total} for key in site.METRICS}

    def write(self, name, text):
        path = self.html / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def build(self, previous=None, folder="public", reliability=(), readiness=None):
        (self.root / "coverage-summary.json").write_text(json.dumps(self.report), encoding="utf-8")
        output = self.root / folder
        site.build(self.root, output, self.revision, self.repo, [] if previous is None else previous, reliability, readiness)
        return json.loads((output / "history.json").read_text(encoding="utf-8"))

    def test_production_metrics_combined_source_and_badges(self):
        history = self.build()
        self.assertEqual(history[0]["lines"], {"hit": 4, "total": 8})
        self.assertEqual(history[0]["tests"], 2)
        overview = (self.output / "index.html").read_text(encoding="utf-8")
        self.assertIn("Implementation/Core/state.cpp.gcov.html", overview)
        self.assertIn("Drivers/ScanLab/scan.hpp", overview)
        self.assertNotIn("suite.cpp", overview)
        self.assertNotIn("PrivateCase", overview)
        self.assertNotIn("/home/runner", overview)
        self.assertIn("../dashboard.js", (self.output / "history/index.html").read_text(encoding="utf-8"))
        self.assertTrue((self.output / "latest/Implementation/UnitTest/suite.cpp.gcov.html").exists())
        self.assertTrue((self.output / "latest/Implementation/Core/index-sort-b.html").exists())
        self.assertTrue((self.output / "latest/gcov.css").exists())
        for badge, value in [("lines", "50.0%"), ("branches", "50.0%"), ("tests", "2 passed")]:
            svg = ElementTree.parse(self.output / "badges" / (badge + ".svg"))
            self.assertIn(value, svg.getroot().get("aria-label"))

    def test_reliability_page_includes_only_aggregate_results(self):
        self.build(reliability=[dict(run=123, started="2026-12-28T17:00:00Z", seconds=90,
                                     pr=True, complete=False, executed=25, failed=2, recovered=1,
                                     cases=["PrivateCase"], logs="PrivateError")])
        page = (self.output / "reliability/index.html").read_text(encoding="utf-8")
        self.assertIn('../dashboard.js', page)
        self.assertIn('"recovered":1', page)
        self.assertIn('"complete":false', page)
        self.assertNotIn("PrivateCase", page)
        self.assertNotIn("PrivateError", page)

    def test_module_history_preserves_old_measurements_and_filters_private_fields(self):
        first = self.build()
        groups = first[0]["modules"]
        self.assertEqual(set(groups), {"Drivers/ScanLab", "Implementation/Core"})
        self.assertEqual(groups["Implementation/Core"]["lines"], {"hit": 3, "total": 5})
        groups["Implementation/Core"]["lines"]["debug"] = "PrivateCase"
        groups["Implementation/Core"]["raw"] = "PrivateCase"
        legacy = {key: value for key, value in first[0].items() if key != "modules"}
        legacy["revision"] = "c" * 40
        self.revision = self.report["revision"] = "b" * 40
        rows = self.build([legacy, *first], "new")
        self.assertEqual(rows[0]["modules"], {})
        self.assertNotIn("PrivateCase", json.dumps(rows))
        self.assertEqual(rows[1]["modules"], rows[2]["modules"])
        self.assertIn(legacy["revision"], (self.root / "new/history/index.html").read_text(encoding="utf-8"))
        with self.assertRaises(ValueError):
            site.measurement(dict(rows[1], modules={"../secret": self.metrics(1, 1)}))
        with self.assertRaises(ValueError):
            site.measurement(dict(rows[1], modules={"Implementation/Core": self.metrics(2, 1)}))

    def test_gate_readiness_exposes_only_validated_counts_and_known_labels(self):
        gates = {key: dict(label="Private case", evaluated=5, failed=1, weeks=4, mode="advisory",
                           details=["Private case"]) for key in site.LABELS}
        self.build(readiness=gates)
        page = (self.output / "reliability/index.html").read_text(encoding="utf-8")
        self.assertNotIn("Private case", page)
        self.assertIn("Critical test evidence", page)
        self.assertIn('"weeks":4', page)
        for invalid in ({"weeks": 5}, {"failed": 6}, {"mode": "unknown"}, {"evaluated": True}):
            with self.assertRaises(ValueError):
                site.public_gates(dict(gates, changed_lines={**gates["changed_lines"], **invalid}))

    def test_omit_unrelated_artifacts_and_normalize_legacy_paths(self):
        for name in ("cmd_line", "lcov.log", "tests.xml", "raw.info", "extra.js",
                     "private/index.html", "unknown.cpp.gcov.html"):
            self.write(name, "private data")
        (self.html / "Drivers/ScanLab/scan.hpp.gcov.html").unlink()
        self.write("home/runner/work/AMCF/AMCF/Drivers/ScanLab/scan.hpp.gcov.html",
                   '<a href="../../../../../../../index.html">top</a>')
        self.write("Core/state.cpp.gcov.html", "legacy")
        (self.html / "Implementation/Core/state.cpp.gcov.html").unlink()
        self.build()
        latest = self.output / "latest"
        self.assertEqual((latest / "index.html").read_text(), 'title="Implementation/Core"')
        self.assertTrue((latest / "Core/state.cpp.gcov.html").exists())
        self.assertIn('href="../../index.html"', (latest / "Drivers/ScanLab/scan.hpp.gcov.html").read_text())
        self.assertFalse(any("private data" in p.read_text() for p in latest.rglob("*") if p.is_file()))

    def test_reject_diagnostic_or_failed_runs(self):
        for key, invalid in {"scope": "integration", "dirty": True, "eligible": False, "schema": 2,
                             "test_exit": 1, "errors": ["failed"], "revision": "b" * 40,
                             "measured_at": "yesterday", "groups": {}}.items():
            with self.subTest(key=key), self.assertRaises(ValueError):
                site.snapshot(dict(self.report, **{key: invalid}), self.revision)
        for key, invalid in {"complete": False, "mandatory": [], "filtered": True, "total": 0,
                             "failures": 1, "skipped": 1, "errors": 1}.items():
            with self.subTest(key=key), self.assertRaises(ValueError):
                tests = dict(self.report["tests"], **{key: invalid})
                site.snapshot(dict(self.report, tests=tests), self.revision)

    def test_append_replace_and_separate_incompatible_measurements(self):
        first = self.build()
        first[0]["unpublished"] = "private"
        self.revision = self.report["revision"] = "b" * 40
        second = self.build(first, "second")
        self.assertEqual([row["revision"] for row in second], ["a" * 40, "b" * 40])
        self.assertNotIn("unpublished", second[0])
        self.assertEqual(second[0]["series"], second[1]["series"])
        self.report["toolchain"]["compiler"] = "new compiler"
        self.report["tests"]["total"] = 3
        rerun = self.build(second, "rerun")
        self.assertEqual(len(rerun), 2)
        self.assertEqual(rerun[1]["tests"], 3)
        self.assertNotEqual(rerun[0]["series"], rerun[1]["series"])

    def test_invalid_prior_history_fails_publication(self):
        row = site.snapshot(self.report, self.revision)
        for key, invalid in {"lines": {"total": 1, "hit": 2}, "tests": -1, "series": "bad",
                             "measured_at": "2026-12-27", "revision": "abc"}.items():
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.build([dict(row, **{key: invalid})])
        with self.assertRaises(ValueError):
            self.build({})
        self.assertFalse(self.output.exists())

    def test_reject_missing_source_page(self):
        (self.html / "Implementation/Core/state.cpp.gcov.html").unlink()
        with self.assertRaisesRegex(ValueError, "Missing LCOV source"):
            self.build()

    def test_reject_private_paths(self):
        self.write("index.html", "file:///home/runner/private")
        with self.assertRaisesRegex(ValueError, "Private path"):
            self.build()

    def test_reject_symlinks(self):
        try:
            (self.html / "alias").symlink_to(self.html / "index.html")
        except OSError as error:
            if getattr(error, "winerror", None) != 1314:
                raise
            # Windows may require developer mode to create a real symlink.
            with patch.object(Path, "is_symlink", lambda path: path.name == "index.html"):
                with self.assertRaisesRegex(ValueError, "symlink"):
                    self.build()
            return
        with self.assertRaisesRegex(ValueError, "symlink"):
            self.build()


if __name__ == "__main__":
    unittest.main()
