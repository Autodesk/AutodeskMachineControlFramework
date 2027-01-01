"""Compare executed production files across separate unit and simulation runs."""

import argparse
import json
from pathlib import Path

from coverage_summary import is_test


def reached(report, scope):
    if (report["scope"] != scope or report["test_exit"] != 0 or report["errors"]
            or report["dirty"] or not report["revision"] or report["revision"] == "unknown"):
        raise ValueError(f"Need a complete, clean {scope} run")
    return {path for path, metrics in report["files"].items()
            if not is_test(path) and metrics["lines"]["hit"] > 0}


def compare(unit, integration):
    if unit["revision"] != integration["revision"]:
        raise ValueError("Coverage revisions differ")
    left = reached(unit, "unit")
    right = reached(integration, "integration")
    if not left or not right:
        raise ValueError("A run executed no production files")
    return {"Unit only": sorted(left - right), "Integration only": sorted(right - left),
            "Both": sorted(left & right)}


def markdown(groups):
    lines = ["## Production files reached", "",
             "A file counts when at least one instrumented line ran. Files absent from a trace "
             "may be outside its build. Percentages are kept separate.", ""]
    for title, files in groups.items():
        lines.append(f"**{title}** · {len(files)}")
        if title != "Both" and files:
            lines += ["", "<details><summary>Files</summary>", ""]
            lines += [f"- `{path}`" for path in files]
            lines += ["", "</details>"]
        lines.append("")
    return "\n".join(lines)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("unit", type=Path)
    parser.add_argument("integration", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    unit, integration = (json.loads(path.read_text(encoding="utf-8")) for path in (args.unit, args.integration))
    groups = compare(unit, integration)
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output / "reach.json").write_text(json.dumps({"revision": unit["revision"], "files": groups}, indent=2)
                                             + "\n", encoding="utf-8")
    (args.output / "reach.md").write_text(markdown(groups), encoding="utf-8")
