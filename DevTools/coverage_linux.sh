#!/usr/bin/env bash
set -euo pipefail

usage() {
	echo "Usage: $0 [--unittest] [--group NAME] [--test NAME] [--testdefinition PATH]... [--build-target TARGET]..."
	echo "Example: $0 --unittest --testdefinition Tests/signalloadtest.xml --build-target libmctest_signalloadtest"
}

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build_coverage}"
RUN_UNITTEST=0
TESTDEFS=()
TARGETS=()
FILTERS=()
while [[ $# -gt 0 ]]; do
	case "$1" in
		--unittest) RUN_UNITTEST=1; shift ;;
		--group|--test|--testdefinition|--build-target)
			[[ $# -ge 2 && -n "$2" ]] || { usage; exit 1; }
			case "$1" in
				--group|--test) FILTERS+=("$1" "$2") ;;
				--testdefinition) TESTDEFS+=("$(realpath -e "$2")") ;;
				--build-target) TARGETS+=("$2") ;;
			esac
			shift 2 ;;
		--help|-h) usage; exit 0 ;;
		*) usage; exit 1 ;;
	esac
done

if [[ $RUN_UNITTEST -eq 1 ]]; then
	TARGETS+=(amc_unittest)
elif [[ ${#TESTDEFS[@]} -eq 0 || ${#FILTERS[@]} -gt 0 ]]; then
	usage
	exit 1
fi
if [[ ${#TESTDEFS[@]} -gt 0 ]]; then
	TARGETS+=(amc_test libmc libmcdata create_core_resources)
	for def in "${TESTDEFS[@]}"; do
		if [[ "$def" == "$ROOT_DIR/Tests/signalloadtest.xml" ]]; then
			TARGETS+=(libmctest_signalloadtest amc_runner_tests)
		elif [[ "$def" == "$ROOT_DIR/Tests/manufacturing.xml" ]]; then
			TARGETS+=(libmctest_manufacturingtest)
		fi
	done
fi

for tool in git cmake lcov genhtml python3; do
	command -v "$tool" >/dev/null || { echo "Missing coverage dependency: $tool" >&2; exit 1; }
done
mkdir -p "$BUILD_DIR"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"
if [[ -n "${COVERAGE_BASELINE:-}" ]]; then COVERAGE_BASELINE="$(realpath -e "$COVERAGE_BASELINE")"; fi
REVISION="$(git -C "$ROOT_DIR" rev-parse HEAD)"
WORK="$BUILD_DIR/work/$REVISION"
mkdir -p "$WORK"
git -C "$ROOT_DIR" rev-parse --short=8 HEAD > "$WORK/githash.txt"
git -C "$ROOT_DIR" log -1 --format=%H -- Client/core Client/svelte > "$WORK/clientdirhash.txt"
if [[ ! -s "$WORK/clientdirhash.txt" ]]; then
	echo "Client history unavailable. Fetch the complete Git history before building coverage." >&2
	exit 1
fi

# Test plugins resolve their SDK headers under the binary tree.
if [[ ${#TESTDEFS[@]} -gt 0 && ! -e "$WORK/Framework" ]]; then
	ln -s "$ROOT_DIR/Framework" "$WORK/Framework"
fi
cmake -S "$ROOT_DIR" -B "$WORK" -DINCLUDE_TESTS=ON -DENABLE_COVERAGE=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build "$WORK" --target "${TARGETS[@]}"

# Test failures take precedence over capture failures. Keep all available diagnostics.
TEST_STATUS=0
REPORT_STATUS=0
capture() {
	local scope="$1" out="$2" status="$3" objects="$WORK"
	local args=(--root "$ROOT_DIR" --build "$WORK" --scope "$scope" --exit-code "$status" --output "$out")
	local paths=('Implementation/*' 'Drivers/*') includes=()
	if [[ "$scope" == unit ]]; then
		objects="$WORK/CMakeFiles/amc_unittest.dir"
		if [[ -n "${COVERAGE_BASE:-}" ]]; then args+=(--base "$COVERAGE_BASE"); fi
		if [[ -n "${COVERAGE_BASELINE:-}" ]]; then args+=(--baseline "$COVERAGE_BASELINE"); fi
		if [[ "${COVERAGE_VERIFY_REPEAT:-0}" == 1 ]]; then args+=(--verify-repeat); fi
	else
		paths+=('Tests/*')
	fi
	local path
	for path in "${paths[@]}"; do
		includes+=(--include "$ROOT_DIR/$path")
		args+=(--include "$path")
	done
	# LCOV can disagree on exception tags when merging C++ branches. Keep the
	# warnings in lcov.log so coverage_summary.py can reject other mismatches.
	lcov --capture --branch-coverage --directory "$objects" --base-directory "$ROOT_DIR" \
		"${includes[@]}" --ignore-errors unused,inconsistent,mismatch --output-file "$out/coverage.info" \
		2>&1 | tee "$out/lcov.log" || return 1
	if genhtml "$out/coverage.info" --branch-coverage --prefix "$ROOT_DIR" --ignore-errors inconsistent \
		--output-directory "$out/coverage_html" 2>&1 | tee -a "$out/lcov.log"; then
		echo "Coverage report: $out/coverage_html/index.html"
	else
		args+=(--html-failed)
		REPORT_STATUS=1
	fi
	python3 "$ROOT_DIR/DevTools/coverage_summary.py" "$out/coverage.info" "${args[@]}" || REPORT_STATUS=1
}

cd "$WORK"
if [[ $RUN_UNITTEST -eq 1 ]]; then
	lcov --directory . --zerocounters
	: > "$BUILD_DIR/unit-tests.xml"
	./Output/amc_unittest --junit "$BUILD_DIR/unit-tests.xml" "${FILTERS[@]}" || TEST_STATUS=$?
	capture unit "$BUILD_DIR" "$TEST_STATUS" || REPORT_STATUS=1
fi

if [[ ${#TESTDEFS[@]} -gt 0 ]]; then
	mkdir -p "$BUILD_DIR/integration"
	lcov --directory . --zerocounters
	INTEGRATION_STATUS=0
	PILOT=0
	INDEX=0
	for def in "${TESTDEFS[@]}"; do
		INDEX=$((INDEX + 1))
		REPEAT=1
		if [[ "$def" == "$ROOT_DIR/Tests/signalloadtest.xml" ]]; then
			PILOT=1
			REPEAT=2
		fi
		./Output/amc_test --testdefinition "$def" --repeat "$REPEAT" \
			--junit "$BUILD_DIR/integration/system-tests-$INDEX.xml" \
			2>&1 | tee "$BUILD_DIR/integration/simulation-$INDEX.log" || INTEGRATION_STATUS=$?
	done
	if [[ $TEST_STATUS -eq 0 ]]; then TEST_STATUS=$INTEGRATION_STATUS; fi
	capture integration "$BUILD_DIR/integration" "$INTEGRATION_STATUS" || REPORT_STATUS=1
	if [[ $RUN_UNITTEST -eq 1 && $TEST_STATUS -eq 0 && $REPORT_STATUS -eq 0 ]]; then
		python3 -B "$ROOT_DIR/DevTools/coverage_reach.py" "$BUILD_DIR/coverage-summary.json" \
			"$BUILD_DIR/integration/coverage-summary.json" "$BUILD_DIR/comparison" || REPORT_STATUS=1
	fi
	# Expected failures must never contribute hits to the simulation report.
	if [[ $PILOT -eq 1 ]]; then
		CONTROL_STATUS=0
		./Output/amc_runner_tests --system "$ROOT_DIR/Tests/signalloadtest.xml" \
			--junit "$BUILD_DIR/integration/runner-tests.xml" \
			2>&1 | tee "$BUILD_DIR/integration/negative.log" || CONTROL_STATUS=$?
		if [[ $TEST_STATUS -eq 0 ]]; then TEST_STATUS=$CONTROL_STATUS; fi
	fi
fi

if [[ $TEST_STATUS -ne 0 ]]; then exit "$TEST_STATUS"; fi
exit "$REPORT_STATUS"
