"""Regression checks for the CI quality assessment and attempt history."""

from datetime import datetime, timedelta, timezone
from io import BytesIO
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

import test_history as history
import test_quality as quality
from quality_gates import gate_sample, readiness, validate_policy
from coverage_site import public_runs


NOW = datetime(2026, 12, 28, tzinfo=timezone.utc)
CASE = "unit/StateControl/Step"


def sample(run=1, attempt=1, status="pass", seconds=2):
    return {"schema": 1, "run": run, "attempt": attempt, "started": NOW.isoformat(), "seconds": seconds,
            "pr": True, "complete": True, "cases": {CASE: [status, seconds]}, "changed": {"hit": 8, "total": 10}}


class AssessmentTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.policy = quality.load_policy()
        self.policy["pr_gates"] = dict.fromkeys(self.policy["pr_gates"], "advisory")
        self.summary = {"revision": "new", "base": "old", "dirty": False, "test_exit": 0, "scope": "unit",
                        "groups": {"Production": {metric: {"hit": 5, "total": 10}
                                                  for metric in ("lines", "branches")}},
                        "tests": {"complete": True, "filtered": False, "mandatory": ["StateControl/Step"]},
                        "errors": [], "deltas": {"Production": {"lines": -.2}},
                        "changed": {"hit": 8, "total": 10, "files": {}, "unmeasured": []}}
        self.pr = {"pull_request": {"base": {"sha": "old"}, "body": ""}}
        self.required = set()
        for suite, name in quality.REPORTS.items():
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            case = '<testcase classname="StateControl" name="Step" category="mandatory" time="0.05"/>'
            if suite in ("core", "svelte"):
                text = "<testsuites>" + case + "</testsuites>"
            else:
                text = '<testsuite tests="1" failures="0" errors="0" skipped="0">' + case + '</testsuite>'
            path.write_text(text)
            if suite != "coverage":
                self.required.add(suite + "/StateControl/Step")

    def assess(self, diff="", jobs=None):
        path = self.root / "coverage-report/coverage-summary.json"
        path.parent.mkdir(exist_ok=True)
        path.write_text(json.dumps(self.summary))
        with patch.object(quality.subprocess, "check_output", return_value=diff):
            return quality.assess(self.root, self.policy, self.required, "new", 1, 1, NOW, self.pr, jobs or {},
                                  [], [], NOW - timedelta(seconds=110))

    def test_exact_thresholds_and_no_baseline(self):
        report = self.assess()
        self.assertEqual(report["errors"] + report["warnings"], [])
        self.assertIn("8/10 (80.0%)", quality.markdown(report))
        self.assertEqual(report["reliability"]["pr_p95_seconds"], 110)
        self.summary["deltas"] = {}
        self.assertIn("no comparable baseline", quality.markdown(self.assess()))

    def test_advisory_then_enforced(self):
        self.summary["changed"]["hit"] = 7
        self.summary["deltas"]["Production"]["lines"] = -.201
        report = self.assess()
        self.assertFalse(report["errors"])
        self.assertEqual(len(report["warnings"]), 2)
        self.assertIn("1 of 1 measured", quality.markdown(report))
        self.policy["pr_gates"]["changed_lines"] = "blocking"
        self.assertEqual(self.assess()["errors"], report["warnings"][:1])
        self.assertEqual(self.assess()["warnings"], report["warnings"][1:])
        self.policy["pr_gates"]["production_drop"] = "blocking"
        self.assertEqual(self.assess()["errors"], report["warnings"])
        self.pr = {}
        self.assertFalse(self.assess()["errors"])

    def test_quality_command_emits_reports_before_blocking(self):
        self.summary["changed"].update(hit=7, files={"Implementation/Core/state.cpp": {
            "hit": 7, "total": 10, "missed": [5, 6, 9]}})
        self.assess()
        (self.root / "required_tests.txt").write_text("\n".join(sorted(self.required)))
        event = self.root / "event.json"
        event.write_text(json.dumps(self.pr))
        env = dict(GITHUB_RUN_ID="10", GITHUB_RUN_ATTEMPT="1", GITHUB_SHA="new", GITHUB_EVENT_PATH=str(event),
                   QUALITY_NEEDS="{}", QUALITY_STARTED=NOW.isoformat())
        output = self.root / "artifacts"
        with patch.object(quality, "HERE", self.root), patch.dict(os.environ, env), patch("builtins.print"), \
                patch.object(sys, "argv", ["test_quality.py", str(self.root), str(output), "--github"]), \
                patch.object(quality, "collect_history", return_value=[]), \
                patch.object(quality.subprocess, "check_output", return_value="Implementation/Core/state.cpp\0"):
            for mode in ("advisory", "blocking"):
                self.policy["pr_gates"]["changed_lines"] = mode
                (self.root / "test_quality.json").write_text(json.dumps(self.policy))
                if mode == "blocking":
                    with self.assertRaisesRegex(SystemExit, "1 blocking"):
                        quality.main()
                else:
                    quality.main()
                report = (output / "quality.md").read_text(encoding="utf-8")
                self.assertIn("**Blocked**" if mode == "blocking" else "**Passed**", report)
                self.assertIn("5, 6, 9", report)
                self.assertIn("Exercise at least 1 more", report)
                readiness = json.loads((output / "readiness.json").read_bytes())
                self.assertEqual(readiness["changed_lines"]["mode"], mode)
                self.assertTrue(json.loads((output / "sample.json").read_bytes())["gates"]["failed"]["changed_lines"])

    def test_small_empty_and_unmeasured(self):
        self.summary["changed"].update(hit=0, total=9, files={"src.cpp": {"missed": [8]}})
        self.assertIn("review individually", quality.markdown(self.assess()))
        self.assertIn("src.cpp", quality.markdown(self.assess()))
        self.summary["changed"].update(total=0, files={}, unmeasured=["missing.cpp"])
        report = self.assess()
        self.assertIn("no measured executable", quality.markdown(report))
        self.assertIn("missing.cpp", report["warnings"][0])

    def test_module_regression_despite_production_gain(self):
        module = "Implementation/Core"
        self.summary["groups"][module] = {key: {"hit": 40, "total": 100}
                                          for key in ("lines", "functions", "branches")}
        self.summary["deltas"] = {"Production": {"lines": 2},
                                  module: {"lines": -.501, "functions": -.5, "branches": -1}}
        self.policy["pr_gates"]["module_lines"] = "blocking"
        report = self.assess()
        self.assertEqual(len(report["errors"]), 1)
        self.assertIn("Core lines", report["errors"][0])
        self.assertEqual(len(report["warnings"]), 1)
        self.assertIn("Core branches", report["warnings"][0])
        self.assertIn("41.00% → 40.00%", quality.markdown(report))
        self.assertEqual(report["readiness"]["module_lines"]["failed"], 1)
        self.policy["module_drop_pp"]["overrides"][module] = {"lines": .6}
        self.assertFalse(self.assess()["errors"])
        self.assertIn("Core branches", self.assess()["warnings"][0])

    def test_incompatible_baseline_cannot_block_a_drop(self):
        self.policy["pr_gates"]["production_drop"] = "blocking"
        self.summary.update(comparison="Changed toolchain", deltas={"Production": {"lines": -5}})
        result = self.assess()
        self.assertFalse(result["errors"])
        self.assertIsNone(result["delta"])
        self.assertEqual(result["readiness"]["production_drop"]["evaluated"], 0)
        self.assertIn("Changed toolchain", result["warnings"])

    def test_gate_scope_excludes_small_diffs_and_noncritical_changes(self):
        self.summary["changed"].update(hit=0, total=9, unmeasured=["missing.cpp"])
        self.policy["pr_gates"]["critical_tests"] = "blocking"
        self.policy["pr_gates"]["changed_lines"] = "blocking"
        report = self.assess()
        self.assertFalse(report["errors"])
        for key in ("critical_tests", "changed_lines"):
            self.assertEqual(report["readiness"][key]["evaluated"], 0)
        self.policy["pr_gates"]["unmeasured"] = "blocking"
        self.assertEqual(len(self.assess()["errors"]), 1)
        self.assertEqual(len(self.assess("Implementation/Core/amc_statesignal.cpp\0")["errors"]), 3)

    def test_corrupt_inputs_do_not_contribute_to_gate_history(self):
        self.summary["base"] = "stale"
        result = self.assess()
        self.assertTrue(result["errors"])
        self.assertNotIn("gates", result["sample"])
        self.assertIn("Blocked", quality.markdown(result))
        self.summary["base"] = "old"
        self.summary["deltas"]["Production"]["lines"] = float("nan")
        self.assertIn("Invalid coverage delta", self.assess()["errors"][0])

    def test_policy_rejects_misspelled_modes_and_bad_limits(self):
        for edit in (lambda p: p.update(enforce=True),
                     lambda p: p["pr_gates"].update(module_lines="block"),
                     lambda p: p["pr_gates"].pop("production_drop"),
                     lambda p: p["module_drop_pp"]["default"].update(lines=-1),
                     lambda p: p["module_drop_pp"]["overrides"].update({"Core": {"lines": 1}}),
                     lambda p: p["timing"].update(prior_runs=0)):
            policy = quality.load_policy()
            edit(policy)
            with self.assertRaises(ValueError):
                validate_policy(policy)

    def test_broken_capture_and_failed_job_block(self):
        self.summary["errors"] = ["Missing instrumentation"]
        self.assertEqual(len(self.assess(jobs={"client": {"result": "failure"}})["errors"]), 2)
        self.summary["errors"] = []
        self.summary["base"] = "stale"
        self.assertIn("stale", self.assess()["errors"][0])
        self.summary["revision"] = "other"
        self.assertIn("revision", self.assess()["errors"][0])

    def test_critical_review(self):
        diff = "Implementation/Core/amc_statemachineinstance.cpp\0"
        self.assertEqual(len(self.assess(diff)["warnings"]), 2)
        self.pr["pull_request"]["body"] = "Positive test: StateControl/Step\r\nNegative test: StateControl/Step"
        self.assertEqual(len(self.assess(diff)["warnings"]), 1)
        cases = {CASE: ["pass", .2], CASE + "Bad": ["pass", .1]}
        warnings = []
        quality.critical_review([diff[:-1]], self.pr["pull_request"]["body"] + "Bad",
                                cases, set(), self.policy, warnings)
        self.assertEqual(warnings, [])

    def test_summary_inventory_must_match_junit(self):
        self.summary["tests"]["mandatory"] = ["StateControl/Other"]
        self.assertIn("instrumented test inventory", self.assess()["errors"][0])

    def test_empty_instrumentation_blocks_even_without_capture_errors(self):
        self.summary["groups"]["Production"]["branches"] = {"hit": 0, "total": 0}
        self.assertIn("instrumentation", self.assess()["errors"][0])

    def test_new_registration_prompts_review(self):
        self.required.remove(CASE)
        report = self.assess()
        self.assertFalse(report["errors"])
        self.assertIn("observed-tests.txt", report["warnings"][0])

    def test_missing_empty_duplicate_and_filtered(self):
        path = self.root / quality.REPORTS["unit"]
        original = path.read_text()
        path.unlink()
        self.assertTrue(self.assess()["errors"])
        for invalid in ("<bad", "<testsuite/>", original.replace('tests="1"', 'tests="0"'),
                        original.replace("<testsuite ", '<testsuite filtered="true" '),
                        original.replace("0.05", "nan"), original.replace("/>", '/><testcase name="Step" '
                                                                           'classname="StateControl"/>')):
            path.write_text(invalid)
            result = self.assess()
            self.assertTrue(result["errors"])
            self.assertFalse(result["sample"]["complete"])

    def test_client_failure_and_skip_are_visible(self):
        path = self.root / quality.REPORTS["core"]
        original = path.read_text()
        for tag in ("failure", "error", "skipped"):
            path.write_text(original.replace("/>", f"><{tag}/></testcase>"))
            result = self.assess()
            self.assertTrue(result["errors"])
            self.assertEqual(result["sample"]["cases"]["core/StateControl/Step"][0], tag)
            self.assertEqual(result["reliability"]["failed"], int(tag != "skipped"))
            self.assertEqual(result["sample"]["complete"], tag != "skipped")

    def test_downgrade_and_changed_registration(self):
        path = self.root / quality.REPORTS["unit"]
        path.write_text(path.read_text().replace("mandatory", "optional"))
        result = self.assess()
        self.assertIn("downgraded", result["errors"][0])
        self.assertFalse(result["sample"]["complete"])
        self.assertIn("inventories", result["errors"][1])

    def test_optional_failure_visible_but_setup_and_skip_block(self):
        cases = {CASE: ["failure", 1], "coverage/StateControl/Step": ["pass", 2]}
        problems, warnings = [], []
        quality.check_results(cases, set(cases), set(), problems, warnings)
        self.assertEqual(problems, [])
        self.assertIn(CASE, warnings[0])
        for status in ("error", "skipped"):
            cases[CASE][0] = status
            quality.check_results(cases, set(cases), set(), problems, warnings)
        self.assertEqual(len(problems), 2)

    def test_quarantine_requires_optional_case_and_bounded_ownership(self):
        valid = dict(case=CASE, owner="Control", issue="#123", start="2026-12-28", expires="2027-01-11")
        problems, warnings = [], []
        quality.check_quarantines([valid], {CASE}, NOW.date(), problems, warnings)
        self.assertFalse(problems)
        self.assertIn("Control", warnings[0])
        for change in (dict(owner=" "), dict(issue=""), dict(expires="2027-01-12"),
                       dict(expires="2026-12-28"), dict(case="unit/Other/Test")):
            errors = []
            quality.check_quarantines([{**valid, **change}], {CASE}, NOW.date(), errors, [])
            self.assertTrue(errors)


class HistoryTests(unittest.TestCase):
    def test_readiness_requires_comparable_first_attempts_in_separate_weeks(self):
        policy = quality.load_policy()
        evidence = gate_sample(policy, {}, {"module_lines": ["drop"]})
        rows = [dict(sample(run=i), started=(NOW - timedelta(days=i)).isoformat(), gates=evidence)
                for i in (0, 1, 7, 14, 21, 28)]
        rows.extend([dict(sample(31), pr=False, gates=evidence), dict(sample(32), complete=False, gates=evidence),
                     dict(sample(33, attempt=2), gates=evidence), sample(34), rows[0], dict(sample(35), gates=42)])
        stats = readiness(rows, NOW, policy, evidence["series"])
        self.assertEqual(stats["module_lines"]["evaluated"], 5)
        self.assertEqual(stats["module_lines"]["failed"], 5)
        self.assertEqual(stats["module_lines"]["weeks"], 4)
        self.assertEqual(stats["module_functions"]["weeks"], 0)
        self.assertEqual(stats["module_lines"]["mode"], policy["pr_gates"]["module_lines"])
        policy["module_drop_pp"]["default"]["lines"] += .25
        series = gate_sample(policy, {}, {})["series"]
        self.assertEqual(readiness(rows, NOW, policy, series)["module_lines"]["evaluated"], 0)

    def test_timing_windows_are_ordered_and_ignore_retries_and_partial_runs(self):
        timing = quality.load_policy()["timing"]
        rows = [dict(sample(run=i, seconds=t), started=(NOW - timedelta(hours=12-i)).isoformat())
                for i, t in enumerate([1, 1, 1, 1, 1, 1, 1.5, 2])]
        rows.extend([dict(sample(8, seconds=0), complete=False), sample(run=7, attempt=2, seconds=0)])
        stats = history.reliability(list(reversed(rows)), NOW, timing)
        self.assertEqual(stats["regressions"], [{"case": CASE, "before": 1, "after": 1.5}])
        rows[6]["cases"][CASE][1] = 1.49
        self.assertFalse(history.reliability(rows, NOW, timing)["regressions"])

    def test_recurring_simulation_failures_keep_recovered_cases(self):
        key = "manufacturing/manufacturing/ResumeJob"
        rows = [dict(sample(run=i), cases={key: ["failure", 1]}) for i in (1, 2)]
        rows.append(dict(sample(attempt=2), cases={key: ["pass", 1]}))
        stats = history.reliability(rows, NOW)
        self.assertEqual(stats["recurring"], [key])
        self.assertEqual(stats["cases"][key]["recovered"], 1)
        self.assertTrue(stats["cases"][key]["intermittent"])

    def test_failed_first_attempt_survives_multiple_reruns(self):
        rows = [sample(status="failure"), sample(attempt=2), sample(attempt=3), sample(run=2)]
        stats = history.reliability(rows, NOW)
        self.assertEqual(stats["runs"], 2)
        case = stats["cases"][CASE]
        self.assertEqual(case["failure_rate"], .5)
        self.assertEqual(case["recovered"], 1)
        self.assertTrue(case["intermittent"])
        self.assertEqual(len(stats["calibration"]), 2)

    def test_partial_runs_and_missing_first_attempt(self):
        old = sample(run=3)
        old["started"] = (NOW - timedelta(days=29)).isoformat()
        stats = history.reliability([old, sample(run=2, attempt=2), sample(status="skipped")], NOW)
        self.assertEqual(stats["runs"], 1)
        self.assertEqual(stats["executed"], 0)

    def test_nearest_rank_p95_and_separate_instrumented_cases(self):
        rows = [sample(run=i, seconds=i) for i in range(1, 21)]
        rows[-1]["cases"]["coverage/StateControl/Step"] = ["pass", 100]
        stats = history.reliability(rows, NOW)
        self.assertEqual(stats["pr_p95_seconds"], 19)
        self.assertEqual(stats["cases"][CASE]["p95_seconds"], 19)
        self.assertEqual(stats["cases"]["coverage/StateControl/Step"]["p95_seconds"], 100)

    def test_history_reader_preserves_same_run_and_ignores_other_workflows(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "test-quality-1"
            path.mkdir()
            (path / "sample.json").write_text(json.dumps(sample(status="failure")))
            buffer = BytesIO()
            with ZipFile(buffer, "w") as archive:
                archive.writestr("sample.json", json.dumps(sample(run=2)))
            runs = [{"id": 2, "event": "push", "created_at": NOW.isoformat()}]
            artifact = {"name": "test-quality-1", "workflow_run": {"id": 2}, "expired": False,
                        "id": 33, "size_in_bytes": 1000}
            artifacts = [artifact, {**artifact, "workflow_run": {"id": 3}}, {**artifact, "expired": True}]
            replies = [json.dumps({"workflow_runs": runs}), json.dumps({"artifacts": artifacts}), buffer.getvalue()]
            with patch.object(history, "api", side_effect=replies):
                samples = history.collect_history(Path(temp), 1, 2, NOW, [])
            self.assertEqual(len(samples), 2)
            self.assertFalse(samples[1]["pr"])
            self.assertEqual(history.reliability(samples + [sample(attempt=2)], NOW)["recovered"], 1)

    def test_no_history_access_preserves_current_run(self):
        with tempfile.TemporaryDirectory() as temp, patch.object(history, "api", side_effect=OSError):
            warnings = []
            self.assertEqual(history.collect_history(Path(temp), 1, 2, NOW, warnings), [])
            self.assertEqual(len(warnings), 2)

    def test_missing_local_first_attempt_is_retrieved_from_actions(self):
        buffer = BytesIO()
        with ZipFile(buffer, "w") as archive:
            archive.writestr("sample.json", json.dumps(sample(status="failure")))
        runs = [{"id": 1, "event": "pull_request", "created_at": NOW.isoformat()}]
        artifact = {"name": "test-quality-1", "workflow_run": {"id": 1}, "expired": False,
                    "id": 33, "size_in_bytes": 1000}
        replies = [json.dumps({"workflow_runs": runs}), json.dumps({"artifacts": [artifact]}), buffer.getvalue()]
        warnings = []
        with tempfile.TemporaryDirectory() as temp, patch.object(history, "api", side_effect=replies):
            samples = history.collect_history(Path(temp), 1, 2, NOW, warnings)
        self.assertEqual(warnings, [])
        self.assertEqual(history.reliability(samples + [sample(attempt=2)], NOW)["recovered"], 1)

    def test_history_time_budget_is_advisory(self):
        with tempfile.TemporaryDirectory() as temp, patch.object(history, "monotonic", side_effect=[0, 181]), \
                patch.object(history, "api", return_value='{"workflow_runs": []}') as api:
            warnings = []
            self.assertEqual(history.collect_history(Path(temp), 1, 1, NOW, warnings), [])
            self.assertEqual(api.call_count, 1)
            self.assertEqual(len(warnings), 1)

    def test_bad_history_rejected_and_public_fields_allowlisted(self):
        with self.assertRaises(ValueError):
            history.validate(sample(seconds=-1), 1, 1)
        with self.assertRaises(ValueError):
            history.validate(sample(), 1, 2)
        row = history.reliability([sample()], NOW)["history"][0]
        self.assertEqual(public_runs([{**row, "private": "hidden"}]), [row])
        with self.assertRaises(ValueError):
            public_runs([{**row, "recovered": 9}])
        with self.assertRaises(ValueError):
            public_runs([row, row])


if __name__ == "__main__":
    unittest.main()
