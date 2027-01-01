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

To check the runner itself from the Linux build directory, use the native regression suite. It verifies exit codes, filtering, diagnostics, JUnit contents and the process watchdog.

```bash
cmake --build . --target amc_unittest_runner_fixture amc_runner_tests
./Output/amc_runner_tests --unit --junit runner-tests.xml
```

### Finding and rerunning a test

From the build directory, list cases without initializing fixtures, then run a group or a single case.

```bash
./Output/amc_unittest --list
./Output/amc_unittest --group ToolpathWaitTimes
./Output/amc_unittest --group ToolpathWaitTimes --test NominalValues --junit one-case.xml
```

Names are exact and case sensitive. Use the JUnit `classname` as the group and `name` as the test. A test name alone selects all matching groups. An empty selection or an unknown option fails. The XML records case durations in seconds, mandatory or optional status, and whether filters were active.

To check for order dependencies, run `./Output/amc_unittest --shuffle 5501 --repeat 3 --junit shuffled.xml`. Add `--list` in place of `--junit shuffled.xml` to preview the order. The default remains one pass in registration order.

* `--shuffle` takes a seed from 1 to 4294967295. It shuffles groups and the cases within each group. Replay with the same build, filters and seed because C++ standard libraries can implement shuffling differently.
* `--repeat` takes a count from 1 to 1000. Each pass creates fresh group fixtures in the same process. With shuffling enabled, each pass increments the seed, wrapping to 1. JUnit records the seed and distinguishes repeated cases by iteration. A later pass cannot erase a mandatory failure. To reproduce effects from earlier passes, replay the whole command.

### Runtime diagnostics

The [Runtime diagnostics workflow](.github/workflows/runtime-diagnostics.yml) checks `develop` daily at 02:23 UTC once the workflow is on the default branch. Manual runs use the selected revision. Supply a seed to replay a run or leave it blank to derive one from the Actions run ID. These jobs run independently of PR checks and coverage trends.

| Linux job | Unit tests | Software simulations |
|---|---|---|
| `address` (ASan with leak detection) | Full shuffled suite | Manufacturing and signal delivery once each |
| `undefined` (UBSan) | Full shuffled suite | Both once |
| `thread` (TSan) | StateControl and OperationRevisions | Both once |
| `stress` | Three shuffled passes | Ten manufacturing passes and three runs of 100,000 signal round trips |

From the root of a full Linux checkout, run `bash DevTools/runtime_diagnostics.sh address 5501`. Substitute any job name above. Each mode builds in its own directory. For a custom build, set `-DAMCF_SANITIZER=address`, `undefined` or `thread` with GCC or Clang on Linux and keep `ENABLE_COVERAGE` off.

Look in `build_coverage/diagnostics/<mode>/reports/` or the corresponding Actions artifact for the revision, seed, build logs, test output, JUnit and any per-process sanitizer logs. Check the last logged case if the process aborted before writing XML. A failed command, missing or empty JUnit file, or nonempty sanitizer log fails the job. The other jobs continue.

### UI component and event tests

UI maintainers own the mandatory `UIComponents` group. Build `amc_unittest` and run the group from the same build directory.

```bash
./Output/amc_unittest --group UIComponents --junit ui-components.xml
```

CMake builds the small C++ test plugin `amc_unittest_ui_plugin` and supplies its path to the runner. These cases load XML through the UI handler, inspect the frontend JSON and post events using the rendered widget IDs. They cover configuration errors, session isolation, list updates, form values and client actions. They use temporary SQLite databases and require no browser, example application or hardware.

### Control, revision and user service tests

The regular and instrumented PR jobs run these mandatory groups through `amc_unittest`. Each group creates isolated fixtures. Database tests use temporary SQLite files and the in-process LibMCData library. No machine plugin, external database or hardware is required.

| Group | Owner | Behavior under test | Example regression caught |
| --- | --- | --- | --- |
| `StateControl` | Control maintainers | State transitions, previous state, self-loops, worker shutdown, error logs, signal delivery and timeouts | `UndeclaredTransition` fails if the transition check is bypassed. `SignalDelivery` fails if a claim leaves the signal queued. |
| `OperationRevisions` | Data maintainers | Field and UUID diagnostics, concurrent edits, explicit overwrite, immutable snapshots, storage conflicts, restart and factory recovery | `ConcurrentEdits` fails if both editors can publish from the same base. |
| `UserService` | API maintainers | Role boundaries, self-service, minimum managers, the users endpoint, session activity and revocation | `MinimumManagers` fails if a change leaving exactly the required number is refused. `SessionExpiry` fails if cleanup expires a session at the timeout instead of one microsecond later. |

Use the group name to run a matrix locally. For example, from the build directory, run `./Output/amc_unittest --group OperationRevisions`. To verify a rule change, run the corresponding case before and after the change. Check the persisted state or session activity as well as the reported error. The concurrent edit test accepts either writer as the winner and requires exactly one conflict.

Use `CManualClock` for single-threaded timing tests. Advancing it moves both elapsed and UTC time. Signal reaction timeouts fire at the deadline, while sessions expire only after the deadline. The worker lifecycle test uses the real clock and waits for a callback before joining the thread.

### API and environment SDK tests

The native runner includes two mandatory groups that share the in-process configuration, temporary SQLite database and 3MF helpers in `Implementation/UnitTest/amc_unittests_apifixture.hpp`. Each case creates its own fixtures. Run from the build directory with the core resources and Lib3MF library staged by the unit test target.

```bash
./Output/amc_unittest --group APIContracts --junit api.xml
./Output/amc_unittest --group EnvironmentSDK --junit environment.xml
```

* API maintainers own `APIContracts`. It exercises login and revocation, user permissions, configuration assets and history, build jobs, execution snapshots, stream downloads and frontend events. `RejectedBuildUpdate` reads the persisted job name after the server rejects an unknown status.
* SDK maintainers own `EnvironmentSDK`. It exercises state, UI and simulated driver environments, telemetry lookup, parameter types, JSON, date arithmetic, data series, streams, user management, build geometry, attachments and versioned libraries. `LibraryVersions` checks that the API reports the same history after a stale edit is refused and an older version is restored.

The regular and instrumented jobs run both groups. The focused commands produce diagnostic results and do not establish coverage baselines.

### Operation sequences and plugin environments

The regular and instrumented jobs run these mandatory C++ groups. CMake builds a small resource package from [route.xml](Implementation/UnitTest/Resources/route.xml) so the SDK cases exercise the same resource loader used for machine recipes.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| `OperationSDK` | SDK maintainers | Type registration, parameter constraints, item order, XML and resource loading, validation, publication, revision conflicts and dispatch |
| `OperationEditor` | UI maintainers | Rendering the operation catalog, editing values, permission checks, malformed requests, history, import, export and factory reset |
| `PluginEnvironment` | SDK maintainers | Interactions between state, UI and driver plugins, including signals, permissions, alerts, journal variables, logs, resources and build execution |
| `UIComponents` | UI maintainers | Typed frontend properties, posted field values, session isolation and broadcasts from state code |

Run a focused group from the build directory with `./Output/amc_unittest --group OperationSDK`. Keep the build tree available for resource and plugin loading. Use the [manufacturing scenarios](Tests/SignalLoadTest/README.md#published-operation-sequences) to exercise dispatch in separate controller and station threads.

### Advanced UI tests

The [advanced UI tests](Implementation/UnitTest/amc_unittests_advancedui.cpp) run in the mandatory native suite. They use the test UI plugin, temporary SQLite storage and the in-process API. The layer and scene cases generate their own 3MF files. No browser, hardware or separate server is needed.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| `UILibrary` | UI and data maintainers | Browsing, archive filters, groups, permissions, selection, version conflicts, restoration, packages and operation slots |
| `UILayerView` | UI maintainers | Platform geometry, references, styling, navigation across three layers, disabled parts, machine updates and session isolation |
| `UIScene` | UI maintainers | Dynamic mesh registration, instance identity, transforms, build selection and invalid model references |
| `UIGraphics` | UI maintainers | Viewport bounds, raster and SVG layout, motion interpolation, clamping and invalid transforms |
| `UIForms` | UI maintainers | Validation metadata, session visibility, machine bindings, enumerations, asset and curve editors, UUID lists and rejected changes |
| `UIRequests` | API maintainers | Widget routing, session authorization, frontend payloads, plugin event dispatch and validation errors |

Run a group from the build directory with `./Output/amc_unittest --group UILibrary --junit library.xml`. For the complete inventory, omit `--group`. The [required test list](DevTools/required_tests.txt) protects the mandatory cases in CI.

#### Route and coverage notes

The [API factory](Implementation/API/amc_api_factory.cpp) registers `api/frontend`, `api/event`, `api/validate` and `api/widget` separately. The [older UI handler](Implementation/API/amc_api_handler_ui.cpp) still compiles, but the factory never registers it. `UIRequests/LegacyRoute` checks that `GET api/ui` returns 404. Keep its uncovered lines visible until maintainers decide whether to retire the implementation.

The [GL scene module](Implementation/UI/amc_ui_module_glscene.cpp) registers meshes from build jobs. Static resource registration in its XML model loader is commented out. The tests cover the active build path and the instance transform methods. They do not establish that static XML models render in a browser.

The library `loadentry` response uses `version` for the revision object and `protocolversion` for the protocol string. Other widget responses retain the ordinary `version` header. The layer viewer rejects indices outside the loaded toolpath before changing session state. Validation dispatch errors now return an API error instead of a successful validation result.

### Manufacturing data tests

These five mandatory C++ groups run in `amc_unittest`. The [3MF fixture](Implementation/UnitTest/amc_unittests_manufacturingfixture.hpp) generates two placements of one mesh, three layers, two kinds of scan paths and a recipe attachment. The upload and restart cases use the in-process API and temporary SQLite storage. They need no printer or external server.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| [ToolpathSDK](Implementation/UnitTest/amc_unittests_toolpathsdk.cpp) | SDK maintainers | Layer heights, part selection, polylines, hatches, profiles, exposure modifiers, custom attributes, XML and binary metadata, buffer sizes and invalid indices |
| [MeshGeometry](Implementation/UnitTest/amc_unittests_geometry.cpp) | SDK maintainers | Mesh registration and lifetime, vertex and face buffers, edge counts, winding, watertightness, disconnected shells and topology after reloading |
| [ModelGeometry](Implementation/UnitTest/amc_unittests_geometry.cpp) | SDK maintainers | Solid and support placement, nested transforms, triangle sets, rotations, scaling and local and world bounds |
| [BuildIntegrity](Implementation/UnitTest/amc_unittests_manufacturing.cpp) | Data maintainers | Execution status transitions, timing, filtering, journals, metadata and separation of job and execution attachments |
| [ManufacturingData](Implementation/UnitTest/amc_unittests_manufacturing.cpp) | API and data maintainers | API and SDK agreement, stored 3MF integrity, restart recovery, recorded part identity, result data and retries |

The API preview retains disabled parts and marks them with `disabled`. New SDK layer reads exclude those parts. Both interfaces reject a layer index equal to the layer count. The restart tests save the enabled part UUID on the execution, close the first context and reopen the same database to resolve the part and recover typed readings, PNG pixels and binary traces.

`EnsureStorageSHA256IsValid()` reads the stored file in 64 KiB blocks and checks its length and SHA-256 against the storage record. Validation preserves the stream position. A size or digest mismatch raises `LIBMCDATA_ERROR_INVALIDSHA256SUM`.

Run a focused group or one restart case from the build directory.

```sh
./Output/amc_unittest --group ManufacturingData --junit manufacturing.xml
./Output/amc_unittest --group ManufacturingData --test ReopenPartGeometry
```

Use the unfiltered suite to verify the [required CI inventory](DevTools/required_tests.txt).

### Machine configuration and recipe tests

The six groups below are mandatory in `amc_unittest`. They use the native SDK, the in-process data model and temporary SQLite databases. The build packages [a laser schema](Implementation/UnitTest/Resources/laser_schema.xsd) and [its defaults](Implementation/UnitTest/Resources/laser.xml) in `test_recipes.data`. Keep that file in the build tree when running the tests.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| [ConfigurationSDK](Implementation/UnitTest/amc_unittests_configuration.cpp) | SDK maintainers | Type registration, packaged resources, schema ownership, version history, iterator snapshots, activation and conflicting edits |
| [ConfigurationValues](Implementation/UnitTest/amc_unittests_configuration.cpp) | Control maintainers | Typed values, ranges, UUID lists, calibration curves, runtime mappings, synchronization and resets |
| [ConfigurationMigration](Implementation/UnitTest/amc_unittests_configuration.cpp) | Control and data maintainers | Direct and staged upgrades, unit conversion, moved settings, older software edits, restore and recovery from invalid values |
| [RecipeSDK](Implementation/UnitTest/amc_unittests_recipes.cpp) | SDK maintainers | Recipe versions, selection, working copies, import and export, loaded settings, operation sequence slots and snapshots |
| [ConfigurationAssets](Implementation/UnitTest/amc_unittests_configuration.cpp) | Data maintainers | Binary assets, class constraints, deduplication, historical references, verified reads and working directory exports |
| [ConfigurationLifecycle](Implementation/UnitTest/amc_unittests_recipes.cpp) | Control and data maintainers | Restart recovery, independent machine and recipe upgrades, restoration and a second restart after migration |

The [migration fixture](Implementation/UnitTest/amc_unittests_configurationfixture.hpp) records a speed of 0.8 m/s under schema 1. Schema 2 changes the unit to mm/s and schema 3 moves the setting to `Scan/Velocity`. Both a direct upgrade and a staged upgrade must yield 800 mm/s for that calibration. The tests also check that the original revision stays readable and a second restart preserves the converted value.

When older software saves an edit, the migration compares its settings with the defaults of the older schema. Values that differ from those defaults transfer to the newer document. Fields introduced in the newer schema keep their existing values. A selected recipe persists across restarts. Loading that recipe applies it to the running machine and records the loaded version in the configuration snapshot.

Run a group or the combined upgrade scenario from the build directory.

```sh
./Output/amc_unittest --group ConfigurationMigration --junit migrations.xml
./Output/amc_unittest --group ConfigurationLifecycle --test UpgradeBoth
```

### Image processing, data tables and file streams

Stage 7.6 adds 165 mandatory C++ tests to `amc_unittest`. These groups use in-memory images, temporary working directories and the in-process SQLite data model. They require no camera, hardware driver or external database.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| [ImagePixels](Implementation/UnitTest/amc_unittests_imageprocessing.cpp) | SDK maintainers | All 16 import and export combinations of grayscale, RGB16, RGB24 and RGBA, padded rows, YUY2 conversion, DPI and format changes |
| [ImageCodecs](Implementation/UnitTest/amc_unittests_imageprocessing.cpp) | SDK maintainers | PNG and JPEG options, dimensions, pixel values, malformed input, buffer sizing and stream output |
| [TableRows](Implementation/UnitTest/amc_unittests_tableexport.cpp) | Data maintainers | Typed reads, column metadata, unequal lengths, zero padding, removal and binary round trips |
| [TableCSV](Implementation/UnitTest/amc_unittests_tableexport.cpp) | Data maintainers | Separators, quoted headers, numeric limits, rounding and the 4,096-row chunk boundary |
| [TableScatter](Implementation/UnitTest/amc_unittests_tableexport.cpp) | Data and SDK maintainers | All eight column types, axis transformations, bounds, channel values, iterator snapshots and release |
| [WorkingFiles](Implementation/UnitTest/amc_unittests_fileio.cpp) | Control maintainers | File ownership, cleanup, buffered writes, byte counts, decimal precision and line endings |
| [TemporaryStreams](Implementation/UnitTest/amc_unittests_fileio.cpp) | Data maintainers | Random writes, seeking, partial reads, chunked copies, finalization and reopening stored streams |
| [ZIPWriter](Implementation/UnitTest/amc_unittests_fileio.cpp) | Data maintainers | Entry and archive lifetimes, stale handles, binary copies, repeated reads and discard |
| [ExportPipeline](Implementation/UnitTest/amc_unittests_tableexport.cpp) | Data and SDK maintainers | Reloading a binary table, calculating a plot from restored data and reopening an archive containing CSV and PNG entries |

The pixel tests compare both directions against independently specified bytes. RGB16 stores five red bits in the low end of the word, six green bits and five blue bits, low byte first. JPEG tests allow small color differences from compression. The archive test closes the original database context before reading the CSV and decoding the PNG in a fresh context.

Finishing a ZIP entry leaves the archive open. Starting another entry also closes the preceding entry. A buffered file writer counts accepted bytes before flushing and rejects writes after `Finish()`. Fixed-point output uses a decimal point and the requested number of fractional digits, up to 1,074 for a binary64 value.

Run individual groups or a single restart scenario from the build directory.

```sh
./Output/amc_unittest --group ImagePixels --junit pixels.xml
./Output/amc_unittest --group TableScatter --junit scatter.xml
./Output/amc_unittest --group ZIPWriter --junit zip.xml
./Output/amc_unittest --group ExportPipeline --test ArchiveReopen
```

### TCP/IP and Modbus TCP communication

Stage 7.7 adds 137 mandatory [C++ communication tests](Implementation/UnitTest/amc_unittests_communication.cpp). The [loopback device](Implementation/UnitTest/amc_unittests_loopback.hpp) binds only to `127.0.0.1` on an OS-assigned port. It uses real sockets and requires no PLC, external service, fixed port or extra test framework. CI runners need permission to open local loopback connections.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| TCPIPConnection | SDK maintainers | Endpoint metadata, refused connections, handle lifetimes, independent sessions and reconnects |
| TCPIPTransmission | SDK maintainers | Binary and fragmented transfers, readiness, fixed and variable reads, packet ownership and buffer sizes |
| ModbusProtocol | Control maintainers | Functions 01, 02, 03, 04, 08, 0F and 10 (hex), wire byte order, bit packing, transaction IDs and quantity limits |
| ModbusData | SDK maintainers | Relative indexing, base addresses, register and bit snapshots, empty results and short buffers |
| CommunicationRecovery | Control maintainers | Timeouts, closed sockets, partial frames, exception replies, mismatched acknowledgements and recovery |
| DriverCommunication | Control and SDK maintainers | SDK connection factories, simulated register readback, digital I/O, restarts and driver lifetimes |

The simulator accepts a connection before a test exchanges data. Use `transact` for one expected Modbus request and reply, or `run` for a custom peer script. The simulator checks the request bytes independently of the SDK and echoes the transaction ID. Its worker propagates peer errors to the test and closes the session if the client stalls.

A TCP read timeout returns an empty packet. If a fixed-length read has already received a prefix, the next read can consume it. Reconnecting discards that prefix. An incomplete or uncorrelated Modbus frame closes the connection to prevent a late response from being mistaken for the next transaction. A complete device exception reports an SDK error and leaves the session available.

The SDK checks address ranges before converting them to 16-bit fields. Reads accept up to 2,000 bits or 125 registers. Multiple-register writes accept up to 123 words in line with the [Modbus application protocol](https://www.modbus.org/file/secure/modbusprotocolspecification.pdf). The existing SDK limit of 1,024 coils per write remains in place.

Run from the build directory.

```sh
./Output/amc_unittest --group ModbusProtocol --junit modbus.xml
./Output/amc_unittest --group CommunicationRecovery --shuffle 7701 --repeat 3 --junit recovery.xml
./Output/amc_unittest --group DriverCommunication --test RegisterReadback
```

### External process tests

Stage 7.8 adds 104 mandatory [C++ tests](Implementation/UnitTest/amc_unittests_process.cpp). CMake builds [amc_process_fixture](Implementation/UnitTest/amc_process_fixture.cpp) with `amc_unittest`. The tests copy that executable into private working directories. Run them from the build tree on a filesystem that permits execution. The helper uses fixed operations and relative files. It requires no shell scripts, network access or installed processor.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| ProcessConfiguration | SDK maintainers | Variable validation, ordering, limits and configuration changes after launch |
| ProcessLifecycle | Control maintainers | Arguments, environment, state transitions, exit codes, runtime and failed launches |
| ProcessTermination | Control maintainers | Deadlines, cancellation, destruction, repeated stops and subsequent runs |
| ProcessOutput | Control maintainers | Stream routing, verbosity, fragmented lines, final bytes and simultaneous large writes |
| ProcessDirectoryIntegration | SDK maintainers | Selected directories, managed and unmanaged files, output adoption and cleanup |
| ExternalProcessing | Data and SDK maintainers | CSV processing, binary round trips, persistence, database reopen and failure recovery |

The helper signals readiness with a file and waits for release for at most 10 seconds. Tests bound their own polling at 15 seconds. The controller measures runtime from launch through cleanup using a monotonic clock. It stops and waits for the direct child. It does not manage a tree of descendant processes. A normal nonzero exit is `ProcessFinished`. The core exposes the exit code. Check expected output before accepting results through the SDK.

The Ubuntu unit and coverage jobs run all six groups. The Windows job runs them separately, checks each JUnit report against [the mandatory inventory](DevTools/required_tests.txt), and uploads `windows-process-tests`. These filtered reports stay separate from the full-suite coverage baseline.

From the build directory, run individual checks with the native runner.

```sh
./Output/amc_unittest --group ProcessTermination --shuffle 7801 --repeat 3 --junit termination.xml
./Output/amc_unittest --group ProcessOutput --test LargeStderr
./Output/amc_unittest --group ExternalProcessing --test ReopenDataset
```

### Telemetry recording and history tests

Stage 7.9 adds 100 mandatory [C++ telemetry tests](Implementation/UnitTest/amc_unittests_telemetrysdk.cpp) to `amc_unittest`. The tests use isolated SQLite journals, the generated LibMCData bindings and the historic journal SDK. A manual clock drives scope durations and minute boundaries without sleeps.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| TelemetryChannels | SDK maintainers | Channel registration, type conversion, state and driver namespaces, marker identity |
| TelemetryRecording | Control maintainers | Scope cleanup, concurrent writers, archive retries, disabled recording, shutdown and reopen |
| TelemetryStorage | Data maintainers | Sparse chunk IDs, time boundaries, raw entries, invalid writes and read-only chunks |
| TelemetryHistory | Data and SDK maintainers | Session timestamps, snapshots, metadata and description lookups |
| TelemetryIntervals | SDK maintainers | Marker pairing, filtering, incomplete or malformed events, iteration and cloning |
| TelemetryStatistics | Data maintainers | Counts, window boundaries and duration aggregates |

**Reading a session**

- Timestamps are microseconds since session start. The reported lifetime includes the idle period before the first stored chunk and extends to the last stored chunk's end.
- Enumerate channel names using zero-based positions. Use the stored channel ID returned by `FindChannelByIdentifier` for LibMCData queries.
- `GetChunkCount` counts stored chunks. Obtain their IDs with `FindChunksInTimeRange` and pass those IDs to `GetChunkInformation` or `ReadChunkData`. Empty time buckets can leave gaps. A missing ID now raises an error when requesting metadata.
- Interval queries include completed pairs with both endpoints inside the inclusive range. Statistics count instant markers separately. A statistics end time of zero means the end of the session.
- A failed periodic archive write leaves the chunk queued for retry. When the writer is released, it makes a best-effort attempt to persist each remaining chunk. Shutdown cannot report a storage failure to the caller.

Run focused checks from the build directory.

```sh
./Output/amc_unittest --group TelemetryRecording --repeat 3 --shuffle 7901 --junit recording.xml
./Output/amc_unittest --group TelemetryIntervals --test ReusedMarkerIDs
./Output/amc_unittest --group TelemetryHistory --test ReopenHistory
```

### Visualization and data delivery API tests

Stage 7.10 adds 123 mandatory [C++ tests](Implementation/UnitTest/amc_unittests_visualization.cpp) to `amc_unittest`. They use isolated SQLite databases, the SDK and the in-process API handlers. No browser, external server or hardware is required. The regular and coverage jobs run the groups through the existing runner. The [mandatory test inventory](DevTools/required_tests.txt) protects against accidental removal or downgrading.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| MeshGeometryAPI | API maintainers | Triangle winding, face order, signed coordinates and mesh lifetime |
| MeshEdgesAPI | API maintainers | Open boundaries, sharp folds, flat seams and exact response size |
| PointCloudAPI | API and data maintainers | Axis transforms, binary coordinates, CSV and Parquet downloads |
| PointChannelAPI | API and data maintainers | Numeric arrays, missing channels, reserved names and non-finite values |
| ImageAPI | API maintainers | Public image access, PNG and JPEG content, partial uploads and deletion |
| DataSeriesAPI | Control and API maintainers | Timestamp conversion, sample order, replacement, clearing and release |
| VisualizationIntegration | SDK and API maintainers | SDK resources, authentication, request lifecycle, short buffers and snapshots |

**Reading visualization responses**

- The image route permits public reads. The other five routes require a session. Malformed UUIDs and unexpected path segments return HTTP 400. A valid UUID for a missing resource returns HTTP 404.
- Binary responses contain 32-bit floats. Mesh geometry contains three XYZ vertices per face. Each visible edge contains two XYZ endpoints. Open boundaries and edges with a stored angle greater than 45 degrees are visible.
- Point clouds contain XY pairs. Append `/csv` or `/parquet` to the point cloud URL to download a table. Data series contain pairs of time in seconds and sample value.
- Point channel JSON includes `protocol` and `version`. A missing channel on an existing plot returns only those fields. Columns with either reserved name or any NaN or infinite value are omitted in full. This preserves point indices in the remaining arrays.

Run focused checks from the build directory.

```sh
./Output/amc_unittest --group MeshEdgesAPI --test PanelBoundary
./Output/amc_unittest --group PointChannelAPI --test NonFinite
./Output/amc_unittest --group VisualizationIntegration --repeat 3 --shuffle 71001 --junit visualization.xml
```

### Signal lifecycle and state machine reliability

Stage 7.11 adds 121 mandatory [C++ signal tests](Implementation/UnitTest/amc_unittests_signallifecycle.cpp). Each case has an isolated SQLite database and a manual clock. The integration cases step a controller and motor through real plugin callbacks using the [shared state machine fixture](Implementation/UnitTest/amc_unittests_scriptedmachine.hpp). The separate [signal load test](Tests/SignalLoadTest/README.md) exercises concurrent delivery.

| Group | Owner | Behavior under test |
| --- | --- | --- |
| SignalLifecycle | Control maintainers | Phase changes, immutable terminal results, registration, finalization and timing statistics |
| SignalQueue | Control maintainers | FIFO order, capacity, selective removal, duplicate IDs and independent queues |
| SignalTimeout | Control maintainers | Deadline boundaries, stale handlers, mixed deadlines and recovery |
| SignalArchive | Control and data maintainers | Retention, archive counts, writer payloads, cleanup and object lifetime |
| SignalTriggerSDK | SDK maintainers | Trigger eligibility, retries, timeout limits, polling and queue sizes |
| SignalHandlerSDK | SDK maintainers | Typed parameters, results, errors and agreement between sender and receiver |
| SignalIntegration | Control and SDK maintainers | Two-way commands, UUID lookup, cancellation and work resumed across callbacks |

**Signal handling rules**

- A full queue leaves a prepared trigger available for retry. Once submitted, a trigger cannot be reused, even after archival. Both `TryTrigger` methods return `false` on resubmission. `Trigger` raises an error.
- A reaction timeout applies while a command is queued. A claim or direct reply at or after the deadline transitions the command to `TimedOut`. Work already in progress may finish later.
- `WaitForSignal` and `GetUnhandledSignal` peek at pending work. `ClaimSignalFromQueue` moves the request into processing and releases queue capacity. `GetUnhandledSignalByUUID` only returns a queued request belonging to the current machine. Optional lookups return an empty handle for missing, expired or inactive IDs.
- `WaitForHandling(0)` polls once. A completed wait can indicate success, failure, timeout or cancellation. Check `GetSignalPhase()` before using results.
- Retention starts when a signal becomes handled, failed, cleared or timed out. Archival removes the live UUID and counts the signal once. The normal context drains the archive queue without a persistent writer.

Run focused checks from the build directory.

```sh
./Output/amc_unittest --group SignalTimeout --test LateResult
./Output/amc_unittest --group SignalArchive --test CountOnce
./Output/amc_unittest --group SignalIntegration --repeat 3 --shuffle 71101 --junit signals.xml
```

### Advanced machine parameters and SDK data integrity

Stage 7.12 adds 128 mandatory [native C++ cases](Implementation/UnitTest/amc_unittests_parameterintegrity.cpp). The fixtures use the state and UI SDKs with isolated SQLite storage. Scripted callbacks use a manual clock. Each group links to its offline presentation with one page per registered test.

| Group | Cases | Owner | Behavior under test |
| --- | ---: | --- | --- |
| [EnumerationSDK](Tests/Presentations/EnumerationSDK.html) | 18 | API maintainers | Catalog metadata, option status, replacement chains and lookup errors |
| [EnumParameterSDK](Tests/Presentations/EnumParameterSDK.html) | 16 | Control maintainers | Typed access, selection rules, warning severity and suppression per parameter path |
| [ScalarFunctionSDK](Tests/Presentations/ScalarFunctionSDK.html) | 29 | Data maintainers | Calibration, interpolation, inverse evaluation, paired buffers and serialization |
| [UUIDListParameterSDK](Tests/Presentations/UUIDListParameterSDK.html) | 18 | Data maintainers | Normalization, ordering, membership, declaration limits and snapshot ownership |
| [AssetParameterSDK](Tests/Presentations/AssetParameterSDK.html) | 13 | Data maintainers | Configuration mapping, file class, schema ownership, payload and replacement |
| [UIParameterBinding](Tests/Presentations/UIParameterBinding.html) | 22 | API maintainers | Operator input, bound declarations, posted values and validation errors |
| [ParameterIntegration](Tests/Presentations/ParameterIntegration.html) | 12 | Control, data and API maintainers | Configuration activation, synchronization, UI handoff and scripted state transitions |

A state plugin may restore a deprecated option and receive a warning. A bound form can retain that option only while it is the live selection. Retired keys require explicit resolution, including when a historical configuration is synchronized. A list returned by the SDK is a snapshot. Call the setter to apply edits.

Run focused checks from the build directory.

```sh
./Output/amc_unittest --group ScalarFunctionSDK --test ShortY
./Output/amc_unittest --group UIParameterBinding --test NewLegacy
./Output/amc_unittest --group ParameterIntegration --repeat 3 --shuffle 71201 --junit parameters.xml
```

Open the [unit test descriptions](Tests/Presentations/index.html) in a browser to browse groups or search for a test by name and description. The offline index and presentations are also published under `unit-tests/` with the project website. Run `python -B DevTools/presentation_site.py --refresh` after adding or renaming tests in a presentation.

See the [investigation register](Documentation/Architectural-Weaknesses.md), [presentation creation guide](Tests/Presentations/CREATE_PRESENTATION.md) and [presentation audit guide](Tests/Presentations/SCAN_PRESENTATIONS.md).

### LibMC context tests

The five mandatory groups use temporary SQLite databases and the native C++ runner. Building `amc_unittest` also builds `amc_unittest_context_plugin`, which supplies state callbacks and the MinimalSystem UI through the regular plugin loader. Keep the build tree in place when running these tests. They require no hardware or running server.

| Group | What it checks |
| --- | --- |
| `MCConfiguration` | Machine and test XML, driver registration, states, transitions, signals and telemetry |
| `MCLifecycle` | Repeated starts and stops, partial startup, plugin failures and release with workers running |
| `MCParameters` | Typed overrides, read-only aliases, copied groups, persisted values and configuration mappings |
| `MCAccess` | First-run setup, password policy, role migration, permissions and languages |
| `MCInterface` | Request handling, authorization, response buffers, log severity, resources and streams |

Run a group from the build directory, for example `./Output/amc_unittest --group MCLifecycle --junit lifecycle.xml`. For startup regressions, compare `Restart` with `PartialStartup`. The latter starts one machine independently, forces a group start to fail, then verifies that the original machine keeps running and the group can start again after it stops. `ContextRelease` checks that destroying the context releases a running worker.

### Image and journal regression tests

Run `./Output/amc_unittest --group ImageData` or `./Output/amc_unittest --group StateJournalReader` from the build directory. Both groups are mandatory and require no hardware.

* `ImageData` checks channel order, alpha preservation, row strides, cropped transfers, RGB and YUY2 conversion, inclusive rectangles, malformed buffers and PNG round trips. Packed grayscale cases use odd widths to exercise byte boundaries across rows.
* `StateJournalReader` writes real journal chunks and reopens a temporary SQLite model. Tests cover typed samples, aliases, rounding, time buckets, cache eviction, empty sessions, overlapping timestamps and gaps. The interrupted-write case appends an unindexed partial record and verifies that the last committed sample remains readable.

### Pull request test quality

Open **Build and Test → Test quality and reliability** for the decision, changed lines, missing cases and slowest tests. The job runs after the native, client, integration and coverage jobs, including when a dependency fails. The C++ runners still execute directly. The two client suites use Node's built-in JUnit reporter.

| Check | Initial policy |
| --- | --- |
| Required job fails or is skipped, a report is missing or invalid, a case is skipped, or a required case fails, disappears or becomes optional | Block |
| Regular and instrumented unit registrations differ, the PR diff is stale or mandatory instrumentation is missing | Block |
| At least 10 measured executable production lines change | Flag coverage below 80% |
| 1–9 measured lines change | Review the individual misses. Zero measured lines gives N/A |
| Production line coverage drops more than 0.2 percentage points against a comparable successful baseline | Flag the drop. Without a comparable baseline the change is N/A |
| An individual production module loses more than 0.5 percentage points in lines, functions or branches | Flag each affected metric independently, even when total production coverage improves |
| A changed file falls outside the trace or a critical change lacks test evidence | Flag for review |

For changes to state control, operation revisions or user access, include two distinct passing mandatory unit cases in the PR body before the run starts. Use exact names on separate lines, for example

```text
Positive test: StateControl/DeclaredTransition
Negative test: StateControl/UndeclaredTransition
```

CI checks the names against the run. Reviewers verify that the assertions cover both outcomes of the changed rule. The summary shows coverage before and after the change, missed executable lines by file, and the number of additional lines needed to meet the changed-line threshold. A single percentage indicates that a compatible baseline is unavailable.

#### Calibrating the PR gates

[test_quality.json](DevTools/test_quality.json) controls each entry in `pr_gates` independently. All seven start in `advisory` mode. `changed_lines`, `production_drop` and `unmeasured` cover changed lines, production line regressions and missing trace entries. `critical_tests` checks the PR evidence. The three `module_*` entries compare each module with its own baseline for that metric. For example, adding `"Implementation/Core": {"lines": 0.25}` inside `module_drop_pp.overrides` changes the Core line tolerance only. The other metrics inherit their defaults. A drop exactly at the limit passes.

Review the **PR gates** table weekly. Each gate counts complete PR first attempts that could evaluate it, including attempts that would be blocked by that gate. The rolling 28-day window has four seven-day intervals. The report counts intervals with at least one observation and shows how often the gate flagged a run. Older reports without gate data, incomplete inputs, retries and different toolchains, filters or policy thresholds do not provide calibration evidence. Checks that need a baseline stay N/A when comparisons are unavailable.

After four weeks, review false positives, sample sizes and missed regressions. Change a single gate to `blocking` in a reviewed PR when the evidence supports it. The setting affects PRs only. No gate switches automatically. Required jobs, test failures and report integrity checks keep their existing behavior. Requiring the quality job for merges is a separate branch protection setting.

The [required inventory](DevTools/required_tests.txt) protects individual test identities. Compare it with `observed-tests.txt` from a complete passing run when adding or renaming tests. Update the inventory in the same PR and explain any removals. The instrumented unit suite must match the regular suite and needs no duplicate entries.

### Test reliability

Each `test-quality-N` artifact records attempt N in `sample.json`, with a readable `quality.md` and per-case statistics in `quality.json`. The [reliability dashboard](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/reliability/) publishes aggregate results on the next eligible `develop` deployment. Open the linked workflow run for case names and diagnostics.

* The rolling 28-day window uses available artifacts from the latest 50 workflow runs, searching up to 600 recent artifacts. Older runs without samples cannot be reconstructed. Missing history produces a warning if retrieval fails.
* First-attempt failure rates count failures and errors among executed cases. Partial runs contribute reported cases only. Regular and instrumented results are separate. A later pass in the same run counts as a recovery and preserves the original failure. A case with both failures and passes is marked intermittent for investigation.
* The nearest-rank 95th percentile uses passing first attempts for case timings and workflow creation to the start of assessment for PR durations. Cases taking at least five seconds are flagged for weekly review.
* The timing check compares the median of the latest three passing observations with the preceding five, using complete first attempts. Increases of at least 50% and at least 0.5 seconds are flagged. Adjust the windows and thresholds under `timing`. Cases with failures in two or more first attempts are listed separately, including simulation cases. These maintenance warnings never block a PR.
* Optional unit failures remain visible. A temporary quarantine tracks an existing optional case in `quarantines` using `case` (exact `unit/Group/Name`), `owner`, `issue` (e.g. `#123`), `start` and `expires` (UTC dates in YYYY-MM-DD). The expiry date is exclusive and at most 14 days after the start. Fix and remove the entry before expiry. Invalid or expired entries block CI. Quarantine never skips execution or excuses a mandatory failure.

To replay downloaded reports locally, use a fresh directory and the revision recorded in `coverage-report/coverage-summary.json`. This offline check omits GitHub job status, PR metadata and historical lookups.

```bash
gh run download RUN_ID --dir build_coverage/reports
python3 -B DevTools/test_quality.py build_coverage/reports build_coverage/quality --revision TESTED_SHA
python3 -B -m unittest discover -s DevTools -p 'test_*.py'
```

### Public unit test coverage

The [dashboard](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/) shows the latest published `develop` revision, passing tests and production coverage. Search for a module or file to open its annotated source. The [full LCOV report](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/latest/) also includes test code, so its totals differ from the dashboard and badges.

The [history](https://autodesk.github.io/AutodeskMachineControlFramework/coverage/history/) starts with the first publication. Each successful publication reads the previous totals from `coverage/history.json` on Pages and replaces any entry for the same commit. Choose a module to track lines, functions and branches, or select **Tests** for the full unit suite count. Earlier publications without module counts display gaps. The graph separates measurements when the toolchain or filters change. Only the latest report retains source pages.

The **Reliability** page includes aggregate gate counts from `readiness.json`. Case names, PR text and individual failure diagnostics stay in the CI artifacts.

**Build and Test** validates eligible reports on pull requests and keeps their results in Actions artifacts. On `develop`, after all required jobs and quality checks succeed, the workflow publishes the project website and coverage together if the tested commit is still current. Failed or ineligible runs leave the previous site in place. To republish, run **Build and Test** manually on `develop`. If restoring the history fails, check the deployed JSON before retrying.

To preview an eligible report from a clean checkout after running `./coverage_linux.sh`, choose a new output directory and open its `index.html`. The command reads the GitHub repository from `origin`. For other remote names, pass `--repository OWNER/REPO` directly. The optional `--history` argument accepts a previously published `history.json`. Add `--reliability build_coverage/quality/reliability.json --readiness build_coverage/quality/readiness.json` to include replay results.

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

Production covers measured files in `Implementation` and `Drivers` excluding the unit and system test runners. A missing file has unknown coverage. An absent branch denominator displays as N/A. Function trends use raw LCOV counters including aliases. When genhtml marks extra functions hit based on line activity, the summary shows both totals and the affected locations. A missing compiled implementation source, a previously measured file that still exists but disappears from a comparable trace, or an empty production line or branch inventory fails the measurement.

LCOV can encounter conflicting exception tags when merging C++ branch records. The summary counts these warnings and keeps branch coverage enabled. Other LCOV `mismatch` diagnostics fail the measurement. See `lcov.log` for details and compiler metadata warnings.

### Component and simulation tests

The integration maintainers own `ComponentBoundaries`. The group loads the core resources, configures an in-process API over temporary SQLite storage and uploads a one-layer 3MF. It checks job listings, stored data, and a refused update. File uploads cover missing checksums and unsupported contexts. A parsed XML form exercises event handling, snapshot changes and repeated updates.

The driver maintainers own `ScanLab_RTC4CommandBuffer/RecordedSequence` and `InterruptedSequence`. A recording sink checks command ordering, duplicate suppression, queue timeout and a simulated disconnect. Hosted jobs use software simulation only. Run hardware-dependent definitions separately in a supervised, isolated environment.

The [manufacturing suite](Tests/SignalLoadTest/README.md#manufacturing-scenarios) runs 26 scenarios with a controller and a simulated station in separate state machine threads. They exercise ordered motion, queue pressure, cancellation, interlocks, failed resets and bounded retries. Seven scenarios use published operation sequences. Five scenarios start a second worker process on the same SQLite database to check recovery, including a deposit that completed before its acknowledgement failed. The integration and packaged SDK runs both require every scenario.

From the repository root, run the hardware-independent simulations on Linux with

```bash
DevTools/coverage_linux.sh --testdefinition Tests/signalloadtest.xml --testdefinition Tests/manufacturing.xml
```

For both suites and a file comparison, use a clean checkout and run

```bash
./coverage_linux.sh --testdefinition Tests/signalloadtest.xml --testdefinition Tests/manufacturing.xml
```

The native C++ runner executes the signal simulation twice. Each run checks 100,000 ordered round trips in a separate process with its own temporary directory and database. After coverage capture, the regression suite verifies failure reporting, cleanup, timeouts, missing and duplicated replies, expected terminal states and test selection. The tests run directly without CTest or Python. Linux coverage reporting still uses Python.

The [state machine testing guide](Tests/SignalLoadTest/README.md) explains how to add scenarios, inject faults, configure restarts and set deadlines. The developer package includes the runner, both plugins, example sources and the guide in `Testing/`. Shared C++ helpers are in `PluginCpp/amc_test_support.hpp`.

To run without LCOV, start with an existing build tree with the framework headers staged. On Windows, use

```powershell
cmake -S . -B build_win64 -DINCLUDE_TESTS=ON
cmake --build build_win64 --config Release --target amc_test libmctest_signalloadtest libmctest_manufacturingtest libmc libmcdata create_core_resources amc_runner_tests
./build_win64/Output/amc_test.exe --testdefinition Tests/signalloadtest.xml --list
./build_win64/Output/amc_test.exe --testdefinition Tests/signalloadtest.xml --test SignalDelivery --repeat 2 --junit build_win64/system-tests.xml
./build_win64/Output/amc_test.exe --testdefinition Tests/manufacturing.xml --junit build_win64/manufacturing-tests.xml
./build_win64/Output/amc_test.exe --testdefinition Tests/manufacturing.xml --test RestartUnconfirmedCommit --repeat 3
./build_win64/Output/amc_runner_tests.exe --system Tests/signalloadtest.xml --junit build_win64/system-runner-tests.xml
```

The `integration-report` artifact contains the simulation logs and separate LCOV and summary files. The `coverage-reach` artifact lists production files with at least one executed line in each suite, including files reached by just one. A missing file may be outside the other suite's build. The local equivalents are `build_coverage/integration/` and `build_coverage/comparison/`. Only unit coverage feeds the baseline.

CI runs the two client suites in separate Node 22 jobs. Run `npm --prefix Client/tests test` and `npm --prefix Client/svelte test` locally. Client results stay separate from C++ coverage.

### Comparing runs

The Build and Test workflow publishes the coverage table in the Actions summary. Pull request checks highlight missed changed lines. The denominator includes only added or modified production lines with LCOV line records since the merge base. Changed source files absent from the trace are listed separately. The PR workflow measures GitHub's checked-out merge result. The PR gates table shows which checks are advisory or blocking.

After coverage capture, CI looks for the `coverage-baseline` artifact from a successful push of the exact merge base. A pending push or transient lookup failure gets up to four retries at 30-second intervals. With no compatible baseline, the report omits deltas and retains changed-line coverage. Only complete, clean, unfiltered unit runs with passing tests in the default order are eligible. Failed tests still trigger diagnostic capture where possible and keep their original exit status. To compare locally, save the previous JSON outside the current output directory and set `COVERAGE_BASELINE` to that file. With `COVERAGE_BASE` set, the baseline revision must equal the merge base.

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
