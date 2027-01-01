"""Read bounded, data-only test samples from prior Build and Test workflow artifacts."""

from collections import defaultdict
from datetime import datetime, timedelta
from io import BytesIO
import json
import math
import re
from statistics import median
import subprocess
from time import monotonic
from zipfile import ZipFile, BadZipFile


def api(path):
    return subprocess.check_output(["gh", "api", "repos/{owner}/{repo}/" + path], timeout=30)


def validate(sample, run, attempt):
    if (type(sample["run"]) is not int or type(sample["attempt"]) is not int
            or sample["run"] != run or sample["attempt"] != attempt or sample["schema"] != 1
            or type(sample["pr"]) is not bool or type(sample["complete"]) is not bool
            or not isinstance(sample["cases"], dict) or sample["seconds"] is not None
            and (type(sample["seconds"]) is not int or not 0 <= sample["seconds"] <= 7 * 86400)):
        raise ValueError("Invalid run metadata")
    if not isinstance(sample["started"], str) or datetime.fromisoformat(
            sample["started"].replace("Z", "+00:00")).tzinfo is None:
        raise ValueError("Missing timezone")
    diff = sample.get("changed")
    if diff is not None and (type(diff["hit"]) is not int or type(diff["total"]) is not int
                             or not 0 <= diff["hit"] <= diff["total"]):
        raise ValueError("Invalid changed lines")
    for key, row in sample["cases"].items():
        if not isinstance(row, list):
            raise ValueError("Invalid case")
        status, seconds = row
        if (len(key) > 512 or status not in ("pass", "failure", "error", "skipped")
                or type(seconds) not in (int, float) or not 0 <= seconds <= 86400):
            raise ValueError("Invalid case")
    return sample


def collect_history(folder, run, attempt, now, warnings):
    """History is advisory. Never let a network failure turn a retry into attempt one."""
    samples = {}
    cutoff = now - timedelta(days=28)
    for n in range(1, attempt):
        path = folder / f"test-quality-{n}" / "sample.json"
        if path.is_file():
            try:
                samples[run, n] = validate(json.loads(path.read_bytes()), run, n)
            except (ValueError, KeyError, TypeError, OSError, AttributeError):
                warnings.append(f"Could not read attempt {n}")
    deadline = monotonic() + 180
    try:
        # Look up only samples produced by this workflow. Never execute or extract old artifacts.
        runs = json.loads(api("actions/workflows/build-and-test.yml/runs?per_page=50"))["workflow_runs"]
        eligible = {r["id"]: r for r in runs if r["event"] in
                    ("pull_request", "workflow_dispatch", "push") and datetime.fromisoformat(
                        r["created_at"].replace("Z", "+00:00")) >= cutoff}
        for page in range(1, 7):
            if monotonic() > deadline:
                raise TimeoutError
            artifacts = json.loads(api(f"actions/artifacts?per_page=100&page={page}"))["artifacts"]
            for item in artifacts:
                match = re.fullmatch(r"test-quality-(\d+)", item["name"])
                workflow = item.get("workflow_run") or {}
                identity = workflow.get("id")
                if not match or identity not in eligible or item["expired"]:
                    continue
                number = int(match[1])
                if (identity, number) in samples or (identity == run and number >= attempt):
                    continue
                if monotonic() > deadline:
                    raise TimeoutError
                try:
                    if item["size_in_bytes"] > 4_000_000:
                        raise ValueError("Large artifact")
                    with ZipFile(BytesIO(api(f"actions/artifacts/{int(item['id'])}/zip"))) as archive:
                        if archive.getinfo("sample.json").file_size > 2_000_000:
                            raise ValueError("Large sample")
                        sample = validate(json.loads(archive.read("sample.json")), identity, number)
                    # Use GitHub's identity and timestamps for previous runs, never PR-supplied labels.
                    sample["pr"] = eligible[identity]["event"] == "pull_request"
                    sample["started"] = eligible[identity]["created_at"]
                    samples[identity, number] = sample
                except (KeyError, ValueError, TypeError, AttributeError, BadZipFile, subprocess.SubprocessError,
                        OSError, RuntimeError, EOFError):
                    warnings.append(f"History unavailable for run {identity} attempt {number}")
            if len(artifacts) < 100 or not eligible or datetime.fromisoformat(
                    artifacts[-1]["created_at"].replace("Z", "+00:00")) < cutoff:
                break
    except (OSError, KeyError, ValueError, TypeError, AttributeError, subprocess.SubprocessError):
        warnings.append("Could not retrieve all previous test runs. Rates use available samples only.")
    if attempt > 1 and (run, 1) not in samples:
        warnings.append("First attempt unavailable. This retry is excluded from first-run totals.")
    return list(samples.values())


def p95(values):
    return sorted(values)[math.ceil(len(values) * .95) - 1] if values else None


def reliability(samples, now, timing=None):
    by_run = defaultdict(dict)
    for sample in samples:
        stamp = datetime.fromisoformat(sample["started"].replace("Z", "+00:00"))
        if now - timedelta(days=28) <= stamp <= now:
            by_run[sample["run"]][sample["attempt"]] = sample

    rows, durations, calibration = [], [], []
    cases = defaultdict(lambda: {"executed": 0, "failed": 0, "recovered": 0, "times": []})
    first_runs = [attempts for attempts in by_run.values() if 1 in attempts]
    first_runs.sort(key=lambda attempts: datetime.fromisoformat(attempts[1]["started"].replace("Z", "+00:00")))
    timings = defaultdict(list)
    for attempts in first_runs:
        first = attempts[1]
        row = {key: first[key] for key in ("run", "started", "pr", "seconds", "complete")}
        row.update(executed=0, failed=0, recovered=0)
        if row["pr"] and row["seconds"] is not None:
            durations.append(row["seconds"])
        if row["pr"] and first.get("changed") and row["complete"]:
            calibration.append({"run": row["run"], "started": row["started"],
                                "hit": first["changed"]["hit"], "total": first["changed"]["total"]})
        for key, (status, seconds) in first["cases"].items():
            if status == "skipped":
                continue
            case = cases[key]
            case["executed"] += 1
            row["executed"] += 1
            if status != "pass":
                case["failed"] += 1
                row["failed"] += 1
                if any(n > 1 and key in retry["cases"] and retry["cases"][key][0] == "pass"
                       for n, retry in attempts.items()):
                    case["recovered"] += 1
                    row["recovered"] += 1
            else:
                case["times"].append(seconds)
                if timing and first["complete"]:
                    timings[key].append(seconds)
        rows.append(row)
    for case in cases.values():
        case["p95_seconds"] = p95(case.pop("times"))
        case["intermittent"] = bool(case["recovered"] or 0 < case["failed"] < case["executed"])
        case["failure_rate"] = case["failed"] / case["executed"]
    regressions = []
    if timing:
        recent, prior = timing["recent_runs"], timing["prior_runs"]
        for key, times in timings.items():
            if len(times) < recent + prior:
                continue
            before = median(times[-recent-prior:-recent])
            after = median(times[-recent:])
            if after - before >= max(timing["increase_seconds"], before * timing["increase_percent"] / 100):
                regressions.append({"case": key, "before": before, "after": after})
        regressions.sort(key=lambda item: item["before"] - item["after"])
    recurring = sorted((key for key, case in cases.items() if case["failed"] >= 2),
                       key=lambda key: (-cases[key]["failed"], key))
    return {"runs": len(rows), "cases": dict(cases), "history": rows, "pr_p95_seconds": p95(durations),
            "regressions": regressions, "recurring": recurring,
            "calibration": calibration,
            **{key: sum(row[key] for row in rows) for key in ("failed", "executed", "recovered")}}
