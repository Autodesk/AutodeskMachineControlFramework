"""Evaluate review rules separately from mandatory CI and report integrity checks."""

from datetime import datetime, timedelta
import hashlib
import json
import math
import re

from coverage_summary import METRICS, rate

LABELS = {
    "changed_lines": "Changed lines",
    "production_drop": "Production lines",
    "module_lines": "Module lines",
    "module_functions": "Module functions",
    "module_branches": "Module branches",
    "unmeasured": "Files outside the trace",
    "critical_tests": "Critical test evidence",
}


def validate_policy(policy):
    def numeric(n):
        return type(n) in (float, int) and math.isfinite(n)

    gates = policy["pr_gates"]
    if ("enforce" in policy or gates.keys() != LABELS.keys()
            or any(mode not in ("blocking", "advisory") for mode in gates.values())):
        raise ValueError("Specify an advisory or blocking mode for each PR gate")
    drops = policy["module_drop_pp"]
    if (set(drops) != {"default", "overrides"} or set(drops["default"]) != set(METRICS)
            or not all(re.fullmatch(r"(Implementation|Drivers)/[\w.+-]+", name) for name in drops["overrides"])):
        raise ValueError("Invalid module coverage policy")
    for limits in [drops["default"], *drops["overrides"].values()]:
        if not limits or not set(limits) <= set(METRICS) or not all(
                numeric(v) and 0 <= v <= 100 for v in limits.values()):
            raise ValueError("Invalid module drop tolerance")
    timing = policy["timing"]
    if (not all(type(timing[k]) is int and timing[k] >= 1 for k in ("prior_runs", "recent_runs"))
            or not all(numeric(timing[k]) and timing[k] > 0 for k in ("increase_percent", "increase_seconds"))):
        raise ValueError("Invalid timing policy")


def coverage_findings(summary, policy):
    """Only coverage_summary supplies deltas, after its compatibility checks."""
    findings, comparisons = {}, {}
    changed = summary.get("changed")
    if changed:
        hit, total = changed["hit"], changed["total"]
        if not (type(hit) is int and type(total) is int and 0 <= hit <= total):
            raise ValueError("Invalid changed lines")
        if total >= policy["min_changed_lines"]:
            findings["changed_lines"] = []
            if hit * 100 < policy["changed_percent"] * total:
                needed = math.ceil(total * policy["changed_percent"] / 100) - hit
                findings["changed_lines"].append(
                    f"Changed-line coverage {hit}/{total} is below {policy['changed_percent']}%. "
                    f"Exercise at least {needed} more changed lines. See the missed lines below.")
        if changed["files"] or changed["unmeasured"]:
            findings["unmeasured"] = []
        if changed["unmeasured"]:
            findings["unmeasured"].append("Check instrumentation for changed files outside the trace — "
                                          + ", ".join(changed["unmeasured"][:20]))

    limits = policy["module_drop_pp"]
    deltas = summary["deltas"] if not summary.get("comparison") and summary.get("eligible", True) else {}
    for name, group in sorted(summary["groups"].items()):
        if name != "Production" and "/" not in name:
            continue
        comparisons[name] = {}
        for metric in METRICS:
            if metric not in group:
                continue
            counts = group[metric]
            if (type(counts["total"]) is not int or type(counts["hit"]) is not int
                    or not 0 <= counts["hit"] <= counts["total"]):
                raise ValueError(f"Invalid coverage counts for {name} {metric}")
            current = rate(counts)
            delta = deltas.get(name, {}).get(metric)
            if delta is not None and (current is None or type(delta) not in (int, float)
                                      or not -100 <= delta <= 100 or not -.001 <= current - delta <= 100.001):
                raise ValueError(f"Invalid coverage delta for {name} {metric}")
            comparisons[name][metric] = {"current": current, "delta": delta}
            if delta is None or (name == "Production" and metric != "lines"):
                continue
            if name == "Production":
                key, limit = "production_drop", policy["max_drop_pp"]
            else:
                key = "module_" + metric
                limit = limits["overrides"].get(name, {}).get(metric, limits["default"][metric])
            findings.setdefault(key, [])
            if delta < -limit:
                findings[key].append(f"{name} {metric} fell by {-delta:.3f} pp (limit {limit:g} pp). "
                                     "Check uncovered paths and changes in instrumentation.")
    return findings, comparisons


def gate_sample(policy, summary, findings):
    # A policy change must not inherit evidence collected under different thresholds.
    settings = [policy[k] for k in ("min_changed_lines", "changed_percent", "max_drop_pp",
                                   "module_drop_pp", "critical_paths")]
    settings.extend([summary.get("toolchain"), summary.get("filters")])
    series = hashlib.sha256(json.dumps(settings, sort_keys=True).encode()).hexdigest()
    return {"series": series, "failed": {key: bool(messages) for key, messages in findings.items()}}


def readiness(samples, now, policy, series):
    """Count distinct first attempts and weekly representation, without enabling enforcement."""
    result = {}
    for key, label in LABELS.items():
        evaluated, failed, weeks = set(), set(), set()
        for sample in samples:
            if sample["attempt"] != 1 or not sample["complete"] or not sample["pr"]:
                continue
            gate = sample.get("gates")
            if not isinstance(gate, dict) or gate.get("series") != series:
                continue
            flags = gate.get("failed")
            if not isinstance(flags, dict) or type(flags.get(key)) is not bool:
                continue
            elapsed = now - datetime.fromisoformat(sample["started"].replace("Z", "+00:00"))
            if not timedelta() <= elapsed < timedelta(days=28):
                continue
            weeks.add(elapsed.days // 7)
            evaluated.add(sample["run"])
            if flags[key]:
                failed.add(sample["run"])
        result[key] = {"label": label, "mode": policy["pr_gates"][key], "evaluated": len(evaluated),
                       "failed": len(failed), "weeks": len(weeks)}
    return result
