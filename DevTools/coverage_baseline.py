"""Compare a finished CI capture with a successful push of its exact merge base."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from coverage_summary import finish_report


def find_baseline(base):
    # A PR and its base push can be running concurrently. Only wait for a
    # pending push, an API failure or a temporarily unavailable artifact.
    for attempt in range(5):
        if attempt:
            time.sleep(30)
        try:
            runs = json.loads(subprocess.check_output([
                "gh", "run", "list", "--workflow", "build-and-test.yml", "--event", "push",
                "--commit", base, "--limit", "10", "--json", "databaseId,headSha,status,conclusion",
            ], text=True, timeout=20))
            matching = [run for run in runs if run["headSha"] == base]
            success = next((run for run in matching if run["status"] == "completed"
                            and run["conclusion"] == "success"), None)
            if not success:
                if all(run["status"] == "completed" for run in matching):
                    break
                continue
            with tempfile.TemporaryDirectory() as directory:
                subprocess.run(["gh", "run", "download", str(success["databaseId"]),
                                "--name", "coverage-baseline", "--dir", directory], check=True, timeout=30)
                return json.loads((Path(directory) / "coverage-summary.json").read_text(encoding="utf-8"))
        except (OSError, subprocess.SubprocessError, json.JSONDecodeError) as error:
            print(f"Baseline lookup attempt {attempt + 1} failed ({type(error).__name__}).")
    print("::notice::No matching baseline. Changed lines will still be reported.")
    return None


def compare_capture(output, revision, base):
    report = json.loads((output / "coverage-summary.json").read_text(encoding="utf-8"))
    if not base or report["revision"] != revision or report["base"] != base:
        raise SystemExit("Coverage capture does not match this workflow revision and merge base.")
    if report["eligible"]:
        previous = find_baseline(base)
        if previous:
            finish_report(report, previous, Path(__file__).resolve().parents[1], output)
    if report["errors"]:
        raise SystemExit("\n".join(report["errors"]))


if __name__ == "__main__":
    compare_capture(Path(sys.argv[1]), os.environ["GITHUB_SHA"], os.environ["COVERAGE_BASE"])
