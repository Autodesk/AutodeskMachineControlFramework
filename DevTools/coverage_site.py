"""Build the public, static part of the AMCF coverage report from one CI artifact."""

import argparse
from datetime import datetime
import hashlib
from html import escape
import json
from pathlib import Path
import re
import shutil

from coverage_summary import METRICS, aggregate, is_test, rate
from quality_gates import LABELS

ASSETS = Path(__file__).with_name("coverage_site")
LCOV_ASSETS = {"gcov.css", "amber.png", "emerald.png", "glass.png", "ruby.png", "snow.png", "updown.png"}
# Older genhtml versions can retain the checkout path in titles and driver directory names.
WORKSPACE = re.compile(r"/?home/runner/work/[^/]+/[^/]+/")
PRIVATE = re.compile(r"home/runner/|/github/workspace/|/opt/hostedtoolcache/|file://|[A-Za-z]:[\\/]Users[\\/]", re.I)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def number(n):
    require(type(n) is int and n >= 0, "Invalid counter")
    return n


def counters(item):
    result = {}
    for metric in METRICS:
        row = item[metric]
        hit, total = number(row["hit"]), number(row["total"])
        require(hit <= total, "More hits than instrumented items")
        result[metric] = {"hit": hit, "total": total}
    return result


def measurement(item):
    """Select public history fields explicitly, including on re-import."""
    require(re.fullmatch("[0-9a-f]{40}", item["revision"]), "Invalid commit")
    require(re.fullmatch("[0-9a-f]{64}", item["series"]), "Invalid measurement series")
    measured = datetime.fromisoformat(item["measured_at"])
    require(measured.tzinfo is not None, "A measurement time needs a timezone")
    result = {"revision": item["revision"], "measured_at": measured.isoformat(),
              "series": item["series"], "tests": number(item["tests"])}
    result.update(counters(item))
    result["modules"] = {}
    for name, group in item.get("modules", {}).items():
        require(re.fullmatch(r"(Implementation|Drivers)/[\w.+-]+", name), "Unexpected module name")
        result["modules"][name] = counters(group)
    require(result["tests"] and result["lines"]["total"] and result["branches"]["total"],
            "Incomplete measurement")
    return result


def snapshot(report, revision):
    require(report["schema"] == 1 and report["revision"] == revision, "Wrong coverage schema or revision")
    require(report["scope"] == "unit" and report["eligible"] is True and report["errors"] == []
            and report["dirty"] is False and report["test_exit"] == 0, "Diagnostic runs cannot be published")
    tests = report["tests"]
    require(tests["complete"] is True and tests["mandatory"] and tests["filtered"] is False
            and not any(number(tests[k]) for k in ("failures", "errors", "skipped")), "Incomplete test run")
    groups = aggregate(report["files"])
    require(groups == report["groups"], "Inconsistent coverage totals")
    identity = [report["toolchain"], report["filters"]]
    series = hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()
    modules = {name: group for name, group in groups.items() if "/" in name}
    return measurement(dict(groups["Production"], revision=revision, tests=tests["total"], modules=modules,
                            measured_at=report["measured_at"], series=series))


def copy_lcov(source, destination, files):
    """Publish only linked LCOV pages and static assets for instrumented source files."""
    require(not source.is_symlink() and (source / "index.html").is_file(), "Missing LCOV report")
    paths = {}
    for name in files:
        require(re.fullmatch(r"(Implementation|Drivers)/[\w./+-]+", name) and ".." not in name,
                "Unexpected coverage source path")
        paths[name] = name
        if name.startswith("Implementation/"):
            paths[name.removeprefix("Implementation/")] = name

    directories = {parent for name in paths for parent in Path(name).parents}
    links = {}
    destination.mkdir()
    for path in source.rglob("*"):
        require(not path.is_symlink(), "Unexpected symlink in LCOV report")
        if not path.is_file():
            continue
        original = path.relative_to(source)
        public = Path(WORKSPACE.sub("", original.as_posix()))
        if public.name in LCOV_ASSETS and public.parent == Path("."):
            shutil.copyfile(path, destination / public)
            continue
        if re.fullmatch(r"index(?:-sort-[bfl])?\.html", public.name):
            if public.parent not in directories:
                continue
        else:
            match = re.fullmatch(r"(.+)\.(gcov|func|func-c)\.html", public.as_posix())
            if not match or match[1] not in paths:
                continue
            if match[2] == "gcov":
                links[paths[match[1]]] = public.as_posix()
        require(public.parts and ".." not in public.parts and not public.is_absolute()
                and not PRIVATE.search(public.as_posix()), "Unsafe LCOV path")
        page = WORKSPACE.sub("", path.read_text(encoding="utf-8", errors="replace"))
        if original != public:
            old_root = "../" * (len(original.parts) - 1)
            new_root = "../" * (len(public.parts) - 1)
            page = page.replace(old_root, new_root)
        require(not PRIVATE.search(page), f"Private path in {public.name}")
        target = destination / public
        target.parent.mkdir(exist_ok=True, parents=True)
        target.write_text(page, encoding="utf-8")

    missing = [name for name, row in files.items() if row["lines"]["total"] and name not in links]
    require(not missing, f"Missing LCOV source pages: {missing[:3]}")
    return links


def badge(label, value, color):
    left, right = len(label) * 7 + 14, len(value) * 7 + 14
    width = left + right
    title = escape(f"{label} {value}")
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="20" role="img" aria-label="{title}">
<title>{title}</title><rect width="{width}" height="20" rx="3" fill="#334155"/>
<path fill="{color}" d="M{left} 0h{right-3}q3 0 3 3v14q0 3-3 3H{left}Z"/>
<g fill="white" font-size="11" font-family="Verdana,sans-serif" text-anchor="middle">
<text x="{left/2}" y="14">{escape(label)}</text><text x="{left+right/2}" y="14">{escape(value)}</text>
</g></svg>"""


def public_runs(rows):
    """Keep case identities, logs and exception details out of the public site."""
    result = []
    seen = set()
    for row in rows:
        clean = {key: number(row[key]) for key in ("run", "executed", "failed", "recovered")}
        require(clean["run"] not in seen and clean["recovered"] <= clean["failed"] <= clean["executed"],
                "Inconsistent first-attempt counters")
        seen.add(clean["run"])
        start = datetime.fromisoformat(row["started"].replace("Z", "+00:00"))
        require(start.tzinfo is not None, "Missing run timezone")
        require(type(row["pr"]) is bool and type(row["complete"]) is bool, "Invalid run flags")
        duration = number(row["seconds"]) if row["seconds"] is not None else None
        result.append(dict(clean, started=start.isoformat(), pr=row["pr"], complete=row["complete"], seconds=duration))
    return sorted(result, key=lambda row: row["started"])


def public_gates(gates):
    if gates is None:
        return []
    require(isinstance(gates, dict) and gates.keys() == LABELS.keys(), "Unexpected PR gates")
    result = []
    for key, label in LABELS.items():
        gate = gates[key]
        counts = {field: number(gate[field]) for field in ("evaluated", "failed", "weeks")}
        require(gate["mode"] in ("advisory", "blocking") and counts["failed"] <= counts["evaluated"]
                and counts["weeks"] <= min(4, counts["evaluated"]), "Invalid gate summary")
        result.append(dict(counts, label=label, mode=gate["mode"]))
    return result


def build(source, output, revision, repository, previous, reliability=(), readiness=None):
    require(re.fullmatch(r"[\w.-]+/[\w.-]+", repository), "Invalid repository")
    report = json.loads((source / "coverage-summary.json").read_text(encoding="utf-8"))
    current = snapshot(report, revision)
    require(isinstance(previous, list), "Expected a list of published measurements")
    history = [measurement(row) for row in previous]
    history = [row for row in history if row["revision"] != revision]
    history.append(current)
    output.mkdir(parents=True, exist_ok=False)
    links = copy_lcov(source / "coverage_html", output / "latest", report["files"])
    modules = {}
    for path, target in sorted(links.items()):
        if is_test(path):
            continue
        name = "/".join(path.split("/")[:2])
        module = modules.setdefault(name, {"metrics": report["groups"][name], "files": []})
        module["files"].append({"name": path, "link": target, "metrics": report["files"][path]})

    data = {"repository": repository, "history": history[-2:], "modules": modules,
            "warnings": number(report.get("lcov_inconsistencies", 0)) +
                        number(report.get("lcov_exception_tag_mismatches", 0))}
    (output / "history.json").write_text(json.dumps(history, indent=2) + "\n", encoding="utf-8")
    for filename in ("dashboard.css", "dashboard.js"):
        shutil.copyfile(ASSETS / filename, output / filename)
    template = (ASSETS / "index.html").read_text(encoding="utf-8")
    samples = public_runs(reliability)
    for view, folder, prefix in [("Overview", output, ""), ("History", output / "history", "../"),
                                 ("Reliability", output / "reliability", "../")]:
        folder.mkdir(exist_ok=True)
        payload = data if view == "Overview" else {"repository": repository, "history": history}
        if view == "Reliability":
            payload = {"repository": repository, "history": [current], "samples": samples,
                       "gates": public_gates(readiness)}
        markup = template.replace("@VIEW@", view).replace("@ROOT@", prefix)
        markup = markup.replace("@DATA@", json.dumps(payload, separators=(",", ":")).replace("<", r"\u003c"))
        (folder / "index.html").write_text(markup, encoding="utf-8")

    (output / "badges").mkdir()
    badges = {
        "tests": ("unit tests", f"{current['tests']} passed", "#087765"),
        "lines": ("lines", f"{rate(current['lines']):.1f}%", "#086f9b"),
        "branches": ("branches", f"{rate(current['branches']):.1f}%", "#6854b3"),
    }
    for key, values in badges.items():
        (output / "badges" / f"{key}.svg").write_text(badge(*values), encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True, help="Extracted coverage-report artifact")
    parser.add_argument("--output", type=Path, required=True, help="New public coverage directory")
    parser.add_argument("--revision", required=True, help="Expected full commit SHA")
    parser.add_argument("--repository", required=True, help="GitHub owner/repository")
    parser.add_argument("--history", type=Path, help="Previously published history.json")
    parser.add_argument("--reliability", type=Path, help="Aggregate first attempts from the quality job")
    parser.add_argument("--readiness", type=Path, help="PR gate calibration counts from the quality job")
    args = parser.parse_args()
    previous = json.loads(args.history.read_text(encoding="utf-8")) if args.history else []
    samples = json.loads(args.reliability.read_bytes()) if args.reliability else []
    readiness = json.loads(args.readiness.read_bytes()) if args.readiness else None
    build(args.input, args.output, args.revision, args.repository, previous, samples, readiness)
    print(f"Built public coverage for {args.revision[:8]} in {args.output}")
