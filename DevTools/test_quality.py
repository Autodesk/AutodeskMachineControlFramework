"""Assess CI artifacts without running tests or changing their exit codes."""

import argparse
from datetime import date, datetime, timedelta, timezone
from fnmatch import fnmatchcase
import html
import json
import math
import os
from pathlib import Path
import re
import subprocess
import xml.etree.ElementTree as ET

from test_history import collect_history, reliability
from quality_gates import coverage_findings, gate_sample, readiness, validate_policy

HERE = Path(__file__).parent
REPORTS = {
    "unit": "unit-tests/unit-tests.xml",
    "coverage": "coverage-unit-tests/unit-tests.xml",
    "runner": "unit-runner-tests/runner-tests.xml",
    "system": "integration-report/system-tests-1.xml",
    "manufacturing": "integration-report/system-tests-2.xml",
    "controls": "integration-report/runner-tests.xml",
    "sdk": "sdk-tests/sdk-tests.xml",
    "core": "client-tests/client-tests.xml",
    "svelte": "client-svelte/client-tests.xml",
}


def check(condition, message):
    if not condition:
        raise ValueError(message)


def parse_junit(path, suite):
    root = ET.parse(path).getroot()
    native = suite not in ("core", "svelte")
    check(root.tag == ("testsuite" if native else "testsuites"), "wrong JUnit root")
    check(root.get("filtered", "false") == "false", "filtered run")
    cases, optional = {}, set()
    for case in root.iter("testcase"):
        group, name = case.get("classname"), case.get("name")
        check(group and name, "missing case identity")
        key = f"{suite}/{group}/{name}"
        check(key not in cases, f"duplicate case {key}")
        status = next((tag for tag in ("error", "failure", "skipped") if case.find(tag) is not None), "pass")
        seconds = float(case.get("time", "0" if status in ("error", "skipped") else "nan"))
        check(math.isfinite(seconds) and seconds >= 0, f"invalid timing for {key}")
        if suite in ("unit", "coverage") and status != "error":
            check(case.get("category") in ("mandatory", "optional"), f"missing category for {key}")
            if case.get("category") == "optional":
                optional.add(key)
        cases[key] = [status, seconds]
    check(cases, "empty suite")
    if native:
        check(int(root.get("tests", -1)) == len(cases), "incorrect case count")
        for tag, field in (("error", "errors"), ("failure", "failures"), ("skipped", "skipped")):
            check(int(root.get(field, -1)) == sum(row[0] == tag for row in cases.values()),
                  f"incorrect {field} count")
    return cases, optional


def inventory(folder, problems):
    cases, optional = {}, set()
    for suite, file in REPORTS.items():
        try:
            rows, soft = parse_junit(folder / file, suite)
            cases.update(rows)
            optional.update(soft)
        except (OSError, ValueError, ET.ParseError) as error:
            problems.append(f"{suite} report unavailable or invalid — {error}")
    return cases, optional


def mandatory_cases(cases, optional):
    return {key for key in cases.keys() - optional if not key.startswith("coverage/")}


def check_results(cases, optional, required, problems, warnings):
    observed = mandatory_cases(cases, optional)
    missing = required - observed
    if missing:
        problems.append(f"{len(missing)} required tests missing or downgraded — " + ", ".join(sorted(missing)[:20]))
    if observed - required:
        warnings.append(f"Review {len(observed - required)} new cases in observed-tests.txt for the required inventory")
    regular = {key[5:] for key in cases if key.startswith("unit/")}
    instrumented = {key[9:] for key in cases if key.startswith("coverage/")}
    if not regular or regular != instrumented or any(
            (f"unit/{key}" in optional) != (f"coverage/{key}" in optional) for key in regular):
        problems.append("Regular and instrumented unit inventories or categories differ")
    complete = not problems and len({key.split('/')[0] for key in cases}) == len(REPORTS)
    for key, (status, _) in cases.items():
        if status == "skipped":
            complete = False
        if status != "pass":
            target = warnings if status == "failure" and key in optional else problems
            target.append(f"{key} — {status}")
    return complete


def check_quarantines(entries, optional, today, problems, warnings):
    seen = set()
    for entry in entries:
        try:
            key = entry["case"]
            check(key in optional and key.startswith("unit/"), "only an existing optional unit case can be monitored")
            check(key not in seen, "duplicate quarantine")
            seen.add(key)
            check(entry["owner"].strip() and re.fullmatch(r"#[1-9]\d*", entry["issue"]), "owner and issue required")
            start, end = date.fromisoformat(entry["start"]), date.fromisoformat(entry["expires"])
            check(start <= today < end and end - start <= timedelta(days=14), "expired, future or longer than 14 days")
            warnings.append(f"Quarantine {key} · {entry['owner']} · {entry['issue']} · expires {end}")
        except (KeyError, TypeError, ValueError, AttributeError) as error:
            problems.append(f"Invalid quarantine {entry} — {error}")


def assess_coverage(summary, revision, policy, problems):
    check(summary["revision"] == revision and summary["scope"] == "unit", "wrong coverage revision or scope")
    check(not summary["dirty"] and summary["test_exit"] == 0, "dirty or failing coverage capture")
    for metric in ("lines", "branches"):
        counts = summary["groups"]["Production"][metric]
        check(counts["total"] > 0 and 0 <= counts["hit"] <= counts["total"],
              f"Missing or invalid production {metric} instrumentation")
    problems.extend(summary["errors"])
    return coverage_findings(summary, policy)


def critical_review(paths, body, cases, optional, policy, advisories):
    critical = sorted(p for p in paths if any(fnmatchcase(p, pat) for pat in policy["critical_paths"]))
    if not critical:
        return []
    evidence = []
    for kind in ("Positive", "Negative"):
        match = re.search(rf"^{kind} test:[ \t]*([^\s]+)[ \t]*\r?$", body, re.MULTILINE | re.IGNORECASE)
        name = "unit/" + match[1] if match else ""
        if name in optional or cases.get(name, [None])[0] != "pass" or name in evidence:
            advisories.append(f"Add a distinct passing mandatory case as ‘{kind} test: Group/Case’ in the PR description.")
        else:
            evidence.append(name)
    return critical + ["Cited mandatory case " + key for key in evidence]


def load_policy():
    policy = json.loads((HERE / "test_quality.json").read_text(encoding="utf-8"))
    validate_policy(policy)
    check(type(policy["min_changed_lines"]) is int
          and policy["min_changed_lines"] > 0 and 0 < policy["changed_percent"] <= 100
          and 0 <= policy["max_drop_pp"] <= 100 and 0 < policy["slow_seconds"] < math.inf
          and isinstance(policy["quarantines"], list) and policy["critical_paths"], "Invalid test quality policy")
    return policy


def clean(text):
    return html.escape(" ".join(str(text).split())).translate(str.maketrans({
        "|": "&#124;", "`": "&#96;", "[": "&#91;", "]": "&#93;"}))


def coverage_tables(result):
    rows = ["", "### PR gates", "", "| Check | PR mode | This run | Flagged PR runs | Weeks sampled |",
            "|---|---|---|---:|---:|"]
    for key, gate in result["readiness"].items():
        issues = result["findings"].get(key)
        status = "N/A" if issues is None else "Pass"
        if issues:
            status = "Block" if result["sample"]["pr"] and gate["mode"] == "blocking" else "Review"
        rows.append(f"| {gate['label']} | {gate['mode']} | {status} | {gate['failed']} / {gate['evaluated']} "
                    f"| {gate['weeks']} / 4 |")
    rows.extend(["", "Each week counts once when a complete PR first attempt evaluated the check under matching "
                 "settings. Review the findings before changing any mode.", "", "### Production coverage", "",
                 "| Scope | Lines | Functions | Branches |", "|---|---:|---:|---:|"])

    def movement(cell):
        if not cell or cell["current"] is None:
            return "N/A"
        after, delta = cell["current"], cell["delta"]
        if delta is None:
            return f"{after:.2f}%"
        return f"{after - delta:.2f}% → {after:.2f}% ({delta:+.3f} pp)"

    comparisons = result["comparisons"]
    for name in sorted(comparisons, key=lambda n: (n != "Production", n)):
        cells = [movement(comparisons[name].get(k)) for k in ("lines", "functions", "branches")]
        rows.append("| " + clean(name) + " | " + " | ".join(cells) + " |")
    rows.extend(["", "Arrows show comparable baseline → current. A single percentage has no comparable baseline."])
    changed = result["changed"]
    if changed and changed["files"]:
        rows.extend(["", "### Changed files", "", "| File | Covered changes | Missed lines |", "|---|---:|---|"])
        files = sorted(changed["files"].items(), key=lambda row: -len(row[1]["missed"]))
        for path, data in files[:25]:
            missed = ", ".join(map(str, data["missed"]))
            rows.append(f"| {clean(path)} | {data.get('hit', 0)}/{data.get('total', 0)} | {clean(missed)[:300] or '—'} |")
    return rows


def markdown(result):
    policy, stats = result["policy"], result["reliability"]
    current = result["sample"]
    changed, delta = result["changed"], result["delta"]
    change = "N/A · no diff available"
    if changed:
        total, hit = changed["total"], changed["hit"]
        change = f"{hit}/{total} ({hit / total:.1%})" if total else "N/A · no measured executable changes"
        if 0 < total < policy["min_changed_lines"]:
            change += " · review individually"
    movement = f"{delta:+.3f} pp" if delta is not None else "N/A · no comparable baseline"
    duration = f"{stats['pr_p95_seconds']} s" if stats["pr_p95_seconds"] is not None else "N/A"
    eligible = [row for row in stats["calibration"] if row["total"] >= policy["min_changed_lines"]]
    below = sum(row["hit"] * 100 < policy["changed_percent"] * row["total"] for row in eligible)
    rows = ["## AMCF test quality", "",
            f"**{'Blocked' if result['errors'] else 'Passed'}** · "
            f"attempt {current['attempt']} · {len(current['cases'])} case results across all suites",
            "", "| Check | Result |", "|---|---|", f"| Changed production lines | {change} |",
            f"| Production line change | {movement} |",
            f"| Optional unit cases | {len(result['optional'])} |",
            f"| First-attempt failures | {stats['failed']} of {stats['executed']} case executions |",
            f"| Recovered on retry | {stats['recovered']} |",
            f"| PR time to assessment, p95 | {duration} |",
            f"| PRs below {policy['changed_percent']}% on ≥ {policy['min_changed_lines']} changed lines "
            f"| {below} of {len(eligible)} measured first attempts |", "",
            f"History covers {stats['runs']} observed first attempts in 28 days. "
            "Missing reports, skipped cases and retries do not enter the failure rate."]
    rows.extend(coverage_tables(result))
    for name in ("errors", "warnings", "critical", "optional"):
        items = result[name]
        if items:
            rows.extend(["", f"### {name.title()} ({len(items)})"])
            rows.extend("- " + clean(item)[:500] for item in items[:25])
    if result["critical"]:
        rows.append("Review both outcomes and verify the cited assertions exercise the changed decisions.")
    if stats["regressions"]:
        rows.extend(["", "### Sustained slowdowns", "", "| Case | Earlier median | Recent median |", "|---|---:|---:|"])
        for item in stats["regressions"][:20]:
            rows.append(f"| {clean(item['case'])} | {item['before']:.3f} s | {item['after']:.3f} s |")
    if stats["recurring"]:
        rows.extend(["", "### Recurring failures", ""])
        for key in stats["recurring"][:20]:
            rows.append(f"- {clean(key)} failed on {stats['cases'][key]['failed']} first attempts.")
    rows.extend(["", "### Slowest cases on this attempt", "", "| Case | Seconds | Historical p95 |",
                 "|---|---:|---:|"])
    slow = sorted(current["cases"].items(), key=lambda entry: -entry[1][1])[:10]
    for key, (_, seconds) in slow:
        previous = stats["cases"].get(key, {}).get("p95_seconds")
        p95 = f"{previous:.3f}" if previous is not None else "N/A"
        rows.append(f"| {clean(key)} | {seconds:.3f} | {p95} |")
    rows.extend(["", "### Cases with first-attempt failures", ""])
    failures = [(key, case) for key, case in stats["cases"].items() if case["failed"]]
    for key, case in sorted(failures, key=lambda row: -row[1]["failed"])[:20]:
        flag = " · intermittent" if case["intermittent"] else ""
        rows.append(f"- {clean(key)} · {case['failed']}/{case['executed']} failed{flag} · "
                    f"{case['recovered']} recovered on retry")
    if not failures:
        rows.append("No first-attempt failures observed.")
    rows.append("\nSee the test-quality artifact for individual timings, evidence and full diagnostics.")
    return "\n".join(rows) + "\n"


def assess(folder, policy, required, revision, run, attempt, now, event, jobs, history, warnings, started):
    problems, findings, comparisons, summary = [], {}, {}, {}
    cases, optional = inventory(folder, problems)
    complete = check_results(cases, optional, required, problems, warnings)
    check_quarantines(policy["quarantines"], optional, now.date(), problems, warnings)
    for job, result in jobs.items():
        if result["result"] != "success":
            problems.append(f"Required job {job} — {result['result']}")
    changed = delta = None
    critical, missed = [], []
    pr = event.get("pull_request")
    try:
        summary = json.loads((folder / "coverage-report/coverage-summary.json").read_bytes())
        findings, comparisons = assess_coverage(summary, revision, policy, problems)
        changed = summary.get("changed")
        delta = comparisons["Production"]["lines"]["delta"]
        tests = summary["tests"]
        check(tests["complete"] is True and tests["filtered"] is False
              and sorted(tests["mandatory"]) == sorted(key[9:] for key in cases.keys() - optional
                                                       if key.startswith("coverage/")),
              "Coverage summary does not match the instrumented test inventory")
        if changed:
            missed = [f"{path} · {', '.join(map(str, data['missed']))}"
                      for path, data in changed["files"].items() if data["missed"]]
        if delta is None:
            warnings.append(summary.get("comparison") or "Comparable production baseline unavailable")
        if pr:
            check(summary.get("base") == pr["base"]["sha"] and changed is not None, "missing or stale PR diff")
            paths = subprocess.check_output(["git", "diff", "--name-only", "-z", summary["base"], revision, "--"],
                                            encoding="utf-8").split("\0")
            missing = []
            critical = critical_review(paths, pr.get("body") or "", cases, optional, policy, missing)
            if critical:
                findings["critical_tests"] = missing
    except (OSError, KeyError, TypeError, ValueError, AttributeError, subprocess.SubprocessError) as error:
        problems.append(f"Invalid coverage or PR inputs — {error}")
        summary, findings, comparisons, changed, delta = {}, {}, {}, None, None

    evidence = gate_sample(policy, summary, findings)
    sample = {"schema": 1, "run": run, "attempt": attempt, "revision": revision, "started": (started or now).isoformat(),
              "seconds": max(0, round((now - started).total_seconds())) if started else None, "pr": bool(pr),
              "complete": complete,
              "cases": cases, "changed": {k: changed[k] for k in ("hit", "total")} if changed and not problems else None}
    if pr and complete and not problems:
        sample["gates"] = evidence
    for key, messages in findings.items():
        target = problems if pr and policy["pr_gates"][key] == "blocking" else warnings
        target.extend(messages)
    stats = reliability(history + [sample], now, policy["timing"])
    calibration = readiness(history + [sample], now, policy, evidence["series"])
    if stats["regressions"]:
        warnings.append(f"{len(stats['regressions'])} cases show sustained slowdowns. Review the timing table.")
    if stats["recurring"]:
        simulations = sum(k.startswith(("manufacturing/", "system/", "sdk/")) for k in stats["recurring"])
        warnings.append(f"{len(stats['recurring'])} cases failed repeatedly, including {simulations} simulation cases.")
    for key, (_, seconds) in cases.items():
        if seconds >= policy["slow_seconds"]:
            warnings.append(f"Slow case {key} · {seconds:.3f} s")
    if stats["recovered"]:
        warnings.append(f"{stats['recovered']} first-attempt failures passed on a retry in the observed window")
    return {"sample": sample, "errors": problems, "warnings": warnings, "policy": policy,
            "readiness": calibration, "findings": findings, "comparisons": comparisons,
            "changed": changed, "delta": delta, "critical": critical, "missed": missed,
            "optional": sorted(key for key in optional if key.startswith("unit/")), "reliability": stats}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reports", type=Path, help="Parent of the downloaded artifact directories")
    parser.add_argument("output", type=Path)
    parser.add_argument("--github", action="store_true", help="Read workflow metadata and recent artifacts through gh")
    parser.add_argument("--revision", help="Expected coverage revision for offline checks")
    args = parser.parse_args()
    policy = load_policy()
    required = set((HERE / "required_tests.txt").read_text(encoding="utf-8").splitlines())
    check(required and all(required), "No required test inventory")
    now = datetime.now(timezone.utc)
    warnings, history = [], []
    if args.github:
        env = os.environ
        run, attempt = int(env["GITHUB_RUN_ID"]), int(env["GITHUB_RUN_ATTEMPT"])
        revision = env["GITHUB_SHA"]
        event = json.loads(Path(env["GITHUB_EVENT_PATH"]).read_bytes())
        jobs = json.loads(env["QUALITY_NEEDS"])
        start = datetime.fromisoformat(env["QUALITY_STARTED"].replace("Z", "+00:00")) if env.get("QUALITY_STARTED") else None
        if not start:
            warnings.append("Workflow start time unavailable. Duration excluded from p95.")
        history = collect_history(args.reports, run, attempt, now, warnings)
    else:
        run, attempt, event, jobs, start = 0, 1, {}, {}, None
        revision = args.revision or subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    report = assess(args.reports, policy, required, revision, run, attempt, now, event, jobs, history, warnings, start)
    args.output.mkdir(parents=True, exist_ok=True)
    for name, value in (("sample", report["sample"]), ("quality", report),
                        ("readiness", report["readiness"]),
                        ("reliability", report["reliability"]["history"])):
        (args.output / (name + ".json")).write_text(json.dumps(value, sort_keys=True) + "\n", encoding="utf-8")
    observed = mandatory_cases(report["sample"]["cases"], set(report["optional"]))
    (args.output / "observed-tests.txt").write_text("".join(key + "\n" for key in sorted(observed)), encoding="utf-8")
    (args.output / "quality.md").write_text(markdown(report), encoding="utf-8")
    if report["warnings"]:
        print(f"::warning::{len(report['warnings'])} test quality findings. See the job summary.")
    if report["errors"]:
        raise SystemExit(f"{len(report['errors'])} blocking test quality findings. See the job summary.")


if __name__ == "__main__":
    main()
