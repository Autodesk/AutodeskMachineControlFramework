# Autodesk Machine Control Framework

[![Build and Test](https://github.com/Autodesk/AutodeskMachineControlFramework/actions/workflows/build-and-test.yml/badge.svg?branch=develop&event=push)](https://github.com/Autodesk/AutodeskMachineControlFramework/actions/workflows/build-and-test.yml)
[![Unit tests](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/badges/tests.svg)](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/)
[![Production line coverage](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/badges/lines.svg)](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/)
[![Production branch coverage](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/badges/branches.svg)](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/)

The Autodesk Machine Control Framework (AMCF) is an open, extensible machine controller platform designed for additive manufacturing and industrial automation. It provides a modern web-based interface, pluggable driver architecture, and comprehensive SDK support for building custom machine control solutions.

## Features

### Core Capabilities
- **State Machine System** - XML-defined state machines with C++ plugin support for custom logic
- **Plugin Architecture** - Extensible C++ plugin interface for integrating custom functionality
- **Driver System** - Modular hardware drivers for motion control, lasers, cameras, and communication protocols
- **REST API** - OpenAPI 3.0 compliant API for integration with external systems
- **Web UI** - Modern Svelte-based user interface with 3D visualization and real-time monitoring

### Data & Control
- **Transactional Journaling** - Full timeline recording with millisecond resolution for replay and debugging
- **Build Job Management** - Native 3MF file support for additive manufacturing workflows
- **Telemetry** - Data series collection and storage for process monitoring
- **Access Control** - Role-based permission system
- **Alert System** - Configurable alerts and notifications

### Development
- **Simulation Drivers** - Built-in simulation support for unit testing and development
- **Semantic Versioning** - Multiple firmware versions can be deployed and switched on the fly
- **Git-Friendly** - Designed for version control workflows

## Supported Drivers

### Motion Control
- Aerotech A3200
- B&R Automation PLC
- Beckhoff BK9xxx
- Marlin (3D printer firmware)
- TML Motion Library
- XIMC Controllers

### Laser & Scanner
- SCANLAB RTC6 / SMC / OIE
- Raylase SP-ICE 3

### Vision & Cameras
- Basler Pylon
- FLIR Spinnaker
- OpenCV
- Windows Media Foundation

### Communication Protocols
- TCP/IP
- Serial/UART
- OPC UA
- gRPC
- Beckhoff ADS
- Siemens S7
- Hilscher CifX

## Project Structure

```
Implementation/     Core C++ server, API handlers, and unit tests
Framework/          SDK headers and plugin interfaces
SDK/                Client SDK with language bindings and WASM build
Drivers/            Hardware and communication driver modules
Examples/           Sample system implementations
Client/             Svelte web UI sources
Documentation/      API docs, architecture, and configuration schemas
Tests/              Driver and system integration tests
Libraries/          Third-party libraries (lib3mf, SQLite, curl, OpenCV, etc.)
Artifacts/          Build outputs and packaging scripts
OpenAPI/            OpenAPI/Swagger UI for API documentation
```

## Building

### Prerequisites (All Platforms)
- CMake 3.x or later
- Node.js (for client UI builds)

### Windows (x64)

1. Install Visual Studio with C++ development tools
2. Install CMake: https://cmake.org/download/
3. Install Node.js: https://nodejs.org/
4. Run:
   ```batch
   build_clean_win64.bat
   ```
5. Outputs are in `build_win64/Output/`

### Linux (x64)

1. Install dependencies:
   ```bash
   sudo apt install build-essential cmake git uuid-dev libssl-dev
   ```
2. Install Node.js: https://nodejs.org/
3. Run:
   ```bash
   ./build_clean_linux64.sh
   ```
4. Outputs are in `build_linux64/Output/`

### Raspberry Pi (ARM)

1. Install the same dependencies as Linux x64
2. Run:
   ```bash
   ./build_clean_rpi.sh
   ```
3. Outputs are in `build_rpi/Output/`

### Incremental Builds

For incremental builds after the initial clean build:
```bash
cd build_<platform>
cmake --build .
```

## Running unit tests

Run the suite from the build directory so it can find the matching lib3mf library in `Output`. For example, on Linux after the initial build, run

```bash
cd build_linux64
cmake --build . --target amc_unittest
./Output/amc_unittest --junit unit-tests.xml
```

On Windows, use `build_win64`, add `--config Release` to the build command and run `.\Output\amc_unittest.exe --junit unit-tests.xml`.

The optional `--junit` flag writes a JUnit XML report. Mandatory failures, setup errors, an empty suite or a report write error produce a nonzero exit code. Optional failures appear as `OptionalFailure` in the report and do not block CI. GitHub Actions uploads the regular and instrumented results as `unit-tests` and `coverage-unit-tests`.

To check the runner itself, build the separate `amc_unittest_runner_fixture` target and run `python3 ../Implementation/UnitTest/test_runner.py ./Output/amc_unittest_runner_fixture` from the Linux build directory. This uses synthetic cases to verify exit codes and diagnostics.

### Finding and rerunning a test

From the build directory, list cases without initializing fixtures, then run a group or a single case.

```bash
./Output/amc_unittest --list
./Output/amc_unittest --group ToolpathWaitTimes
./Output/amc_unittest --group ToolpathWaitTimes --test NominalValues --junit one-case.xml
```

Names are exact and case sensitive. Use the JUnit `classname` as the group and `name` as the test. A test name alone selects all matching groups. An empty selection or an unknown option fails. The XML records case durations in seconds, mandatory or optional status, and whether filters were active.

### Control, revision and user service tests

The regular and instrumented PR jobs run these mandatory groups through `amc_unittest`. Each group creates isolated fixtures. Database tests use temporary SQLite files and the in-process LibMCData library. No machine plugin, external database or hardware is required.

| Group | Owner | Behavior under test | Example regression caught |
| --- | --- | --- | --- |
| `StateControl` | Control maintainers | State transitions, previous state, self-loops, worker shutdown, error logs, signal delivery and timeouts | `UndeclaredTransition` fails if the transition check is bypassed. `SignalDelivery` fails if a claim leaves the signal queued. |
| `OperationRevisions` | Data maintainers | Field and UUID diagnostics, concurrent edits, explicit overwrite, immutable snapshots, storage conflicts, restart and factory recovery | `ConcurrentEdits` fails if both editors can publish from the same base. |
| `UserService` | API maintainers | Role boundaries, self-service, minimum managers, the users endpoint, session activity and revocation | `MinimumManagers` fails if a change leaving exactly the required number is refused. `SessionExpiry` fails if cleanup expires a session at the timeout instead of one microsecond later. |

Use the group name to run a matrix locally. For example, from the build directory, run `./Output/amc_unittest --group OperationRevisions`. To verify a rule change, run the corresponding case before and after the change. Check the persisted state or session activity as well as the reported error. The concurrent edit test accepts either writer as the winner and requires exactly one conflict.

Use `CManualClock` for single-threaded timing tests. Advancing it moves both elapsed and UTC time. Signal reaction timeouts fire at the deadline, while sessions expire only after the deadline. The worker lifecycle test uses the real clock and waits for a callback before joining the thread.

### Public unit test coverage

The [dashboard](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/) shows the latest published `develop` revision, passing tests and production coverage. Search for a module or file to open its annotated source. The [full LCOV report](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/latest/) also includes test code, so its totals differ from the dashboard and badges.

The [history](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/history/) starts with the first publication. Each successful publication reads the previous totals from `coverage/history.json` on Pages and replaces any entry for the same commit. The graph separates measurements when the toolchain or filters change. Only the latest report retains source pages.

**Build and Test** validates eligible reports on pull requests and keeps their results in Actions artifacts. On `develop`, after both build and coverage jobs succeed, the workflow publishes the project website and coverage together if the tested commit is still current. Failed or ineligible runs leave the previous site in place. To republish, run **Build and Test** manually on `develop`. If restoring the history fails, check the deployed JSON before retrying.

To preview an eligible report from a clean checkout after running `./coverage_linux.sh`, choose a new output directory and open its `index.html`. The command reads the GitHub repository from `origin`. For other remote names, pass `--repository OWNER/REPO` directly. The optional `--history` argument accepts a previously published `history.json`.

```bash
repository=$(git remote get-url origin | sed -E 's#^.*github\.com[:/]##; s#/$##; s#\.git$##')
python3 -B DevTools/coverage_site.py --input build_coverage --output build_coverage/preview/coverage \
  --revision "$(git rev-parse HEAD)" --repository "$repository"
```

### Measuring coverage on Linux

Use a checkout with the full Git history, the Linux build dependencies, Python 3.10+ and LCOV 2.x with genhtml. From the repository root, run

```bash
./coverage_linux.sh
COVERAGE_BASE=origin/develop ./coverage_linux.sh
BUILD_DIR="$PWD/build_coverage/focused" ./coverage_linux.sh --group ToolpathWaitTimes
```

Coverage builds only the requested targets under `build_coverage/work/<commit>`. Change `BUILD_DIR` to isolate runs. Each run resets counters and writes its results directly under `BUILD_DIR`. The default is `build_coverage`. Old revision directories can be large.

| Output | Contents |
| --- | --- |
| `coverage-summary.md`, `coverage-summary.json` | Production, test and combined line, function and branch totals, module breakdowns, source inventory, compiler flags, versions and comparison status |
| `coverage.info`, `coverage_html/index.html` | Combined trace and annotated source including branch data |
| `production.info`, `tests.info` | Separate traces for production and test code |
| `unit-tests.xml`, `lcov.log` | Test names, timings, errors and capture diagnostics |

Production covers measured files in `Implementation` and `Drivers` excluding the unit and system test runners. A missing file has unknown coverage. An absent branch denominator displays as N/A. Function counts include aliases to match genhtml. A missing compiled implementation source, a previously measured file that still exists but disappears from a comparable trace, or an empty production line or branch inventory fails the measurement.

LCOV can encounter conflicting exception tags when merging C++ branch records. The summary counts these warnings and keeps branch coverage enabled. Other LCOV `mismatch` diagnostics fail the measurement. See `lcov.log` for details and compiler metadata warnings.

For XML tests, use `DevTools/coverage_linux.sh --testdefinition Tests/signalloadtest.xml --build-target libmctest_signalloadtest`. Add `--unittest` for both runs. Integration results have separate counters and go under `integration/`. They are diagnostic only. The system runner still has limitations propagating failed instances.

### Comparing runs

The Build and Test workflow publishes the coverage table in the Actions summary. Pull request checks highlight missed changed lines. The denominator includes only added or modified production lines with LCOV line records since the merge base. Changed source files absent from the trace are listed separately. The PR workflow measures GitHub's checked-out merge result. Percentages are advisory.

A matching successful push to the base revision supplies the `coverage-baseline` artifact. With no compatible baseline, the report omits deltas. Only complete, clean, unfiltered unit runs with passing tests are eligible. Failed tests still trigger diagnostic capture where possible and keep their original exit status. To compare locally, save the previous JSON outside the current output directory and set `COVERAGE_BASELINE` to that file. With `COVERAGE_BASE` set, the baseline revision must equal the merge base.

Manually dispatch **Build and Test** to run coverage twice in independent build trees. The second run checks mandatory case IDs and measured file inventory and lists files whose counts varied. To reproduce locally from a clean checkout, run

```bash
./coverage_linux.sh
BUILD_DIR="$PWD/build_coverage/repeat" COVERAGE_VERIFY_REPEAT=1 \
  COVERAGE_BASELINE="$PWD/build_coverage/coverage-summary.json" ./coverage_linux.sh
```

Run `python3 -B DevTools/test_coverage_summary.py` to test the report calculations. To inspect an archived trace without claiming a new baseline, use `python3 DevTools/coverage_summary.py path/to/coverage.info --output build_coverage/archive`.

## Running the Server

From the build output folder:

**Windows:**
```batch
cd build_win64\Output
amc_server.exe
```

**Linux/Raspberry Pi:**
```bash
cd build_linux64/Output
./amc_server
```

Connect a web browser to `http://[server-ip]:[port]` to access the web interface.

## Building Packages

### Client Distribution
CI builds the client for every client change on `develop` and `master` and publishes it to the GitHub release `client-artifacts`; the clean build scripts download it from there. To build it locally:
```bash
# Windows
Artifacts\build_client_svelte_clean.bat

# Linux
./Artifacts/build_client_svelte_clean.sh
```
Output: `Artifacts/clientdist/clientpackage_svelte.zip`, which the clean build scripts use as long as the client sources are unchanged.

### API Documentation
```bash
# Windows
Artifacts\build_apidocs_clean.bat

# Linux
./Artifacts/build_apidocs_clean.sh
```
Output: `Artifacts/apidocsdist/apidocspackage.zip`

## Examples

The `Examples/` directory contains sample system implementations:

- **LPBFSystem** - Laser Powder Bed Fusion system with BuR PLC and ScanLab scanners
- **MinimalSystem** - Minimal example for getting started

## Documentation

- [API Documentation](Documentation/API/) - REST API reference (RST/Sphinx format)
- [Configuration Schema](Documentation/Configuration/) - XML configuration schema
- [OpenAPI Spec](OpenAPI/AMCF_OpenAPI.json) - OpenAPI 3.0 specification

## Contributing

The Autodesk Machine Control Framework is an open source project. Contributions are welcome and we are looking for people that can improve existing functionality or create new integrations. See the [contributor's guide](CONTRIBUTING.md) for details.

## License

- Autodesk Machine Control Framework is licensed under [BSD-3-Clause](LICENSE.md)
- See [3rd Party Acknowledgements](3RD_PARTY.md) for third-party component licenses
