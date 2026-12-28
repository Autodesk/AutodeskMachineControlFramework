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


def assess_coverage(summary, revision, policy, problems, advisories):
    check(summary["revision"] == revision and summary["scope"] == "unit", "wrong coverage revision or scope")
    check(not summary["dirty"] and summary["test_exit"] == 0, "dirty or failing coverage capture")
    for metric in ("lines", "branches"):
        counts = summary["groups"]["Production"][metric]
        check(counts["total"] > 0 and 0 <= counts["hit"] <= counts["total"],
              f"Missing or invalid production {metric} instrumentation")
    problems.extend(summary["errors"])
    changed = summary.get("changed")
    if changed:
        hit, total = changed["hit"], changed["total"]
        check(0 <= hit <= total, "invalid changed-line counts")
        if total >= policy["min_changed_lines"] and hit * 100 < policy["changed_percent"] * total:
            advisories.append(f"Changed-line coverage {hit}/{total} is below {policy['changed_percent']}%")
        if changed["unmeasured"]:
            advisories.append("Review changed files outside the trace — " + ", ".join(changed["unmeasured"][:20]))
    # Only the existing same-toolchain, same-scope comparison can supply deltas.
    delta = summary["deltas"].get("Production", {}).get("lines")
    if delta is not None and delta < -policy["max_drop_pp"]:
        advisories.append(f"Production line coverage fell by {-delta:.3f} percentage points")
    return changed, delta


def critical_review(paths, body, cases, optional, policy, advisories):
    critical = sorted(p for p in paths if any(fnmatchcase(p, pat) for pat in policy["critical_paths"]))
    if not critical:
        return []
    evidence = []
    for kind in ("Positive", "Negative"):
        match = re.search(rf"^{kind} test:[ \t]*([^\s]+)[ \t]*\r?$", body, re.MULTILINE | re.IGNORECASE)
        name = "unit/" + match[1] if match else ""
        if name in optional or cases.get(name, [None])[0] != "pass" or name in evidence:
            advisories.append(f"Critical change needs a distinct passing {kind.lower()} test in the PR description")
        else:
            evidence.append(name)
    return critical + ["Cited mandatory case " + key for key in evidence]


def load_policy():
    policy = json.loads((HERE / "test_quality.json").read_text(encoding="utf-8"))
    check(type(policy["enforce"]) is bool and type(policy["min_changed_lines"]) is int
          and policy["min_changed_lines"] > 0 and 0 < policy["changed_percent"] <= 100
          and 0 <= policy["max_drop_pp"] <= 100 and 0 < policy["slow_seconds"] < math.inf
          and isinstance(policy["quarantines"], list) and policy["critical_paths"], "Invalid test quality policy")
    return policy


def clean(text):
    return html.escape(" ".join(str(text).split())).translate(str.maketrans({
        "|": "&#124;", "`": "&#96;", "[": "&#91;", "]": "&#93;"}))


def markdown(result):
    policy, stats = result["policy"], result["reliability"]
    current = result["sample"]
    mode = "enforced" if result["enforced"] else "advisory"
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
            f"**{'Blocked' if result['errors'] else 'Passed'}** · coverage thresholds {mode} · "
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
    for name in ("errors", "warnings", "critical", "missed", "optional"):
        items = result[name]
        if items:
            rows.extend(["", f"### {name.title()} ({len(items)})"])
            rows.extend("- " + clean(item)[:500] for item in items[:25])
    if result["critical"]:
        rows.append("Review both outcomes and verify the cited assertions exercise the changed decisions.")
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
    problems, advisories = [], []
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
        changed, delta = assess_coverage(summary, revision, policy, problems, advisories)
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
            critical = critical_review(paths, pr.get("body") or "", cases, optional, policy, advisories)
    except (OSError, KeyError, TypeError, ValueError, AttributeError, subprocess.SubprocessError) as error:
        problems.append(f"Invalid coverage or PR inputs — {error}")

    enforced = bool(pr and policy["enforce"])
    sample = {"schema": 1, "run": run, "attempt": attempt, "revision": revision, "started": (started or now).isoformat(),
              "seconds": max(0, round((now - started).total_seconds())) if started else None, "pr": bool(pr),
              "complete": complete,
              "cases": cases, "changed": {k: changed[k] for k in ("hit", "total")} if changed and not problems else None}
    (problems if enforced else warnings).extend(advisories)
    stats = reliability(history + [sample], now)
    for key, (_, seconds) in cases.items():
        if seconds >= policy["slow_seconds"]:
            warnings.append(f"Slow case {key} · {seconds:.3f} s")
    if stats["recovered"]:
        warnings.append(f"{stats['recovered']} first-attempt failures passed on a retry in the observed window")
    return {"sample": sample, "errors": problems, "warnings": warnings, "policy": policy, "enforced": enforced,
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
