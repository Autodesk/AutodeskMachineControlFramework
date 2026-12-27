"""Check the unit test console as a child process with controlled registrations."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET


class RunnerTests(unittest.TestCase):
    executable = None

    @classmethod
    def setUpClass(cls):
        if cls.executable is None:
            raise unittest.SkipTest("Run test_runner.py with the amc_unittest_runner_fixture path")

    def run_fixture(self, scenario, expected_exit, *filters):
        with tempfile.TemporaryDirectory() as directory:
            report = Path(directory) / "results.xml"
            run = subprocess.run(
                [self.executable, "--junit", report, *filters],
                cwd=directory,
                env=dict(os.environ, AMCF_RUNNER_FIXTURE=scenario),
                capture_output=True, text=True, timeout=30,
            )
            self.assertEqual(run.returncode, expected_exit, run.stdout + run.stderr)
            suite = ET.parse(report).getroot()
            self.assertEqual(int(suite.get("tests")), len(suite.findall("testcase")))
            return suite, run.stdout

    def test_select_one_case(self):
        suite, log = self.run_fixture("mandatory", 0, "--group", "RunnerFixtureWithLongGroupName",
                                      "--test", "LaterTest")
        self.assertIn("attempted: 1", log)
        self.assertEqual(suite.get("tests"), "1")
        self.assertEqual(suite.get("filtered"), "true")
        test = suite.find("testcase")
        self.assertEqual(test.get("name"), "LaterTest")
        self.assertEqual(test.get("category"), "mandatory")
        self.assertGreaterEqual(float(test.get("time")), 0)
        self.assertGreaterEqual(float(suite.get("time")), float(test.get("time")))

    def test_no_match(self):
        for flag in ["--group", "--test"]:
            suite, log = self.run_fixture("mandatory", 1, flag, "Unknown")
            self.assertIn("No tests matched", log)
            self.assertEqual(suite.get("errors"), "1")

    def test_list_does_not_initialize_groups(self):
        run = subprocess.run(
            [self.executable, "--list", "--test", "LaterTest"],
            env=dict(os.environ, AMCF_RUNNER_FIXTURE="setup"),
            capture_output=True, text=True, timeout=30,
        )
        self.assertEqual(run.returncode, 0)
        self.assertIn("RunnerFixtureWithLongGroupName/LaterTest", run.stdout)
        self.assertNotIn("DeliberatelyFailing", run.stdout)

    def test_bad_arguments(self):
        for args in [["--group"], ["--test", "--list"], ["--list", "--junit", "unused.xml"], ["--typo"]]:
            run = subprocess.run([self.executable, *args], capture_output=True, timeout=30)
            self.assertNotEqual(run.returncode, 0)

    def test_mandatory_failure(self):
        suite, log = self.run_fixture("mandatory", 1)
        group = "RunnerFixtureWithLongGroupName"
        name = "DeliberatelyFailingTestWithLongCaseName"
        message = "Expected <failure> & a complete diagnostic that exceeds the old console width"
        self.assertIn(f"{group}/{name}: {message}", log)
        self.assertIn("mandatory failures: 1", log)
        self.assertEqual(suite.get("failures"), "1")
        failure = suite.find(f"testcase[@classname='{group}'][@name='{name}']/failure")
        self.assertEqual(failure.get("type"), "MandatoryFailure")
        self.assertEqual(failure.get("message"), message)
        self.assertEqual(failure.text, message)
        self.assertIsNotNone(suite.find("testcase[@name='LaterTest']"))
        self.assertIn("passed: 1", log)

    def test_optional_failure(self):
        suite, log = self.run_fixture("optional", 0)
        self.assertIn("mandatory failures: 0, optional failures: 1", log)
        self.assertEqual(suite.find("testcase/failure").get("type"), "OptionalFailure")

    def test_setup_error(self):
        suite, log = self.run_fixture("setup", 1)
        self.assertIn("attempted: 0", log)
        self.assertEqual(suite.findtext("testcase/error"), "Fixture setup failed")
        self.assertEqual(suite.get("skipped"), "2")
        self.assertEqual(len(suite.findall("testcase/skipped")), 2)

    def test_empty_suite(self):
        suite, log = self.run_fixture("empty", 1)
        self.assertIn("No tests registered", log)
        self.assertEqual(suite.get("errors"), "1")

    def test_mandatory_failure_without_report(self):
        run = subprocess.run(
            [self.executable], env=dict(os.environ, AMCF_RUNNER_FIXTURE="mandatory"),
            capture_output=True, text=True, timeout=30,
        )
        self.assertEqual(run.returncode, 1, run.stdout + run.stderr)

    def test_report_write_error(self):
        with tempfile.TemporaryDirectory() as directory:
            run = subprocess.run(
                [self.executable, "--junit", directory],
                env=dict(os.environ, AMCF_RUNNER_FIXTURE="optional"),
                capture_output=True, text=True, timeout=30,
            )
            self.assertNotEqual(run.returncode, 0)
            self.assertIn("Could not write JUnit report", run.stdout)


if __name__ == "__main__":
    RunnerTests.executable = Path(sys.argv.pop(1)).resolve()
    unittest.main()
