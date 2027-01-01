#!/usr/bin/env bash
# Run only software simulations. Keep instrumented builds out of coverage capture.
set -euo pipefail

mode=${1:-}
seed=${2:-1}
case "$mode" in
	address|undefined|thread) sanitizer="$mode" ;;
	stress) sanitizer="" ;;
	*) echo "Usage: $0 {address|undefined|thread|stress} [seed]" >&2; exit 2 ;;
esac
if [[ $# -gt 2 || ! "$seed" =~ ^[1-9][0-9]{0,9}$ ]] || ((seed > 4294967295)); then
	echo "Expected one seed from 1 to 4294967295" >&2
	exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
revision="$(git -C "$root" rev-parse HEAD)"
base="$root/build_coverage/diagnostics/$mode"
work="$base/work/$revision"
mkdir -p "$work" "$base/reports"
reports="$(mktemp -d "$base/reports/run.XXXXXXXX")"
summary="$reports/summary.md"
printf '### %s diagnostics\n\nRevision `%s`, initial seed `%s`\n\n' "$mode" "$revision" "$seed" | tee "$summary"
echo "Reports in $reports"
trap 'if [[ -n "${GITHUB_STEP_SUMMARY:-}" ]]; then cat "$summary" >> "$GITHUB_STEP_SUMMARY"; fi' EXIT

git -C "$root" rev-parse --short=8 HEAD > "$work/githash.txt"
git -C "$root" log -1 --format=%H -- Client/core Client/svelte > "$work/clientdirhash.txt"
if [[ ! -s "$work/clientdirhash.txt" ]]; then
	echo "Fetch the complete Git history before building diagnostics." >&2
	exit 1
fi
if [[ ! -e "$work/Framework" ]]; then ln -s "$root/Framework" "$work/Framework"; fi
cmake -S "$root" -B "$work" -DINCLUDE_TESTS=ON -DENABLE_COVERAGE=OFF -DAMCF_SANITIZER="$sanitizer" \
	2>&1 | tee "$reports/configure.log"
cmake --build "$work" --parallel 2 --target amc_unittest amc_test libmc libmcdata create_core_resources \
	libmctest_signalloadtest libmctest_manufacturingtest 2>&1 | tee "$reports/build.log"

cd "$work"
# The supervisor can expect a worker to exit. Per-process logs also expose
# findings if that exit was interpreted as a successful restart.
export ASAN_OPTIONS="detect_leaks=1:halt_on_error=1:log_path=$reports/asan"
export UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1:log_path=$reports/ubsan"
export TSAN_OPTIONS="halt_on_error=1:exitcode=66:log_path=$reports/tsan"

status=0
run_suite() {
	local name="$1" code=0
	shift
	"$@" --junit "$reports/$name.xml" 2>&1 | tee "$reports/$name.log" || code=$?
	if [[ ! -s "$reports/$name.xml" ]]; then
		echo "Missing JUnit output for $name" >&2
		if ((code == 0)); then code=1; fi
	fi
	printf -- '- %s exited with %s\n' "$name" "$code" >> "$summary"
	if ((status == 0)); then status=$code; fi
}

unit_runs=1
manufacturing_runs=1
signal_runs=1
if [[ "$mode" == stress ]]; then
	unit_runs=3
	manufacturing_runs=10
	signal_runs=3
fi
if [[ "$mode" == thread ]]; then
	# Focus the expensive race detector on concurrent control and data paths.
	for group in StateControl OperationRevisions; do
		run_suite "$group" ./Output/amc_unittest --group "$group" --shuffle "$seed"
	done
else
	run_suite unit ./Output/amc_unittest --shuffle "$seed" --repeat "$unit_runs"
fi
run_suite manufacturing ./Output/amc_test --testdefinition "$root/Tests/manufacturing.xml" \
	--timeout-ms 600000 --repeat "$manufacturing_runs"
run_suite signals ./Output/amc_test --testdefinition "$root/Tests/signalloadtest.xml" \
	--timeout-ms 600000 --repeat "$signal_runs"

for log in "$reports"/{asan,ubsan,tsan}.*; do
	if [[ -s "$log" ]]; then
		echo "- Sanitizer output in $(basename "$log")" | tee -a "$summary"
		if ((status == 0)); then status=1; fi
	fi
done
exit "$status"
