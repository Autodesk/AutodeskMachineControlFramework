#!/usr/bin/env python3
"""Summarize a single AMCF LCOV capture. The raw trace remains the source of truth."""

import argparse
import collections
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import re
import shlex
import subprocess
import xml.etree.ElementTree as ET


METRICS = ("lines", "functions", "branches")
SOURCE_SUFFIXES = {".cpp", ".hpp", ".c", ".h", ".cc", ".cxx", ".inl"}
# This translation unit contains only includes and a using directive.
NO_CODE = {"Implementation/UI/amc_ui_utils.cpp"}
# The old header now contains declarations and an alias. Its only executable
# function, successful(), moved into the shared report used by both runners.
MOVED_TEST_CODE = {
    "Implementation/UnitTest/amc_unittest_framework.hpp": "Implementation/Test/Support/amc_test_report.hpp",
}


def git(root, *args):
    return subprocess.check_output(["git", "-C", root, *args], encoding="utf-8").strip()


def source_path(path):
    # Archived artifacts contain absolute paths from a different machine.
    match = re.search(r"(?:^|/)((?:Implementation|Drivers|Tests)/.+)", path.replace("\\", "/"))
    if not match:
        raise ValueError(f"Unexpected source outside AMCF coverage scope: {path}")
    return match[1]


def is_test(path):
    return path.startswith(("Implementation/UnitTest/", "Implementation/Test/", "Tests/"))


def counts(values):
    return {"hit": sum(values), "total": len(values)}


def read_trace(trace, output):
    files = {}
    lines = {}
    if trace.resolve() in {(output / name).resolve() for name in ("production.info", "tests.info")}:
        raise ValueError("Choose a separate output directory for a split input trace")
    with (output / "production.info").open("w", encoding="utf-8") as production, \
            (output / "tests.info").open("w", encoding="utf-8") as tests:
        for record in trace.read_text(encoding="utf-8").split("end_of_record"):
            if not record.strip():
                continue
            fields = collections.defaultdict(list)
            for row in record.strip().splitlines():
                key, _, value = row.partition(":")
                fields[key].append(value)
            if len(fields["SF"]) != 1:
                raise ValueError("Expected one SF path per LCOV record")
            path = source_path(fields["SF"][0])
            if path in files:
                raise ValueError(f"Multiple records for {path}. Merge traces with lcov first.")
            hits = {}
            for entry in fields["DA"]:
                number, count, *_ = entry.split(",")
                hits[int(number)] = int(count) > 0
            lines[path] = hits
            # genhtml counts function names (including aliases), not FNL locations.
            functions = [int(item.split(",", 2)[1]) > 0 for item in fields["FNA"]]
            functions += [int(item.split(",", 1)[0]) > 0 for item in fields["FNDA"]]
            branches = [item.rsplit(",", 1)[1] for item in fields["BRDA"]]
            files[path] = {
                "lines": counts(hits.values()),
                "functions": counts(functions),
                "branches": counts([taken != "-" and int(taken) > 0 for taken in branches]),
            }
            for key, actual in (("LF", len(hits)), ("LH", sum(hits.values()))):
                if fields[key] and int(fields[key][0]) != actual:
                    raise ValueError(f"{path}: {key} does not match DA records")
            stream = tests if is_test(path) else production
            stream.write(record.strip() + "\nend_of_record\n")
    if not files:
        raise ValueError("Empty LCOV trace")
    return files, lines


def totals(rows):
    return {metric: {key: sum(row[metric][key] for row in rows) for key in ("hit", "total")}
            for metric in METRICS}


def aggregate(files):
    groups = collections.defaultdict(list)
    for path, metrics in files.items():
        groups["Combined"].append(metrics)
        if is_test(path):
            groups["Tests"].append(metrics)
        else:
            groups["Production"].append(metrics)
            groups["/".join(path.split("/")[:2])].append(metrics)
    return {name: totals(rows) for name, rows in sorted(groups.items())}


def changed_lines(root, base, lines):
    # Use new-side hunk ranges so deleted lines and diff context never enter the denominator.
    diff = git(root, "-c", "core.quotePath=false", "diff", "--no-ext-diff", "--no-color",
               "--unified=0", "--find-renames", base, "--", "Implementation", "Drivers")
    changed = collections.defaultdict(set)
    path = None
    for row in diff.splitlines():
        if row.startswith("diff --git "):
            path = None
        elif row.startswith("+++ b/"):
            path = row[6:].rstrip("\t")
        elif path and row.startswith("@@ "):
            match = re.search(r" \+(\d+)(?:,(\d+))? @@", row)
            start, length = int(match[1]), int(match[2] or 1)
            if length and Path(path).suffix in SOURCE_SUFFIXES and not is_test(path):
                changed[path].update(range(start, start + length))
    details = {}
    for path, numbers in sorted(changed.items()):
        if path in lines:
            executable = sorted(numbers.intersection(lines[path]))
            missed = [n for n in executable if not lines[path][n]]
            details[path] = {"hit": len(executable) - len(missed), "total": len(executable), "missed": missed}
    return {"hit": sum(d["hit"] for d in details.values()),
            "total": sum(d["total"] for d in details.values()),
            "files": details, "unmeasured": sorted(changed.keys() - lines.keys())}


def build_metadata(build):
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    compiler = re.search(r"^CMAKE_CXX_COMPILER:[^=]+=(.+)$", cache, re.M)[1]
    commands = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    unit = [entry for entry in commands if "CMakeFiles/amc_unittest.dir/" in entry["command"]]
    expected = {source_path(item["file"]) for item in unit
                if "/Implementation/" in item["file"] and item["file"].endswith(".cpp")}
    flags = shlex.split((unit or commands)[0]["command"])
    return {
        "os": platform.freedesktop_os_release()["PRETTY_NAME"],
        "arch": platform.machine(),
        "compiler": subprocess.check_output([compiler, "--version"], text=True).splitlines()[0],
        "lcov": subprocess.check_output(["lcov", "--version"], text=True).strip(),
        "flags": [arg for arg in flags if arg.startswith(("-f", "-O", "-g", "--coverage", "-std=", "-D"))
                  and not arg.startswith("-D__GITHASH=")],
    }, expected - NO_CODE


def test_results(path):
    suite = ET.parse(path).getroot()
    cases = suite.findall("testcase")
    return {
        "filtered": suite.get("filtered") == "true",
        "diagnostic": any("seed" in case.attrib or "iteration" in case.attrib for case in cases),
        "total": len(cases),
        "complete": len(cases) == int(suite.get("tests", -1)) and all(
            case.get("name") and case.get("classname") and
            (case.get("category") in {"mandatory", "optional"} or case.find("error") is not None)
            for case in cases),
        "seconds": float(suite.get("time", 0)),
        "failures": len(suite.findall("testcase/failure")),
        "errors": len(suite.findall("testcase/error")),
        "skipped": len(suite.findall("testcase/skipped")),
        "mandatory": sorted(f"{case.get('classname')}/{case.get('name')}" for case in cases
                            if case.get("category") == "mandatory"),
    }


def compare(report, previous, root):
    if not previous:
        return "No baseline artifact available."
    if previous.get("schema") != report["schema"] or not previous.get("eligible"):
        return "Baseline is incomplete or uses another schema."
    if report["base"] and previous["revision"] != report["base"]:
        return "Baseline revision differs from the merge base."
    if any(previous[key] != report[key] for key in ("toolchain", "scope", "filters")):
        return "Toolchain, capture scope or filters changed."
    lost = sorted(previous["files"].keys() - report["files"].keys())
    report["removed"] = lost
    report["added"] = sorted(report["files"].keys() - previous["files"].keys())
    # Keep both inventory changes visible. Accept a reviewed move only on the
    # transition where the replacement first appears with executable code.
    missing = []
    for path in lost:
        if not (root / path).is_file():
            continue
        replacement = MOVED_TEST_CODE.get(path)
        if (replacement in report["added"] and report["files"][replacement]["functions"]["total"] > 0
                and report["files"][replacement]["lines"]["total"] > 0):
            report.setdefault("moved", {})[path] = replacement
        else:
            missing.append(path)
    if missing:
        report["errors"].append("Previously measured sources disappeared: " + ", ".join(missing))
    report["baseline_revision"] = previous["revision"]
    return None


def verify_repeat(report, previous):
    if report["comparison"] or report["revision"] != previous["revision"]:
        report["errors"].append("Repeat verification needs two complete runs of the same revision and toolchain.")
        return
    if report["tests"]["mandatory"] != previous["tests"]["mandatory"]:
        report["errors"].append("Mandatory test inventory changed between clean runs.")
    if report["added"] or report["removed"]:
        report["errors"].append("Instrumented file inventory changed between clean runs.")
    report["variance"] = sorted(path for path in report["files"].keys() & previous["files"].keys()
                                if report["files"][path] != previous["files"][path])


def rate(metric):
    return 100 * metric["hit"] / metric["total"] if metric["total"] else None


def display(metric):
    pct = rate(metric)
    return f"{pct:.1f}% ({metric['hit']:,}/{metric['total']:,})" if pct is not None else "N/A"


def reconcile_html(report, rows):
    # lcov and genhtml both print totals. Only the latter follows this heading.
    output = "\n".join(rows)
    _, heading, summary = output.rpartition("Overall coverage rate:")
    if not heading:
        return
    counts = re.search(r"^\s*functions\.*:.*?\((\d+) of (\d+) functions\)", summary, re.M)
    if not counts:
        return
    html = {"hit": int(counts[1]), "total": int(counts[2])}
    raw = report["groups"]["Combined"]["functions"]
    locations = []
    for path, number in re.findall(
            r"""^genhtml: .*?\(inconsistent\) "([^"]+)":(\d+): function .*?function marked 'hit'""",
            output, re.M):
        locations.append({"file": source_path(path), "line": int(number)})
    report["html_functions"] = html
    report["html_function_adjustments"] = locations
    if html["total"] != raw["total"] or html["hit"] - raw["hit"] != len(locations):
        report["html_function_warning"] = "The genhtml log does not fully explain the difference. See lcov.log."


def markdown(report):
    status = "Eligible baseline" if report["eligible"] else "Diagnostic only"
    body = [f"## AMCF {report['scope']} coverage · {status}", "",
            f"Revision `{report['revision']}`. Coverage percentages are advisory.",
            report["comparison"] or f"Compared with `{report['baseline_revision']}`. Deltas are percentage points."]
    for error in report["errors"]:
        body.append(f"\n**Measurement error** — {error}")
    if report.get("lcov_inconsistencies"):
        body.append(f"\nLCOV logged {report['lcov_inconsistencies']} inconsistencies. See `lcov.log` in the artifact.")
    if "html_functions" in report:
        raw = report["groups"]["Combined"]["functions"]
        html = report["html_functions"]
        adjustments = report["html_function_adjustments"]
        if html != raw or adjustments:
            body.append(f"\n**Combined functions** — raw trace {display(raw)}, genhtml {display(html)}. "
                        "Trends use the raw trace.")
            if adjustments:
                body.append(f"\ngenhtml marked {len(adjustments)} functions hit because their source lines ran.")
                for item in adjustments[:20]:
                    body.append(f"- {item['file']}:{item['line']}")
            if "html_function_warning" in report:
                body.append("\n**Warning** — " + report["html_function_warning"])
    if report.get("lcov_exception_tag_mismatches"):
        body.append(f"\nLCOV exception tag mismatches: {report['lcov_exception_tag_mismatches']}. "
                    "Branch coverage remains enabled. See `lcov.log` in the artifact.")
    if report.get("tests"):
        t = report["tests"]
        body.append(f"\n{t['total']} JUnit cases in {t['seconds']:.2f}s · {t['failures']} failed · "
                    f"{t['errors']} setup errors · {t['skipped']} skipped")
    if "changed" in report:
        change = report["changed"]
        body += ["", f"**Changed production lines** — {display(change)} against `{report['base'][:12]}`."]
        if change["unmeasured"]:
            body.append("\nChanged files outside the trace (excluded from the rate): " +
                        ", ".join(f"`{p}`" for p in change["unmeasured"][:30]))
    body += ["", "| Scope | Lines | Δ lines | Functions | Δ functions | Branches | Δ branches |",
             "|:--|--:|--:|--:|--:|--:|--:|"]
    for name in sorted(report["groups"], key=lambda n: ("/" in n, n != "Production", n)):
        cells = [name]
        for metric in METRICS:
            delta = report["deltas"].get(name, {}).get(metric)
            cells.extend([display(report["groups"][name][metric]), f"{delta:+.2f}" if delta is not None else "—"])
        body.append("| " + " | ".join(cells) + " |")
    if "removed" in report:
        body.append(f"\nInventory change — {len(report['added'])} added, {len(report['removed'])} removed.")
        for old, new in report.get("moved", {}).items():
            body.append(f"\nTest code moved from `{old}` to `{new}`.")
    if "variance" in report:
        body.append(f"\nRepeat run — {len(report['variance'])} files with differing counts. "
                    "See `variance` in the JSON report for the full list.")
    missed = [(p, d["missed"]) for p, d in report.get("changed", {}).get("files", {}).items() if d["missed"]]
    if missed:
        body += ["", "### Missed executable lines in the diff", ""]
        for path, numbers in missed[:25]:
            body.append(f"- `{path}` — " + ", ".join(map(str, numbers[:30])) + (" …" if len(numbers) > 30 else ""))
    return "\n".join(body) + "\n"


def summarize(args):
    output = args.output
    output.mkdir(parents=True, exist_ok=True)
    files, lines = read_trace(args.trace, output)
    groups = aggregate(files)
    report = {
        "schema": 1, "scope": args.scope, "files": files, "groups": groups,
        "revision": "unknown", "base": None, "toolchain": None, "filters": args.include,
        "test_exit": args.exit_code, "errors": [], "deltas": {}, "eligible": False,
    }
    log = output / "lcov.log"
    if log.exists():
        rows = log.read_text(errors="replace").splitlines()
        reconcile_html(report, rows)
        report["lcov_inconsistencies"] = sum("(inconsistent)" in row for row in rows)
        mismatches = [row for row in rows if "(mismatch)" in row]
        tags = sum("mismatched exception tag for id " in row for row in mismatches)
        report["lcov_exception_tag_mismatches"] = tags
        if len(mismatches) != tags:
            report["errors"].append("Unexpected LCOV mismatch. See lcov.log.")
    if args.build:
        report["measured_at"] = datetime.now(timezone.utc).isoformat(timespec="seconds")
        report["revision"] = git(args.root, "rev-parse", "HEAD")
        report["dirty"] = bool(git(args.root, "status", "--porcelain", "--untracked-files=no"))
        report["toolchain"], expected = build_metadata(args.build)
        if args.html_failed:
            report["errors"].append("genhtml failed. See lcov.log.")
        if args.scope == "unit":
            missing = sorted(expected - files.keys())
            if not expected or missing:
                report["errors"].append("Check CMake source inventory. Missing: " + ", ".join(missing))
            junit = output / "unit-tests.xml"
            if junit.exists() and junit.stat().st_size:
                report["tests"] = test_results(junit)
                if not report["tests"]["complete"]:
                    report["errors"].append("Incomplete JUnit inventory")
            else:
                report["errors"].append("Missing JUnit report")
        for metric in ("lines", "branches"):
            if not groups.get("Production", {}).get(metric, {}).get("total"):
                report["errors"].append("No instrumented production " + metric)
    if args.base and args.build:
        report["base"] = git(args.root, "merge-base", "HEAD", args.base)
        report["changed"] = changed_lines(args.root, report["base"], lines)

    previous = json.loads(args.baseline.read_text(encoding="utf-8")) if args.baseline else None
    return finish_report(report, previous, args.root, output, args.verify_repeat)


def finish_report(report, previous, root, output, check_repeat=False):
    """Apply the same comparison rules to local and late-arriving CI baselines."""
    groups = report["groups"]
    tests = report.get("tests", {})
    if (report["scope"] == "unit" and "dirty" in report and tests.get("mandatory")
            and report["test_exit"] == 0 and not report["dirty"] and not tests["filtered"] and not tests.get("diagnostic")
            and not any(tests[key] for key in ("errors", "failures", "skipped"))):
        report["comparison"] = compare(report, previous, root)
        report["eligible"] = not report["errors"]
    else:
        report["comparison"] = "Only clean, complete, passing unit runs in the default order and scope enter trends."
    if check_repeat:
        verify_repeat(report, previous)
    if report["errors"]:
        report["eligible"] = False
        report["comparison"] = "Measurement errors prevent comparison."
    if not report["comparison"] and report["eligible"]:
        for name in groups.keys() & previous["groups"].keys():
            report["deltas"][name] = {}
            for metric in METRICS:
                old = rate(previous["groups"][name][metric])
                new = rate(groups[name][metric])
                if old is not None and new is not None:
                    report["deltas"][name][metric] = round(new - old, 3)

    (output / "coverage-summary.json").write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    (output / "coverage-summary.md").write_text(markdown(report), encoding="utf-8")
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--scope", choices=["unit", "integration", "archive"], default="archive")
    parser.add_argument("--build", type=Path, help="Live CMake build with compile_commands.json")
    parser.add_argument("--exit-code", type=int)
    parser.add_argument("--include", action="append", default=[])
    parser.add_argument("--base", help="Git ref for changed lines and baseline identity")
    parser.add_argument("--baseline", type=Path, help="Previous coverage-summary.json")
    parser.add_argument("--verify-repeat", action="store_true")
    parser.add_argument("--html-failed", action="store_true")
    arguments = parser.parse_args()
    if not arguments.build and (arguments.base or arguments.baseline):
        parser.error("Comparisons require a live capture with --build")
    result = summarize(arguments)
    if os.environ.get("GITHUB_ACTIONS") and "changed" in result:
        changed = result["changed"]
        print(f"::notice title=Changed production lines::{display(changed)}. "
              f"{len(changed['unmeasured'])} changed files outside the trace.")
        # Limit advisory annotations and never interpolate arbitrary filenames into commands.
        missed = [(p, d["missed"][0]) for p, d in changed["files"].items()
                  if d["missed"] and re.fullmatch(r"[a-zA-Z0-9_./-]+", p)]
        for path, number in missed[:10]:
            print(f"::notice file={path},line={number}::Changed executable line missed by unit tests.")
    if result["errors"]:
        raise SystemExit("\n".join(result["errors"]))
