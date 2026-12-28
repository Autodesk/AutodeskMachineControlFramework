"""Regression tests for the LCOV and Git inputs used by the Linux workflow."""

import argparse
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import coverage_summary as coverage


TRACE = """TN:
SF:/home/runner/repo/Implementation/Core/state.cpp
FNL:0,1,7
FNA:0,1,StateC1
FNA:0,0,StateC2
DA:1,1
DA:3,0
BRDA:1,0,0,1
BRDA:1,0,1,0
BRDA:3,0,0,-
LF:2
LH:1
end_of_record
SF:/home/runner/repo/Implementation/UnitTest/suite.cpp
FNDA:2,test
DA:4,2
end_of_record
SF:/home/runner/repo/Drivers/ScanLab/Implementation/driver.hpp
DA:2,3
end_of_record
"""
JUNIT = """<testsuite tests="1" time="0.5" filtered="false">
<testcase classname="Control" name="Step" category="mandatory" time="0.45" />
</testsuite>"""
STATE = "Implementation/Core/state.cpp"
DRIVER = "Drivers/ScanLab/Implementation/driver.hpp"


class CoverageTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.args = argparse.Namespace(
            output=self.root, root=self.root, trace=self.root / "coverage.info", build=self.root,
            scope="unit", include=["Implementation/*", "Drivers/*"], base=None,
            baseline=None, exit_code=0, verify_repeat=False, html_failed=False)
        self.args.trace.write_text(TRACE)
        self.junit = self.root / "unit-tests.xml"
        self.junit.write_text(JUNIT)
        git = patch.object(coverage, "git", side_effect=lambda root, cmd, *a: "abc" if cmd == "rev-parse" else "")
        git.start()
        self.addCleanup(git.stop)
        metadata = patch.object(coverage, "build_metadata", return_value=({"compiler": "test"}, {STATE}))
        metadata.start()
        self.addCleanup(metadata.stop)

    def save_baseline(self):
        baseline = coverage.summarize(self.args)
        self.args.baseline = self.root / "previous.json"
        self.args.baseline.write_text(json.dumps(baseline))
        return baseline

    def test_scopes_and_formats(self):
        result = coverage.summarize(self.args)
        self.assertTrue(result["eligible"])
        scopes = result["groups"]
        self.assertEqual(scopes["Production"]["lines"], {"hit": 2, "total": 3})
        self.assertEqual(scopes["Tests"]["lines"], {"hit": 1, "total": 1})
        self.assertEqual(scopes["Combined"]["functions"], {"hit": 2, "total": 3})
        self.assertEqual(scopes["Implementation/Core"]["branches"], {"hit": 1, "total": 3})
        self.assertIsNone(coverage.rate(scopes["Drivers/ScanLab"]["branches"]))
        self.assertNotIn("UnitTest", (self.root / "production.info").read_text())
        self.assertNotIn("Core/state.cpp", (self.root / "tests.info").read_text())

    def test_genhtml_line_adjustments_leave_trends_unchanged(self):
        (self.root / "lcov.log").write_text(
            "  functions...: 66.7% (2 of 3 functions)\n"
            'genhtml: WARNING: (inconsistent) "/repo/Implementation/Core/state.cpp":1: '
            "function 'StateC2' is not hit but line 1 is: function marked 'hit'.\n"
            "Overall coverage rate:\n  functions...: 100.0% (3 of 3 functions)\n")
        result = coverage.summarize(self.args)
        self.assertEqual(result["groups"]["Combined"]["functions"]["hit"], 2)
        self.assertEqual(result["html_functions"], {"hit": 3, "total": 3})
        self.assertEqual(result["html_function_adjustments"], [{"file": STATE, "line": 1}])
        self.assertNotIn("html_function_warning", result)
        self.assertIn("state.cpp:1", coverage.markdown(result))

    def test_unexplained_html_difference_is_visible(self):
        (self.root / "lcov.log").write_text(
            "Overall coverage rate:\n  functions...: 75.0% (3 of 4 functions)\n")
        result = coverage.summarize(self.args)
        self.assertIn("does not fully explain", coverage.markdown(result))

    def test_exception_tag_mismatch_preserves_branches(self):
        (self.root / "lcov.log").write_text(
            'lcov: WARNING: (mismatch) "/repo/Implementation/LibMCEnv/libmcenv_librarykind.cpp":473: '
            "mismatched exception tag for id 1, 1: '1' -> '0'\n"
            "Message summary:\n  1 warning message:\n    mismatch: 1\n")
        result = coverage.summarize(self.args)
        self.assertTrue(result["eligible"])
        self.assertEqual(result["groups"]["Production"]["branches"], {"hit": 1, "total": 3})
        self.assertIn("LCOV exception tag mismatches: 1", coverage.markdown(result))

    def test_other_lcov_mismatches_fail_measurement(self):
        self.save_baseline()
        (self.root / "lcov.log").write_text(
            "lcov: WARNING: (mismatch) mismatched exception tag for id 1, 1: '0' -> '1'\n"
            "geninfo: WARNING: (mismatch) mismatched end line for function Step\n")
        result = coverage.summarize(self.args)
        self.assertFalse(result["eligible"])
        self.assertFalse(result["deltas"])
        self.assertIn("Unexpected LCOV mismatch", result["errors"][0])

    def test_bad_trace(self):
        for trace in ["", TRACE + TRACE, TRACE.replace("LH:1", "LH:2")]:
            with self.subTest(trace=trace), self.assertRaises(ValueError):
                self.args.trace.write_text(trace)
                coverage.summarize(self.args)

    def test_changed_lines(self):
        diff = """diff --git a/state.cpp b/state.cpp
+++ b/Implementation/Core/state.cpp
@@ -1 +1,3 @@
@@ -20,4 +22,0 @@
diff --git a/x b/x
+++ b/Implementation/UnitTest/suite.cpp
@@ -4 +4 @@
diff --git a/server b/server
+++ b/Implementation/Server/start.cpp
@@ -2 +2 @@"""
        with patch.object(coverage, "git", return_value=diff):
            change = coverage.changed_lines(self.root, "base", {STATE: {1: True, 3: False, 4: False}})
        self.assertEqual((change["hit"], change["total"]), (1, 2))
        self.assertEqual(change["files"][STATE]["missed"], [3])
        self.assertEqual(change["unmeasured"], ["Implementation/Server/start.cpp"])

    def test_diagnostic_only_runs(self):
        for reason in ["failed", "filtered", "shuffled", "repeated", "optional", "integration", "archive", "missing", "dirty"]:
            with self.subTest(reason=reason):
                self.args.exit_code = int(reason == "failed")
                self.args.scope = reason if reason in {"integration", "archive"} else "unit"
                self.args.build = None if reason == "archive" else self.root
                self.junit.write_text({
                    "filtered": JUNIT.replace("false", "true"),
                    "shuffled": JUNIT.replace("/>", ' seed="123"/>'),
                    "repeated": JUNIT.replace("/>", ' iteration="1"/>'),
                    "missing": "",
                    "optional": JUNIT.replace("/>", '><failure type="OptionalFailure"/></testcase>'),
                }.get(reason, JUNIT))
                with patch.object(coverage, "git", return_value="modified" if reason == "dirty" else ""):
                    self.assertFalse(coverage.summarize(self.args)["eligible"])

    def test_comparison(self):
        previous = self.save_baseline()
        self.args.trace.write_text(TRACE.replace("DA:3,0", "DA:3,1").replace("LH:1", "LH:2"))
        result = coverage.summarize(self.args)
        self.assertEqual(result["deltas"]["Production"]["lines"], 33.333)
        self.assertEqual(result["deltas"]["Implementation/Core"]["lines"], 50)
        for key, value in [("toolchain", {}), ("scope", "integration"), ("eligible", False)]:
            self.args.baseline.write_text(json.dumps({**previous, key: value}))
            self.assertFalse(coverage.summarize(self.args)["deltas"])
        self.args.baseline.write_text(json.dumps(previous))
        self.args.base = "different"
        with patch.object(coverage, "git", side_effect=["abc", "", "different", ""]):
            self.assertFalse(coverage.summarize(self.args)["deltas"])

    def test_shared_report_move_preserves_inventory_and_comparison(self):
        old = "Implementation/UnitTest/amc_unittest_framework.hpp"
        new = "Implementation/Test/Support/amc_test_report.hpp"
        (self.root / old).parent.mkdir(parents=True)
        (self.root / old).touch()
        self.args.trace.write_text(TRACE.replace("Implementation/UnitTest/suite.cpp", old))
        self.save_baseline()
        self.args.trace.write_text(TRACE.replace("Implementation/UnitTest/suite.cpp", new))
        result = coverage.summarize(self.args)
        self.assertTrue(result["eligible"])
        self.assertEqual(result["removed"], [old])
        self.assertEqual(result["added"], [new])
        self.assertEqual(result["moved"], {old: new})
        self.assertIn(new, coverage.markdown(result))
        self.assertEqual(result["deltas"]["Production"]["lines"], 0)

        for trace in (TRACE, TRACE.replace("Implementation/UnitTest/suite.cpp", new).replace("FNDA:2,test", "")):
            self.args.trace.write_text(trace)
            result = coverage.summarize(self.args)
            self.assertFalse(result["eligible"])
            self.assertIn(old, result["errors"][0])

    def test_preexisting_report_header_cannot_mask_later_inventory_loss(self):
        old = "Implementation/UnitTest/amc_unittest_framework.hpp"
        new = "Implementation/Test/Support/amc_test_report.hpp"
        (self.root / old).parent.mkdir(parents=True)
        (self.root / old).touch()
        current = TRACE.replace("Implementation/UnitTest/suite.cpp", new)
        self.args.trace.write_text(current + f"SF:/repo/{old}\nFNDA:1,method\nDA:2,1\nend_of_record\n")
        self.save_baseline()
        self.args.trace.write_text(current)
        self.assertIn(old, coverage.summarize(self.args)["errors"][0])

    def test_unexpected_inventory_loss(self):
        self.save_baseline()
        (self.root / DRIVER).parent.mkdir(parents=True)
        (self.root / DRIVER).touch()
        self.args.trace.write_text(TRACE.split("SF:/home/runner/repo/Drivers")[0])
        result = coverage.summarize(self.args)
        self.assertFalse(result["eligible"])
        self.assertIn(DRIVER, result["errors"][0])

    def test_compile_database_inventory(self):
        self.args.trace.write_text(TRACE.replace("Core/state.cpp", "Core/other.cpp"))
        self.assertIn(STATE, coverage.summarize(self.args)["errors"][0])

    def test_missing_branches_or_html(self):
        self.args.trace.write_text("\n".join(line for line in TRACE.splitlines() if not line.startswith("BRDA:")))
        result = coverage.summarize(self.args)
        self.assertIn("No instrumented production branches", result["errors"])
        self.assertFalse(result["eligible"])
        self.args.trace.write_text(TRACE)
        self.args.html_failed = True
        self.assertFalse(coverage.summarize(self.args)["eligible"])

    def test_repeat(self):
        self.save_baseline()
        self.args.verify_repeat = True
        self.assertEqual(coverage.summarize(self.args)["variance"], [])
        self.junit.write_text(JUNIT.replace("Step", "Other"))
        self.assertFalse(coverage.summarize(self.args)["eligible"])
        self.junit.write_text(JUNIT)
        self.args.trace.write_text(TRACE.replace("driver.hpp", "renamed.hpp"))
        self.assertFalse(coverage.summarize(self.args)["eligible"])


class MetadataTests(unittest.TestCase):
    def test_unit_target_and_toolchain(self):
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory)
            (build / "CMakeCache.txt").write_text("CMAKE_CXX_COMPILER:FILEPATH=/usr/bin/c++\n")
            commands = [
                {"file": "/repo/" + STATE,
                 "command": "c++ -D__GITHASH=abc -O0 -g --coverage -o CMakeFiles/amc_unittest.dir/state.o"},
                {"file": "/repo/Implementation/Server/main.cpp",
                 "command": "c++ -o CMakeFiles/amc_server.dir/main.o"},
            ]
            (build / "compile_commands.json").write_text(json.dumps(commands))
            with patch.object(coverage.platform, "freedesktop_os_release", return_value={"PRETTY_NAME": "Linux"}), \
                    patch.object(coverage.platform, "machine", return_value="x86_64"), \
                    patch.object(coverage.subprocess, "check_output", side_effect=["gcc 13\n", "lcov 2\n"]):
                toolchain, files = coverage.build_metadata(build)
            self.assertEqual(files, {STATE})
            self.assertEqual(toolchain["compiler"], "gcc 13")
            self.assertEqual(toolchain["lcov"], "lcov 2")
            self.assertEqual(toolchain["flags"], ["-O0", "-g", "--coverage"])


if __name__ == "__main__":
    unittest.main()
