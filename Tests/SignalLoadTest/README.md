# Native state machine tests

From the extracted SDK's `Testing` directory, run the supplied example with the matching libraries in the adjacent `Dist` directory. On Windows use `amc_test.exe`.

```sh
./amc_test --testdefinition signalloadtest.xml --list
./amc_test --testdefinition signalloadtest.xml --test SignalDelivery --repeat 2 --junit results.xml
./amc_test --testdefinition manufacturing.xml --junit manufacturing-results.xml
./amc_test --testdefinition manufacturing.xml --test ResumeJob --repeat 3
```

The example sends 100,000 numbered signals with at most 1,024 requests in flight. Both machines verify sequence numbers starting at zero. Ping waits for every reply before sending the stop signal. Pong checks its total before accepting the stop. Each run gets a private working directory and SQLite database. The supervisor removes them after collecting the result.

## Manufacturing scenarios

The `mctest_manufacturingtest.cpp` plugin runs two independent instances. The controller sends commands and checks the acknowledged layer. The station owns a simulated drive, rejects out-of-order work and returns its completed layer on success or failure. Each instance has its own persistent checkpoint UUID.

| Case | Expected outcome |
| --- | --- |
| `ProductionCycle` | Connect, deposit layers 1–3, acknowledge the final count and disable the drive. |
| `SignalTimeout` | An unclaimed probe reaches the framework's timed-out phase. A late claim finds no message and subsequent commands succeed. |
| `DriverRecovery` | The drive disconnects before layer 2. Both instances retain layer 1, reset the drive and resume with layer 2. |
| `SafeAbort` | The same disconnect ends the job at layer 1. Both instances acknowledge shutdown. |
| `ResumeJob` | Stop after layer 1. Both machines recover that checkpoint in a fresh process and finish layers 2 and 3. |

### Overrides and restarts

Use an `override` to set a declared parameter after configuration and persistent data loading, before starting the selected threads. Paths use `instance.group.parameter`. For example, the following test uses the machines and libraries in `manufacturing.xml`.

```xml
<test name="ResumeJob" description="Resume a paused build" timeout="15000">
    <instance name="station"/>
    <instance name="controller"/>
    <override path="controller.job.mode" value="pause"/>
    <restart>
        <override path="controller.job.mode" value="resume"/>
        <override path="station.job.mode" value="resume"/>
    </restart>
</test>
```

One optional `restart` runs the same instances and terminal expectations in a second worker after the first succeeds. The workers share the case directory and SQLite database. Only the overrides for the current phase are applied. Choose nonpersistent parameters for temporary controls. Each phase has its own timeout and watchdog. The runner reports one JUnit result for both phases and retains both logs on failure. A new `--repeat` iteration always starts with a fresh directory.

## Writing a scenario

1. Build a C++ state machine plugin using the SDK's usual plugin sources and headers. See `mctest_signalloadtest.cpp` for the state factory and the instance data. Use `amc_test_support.hpp` from `PluginCpp` for assertions, counter checks, bounded signal waits and interruptible delays.
2. Place the plugin next to the test executable. In a copy of the XML, declare the library path without the platform extension. The runner replaces `%githash%` with its build revision. Relative library and resource paths start at the executable.
3. Declare the machines, signals and legal transitions. Give each test a unique name and a description. Select instances in startup order and specify their expected terminal states. The default is each instance's success state.

```xml
<test name="ReceiverFails" description="Receiver enters its failed state" timeout="5000" isolation="process">
    <instance name="pong"/>
    <expect instance="pong" state="fatalerror"/>
</test>
```

To run this example, replace the original test in a copy of the definition and change the default of Pong's `fault` parameter to `fail`. A terminal failure expectation applies to that instance only. Any route into its failed state satisfies it. A setup error, timeout, process crash or unexpected success fails the test. For a specific cause, check the relevant state or data inside the plugin.

With both instances selected, set `fault` to `duplicate` to repeat counter zero or `drop` to omit the second reply. Both should fail Ping. Restore `none` for normal delivery. The optional `delayms` parameter delays Pong's startup.

## Running and diagnosing tests

Repeat `--testdefinition FILE` for multiple definitions. Use `--group` with the XML filename without its extension and `--test` with a case-sensitive name. Older definitions use the description as the name. Listing parses XML without loading plugins.

The default timeout is 180,000 ms. Set it in the test or override it with `--timeout-ms`. The external watchdog allows another 30 seconds for startup and shutdown. Tests always run in separate processes. The runner returns a nonzero exit code for a failed test, invalid input, an empty selection or a report write error. JUnit distinguishes instance failures and timeouts from setup and worker errors.

Use trusted plugins only. Process isolation separates test state and limits hangs. Plugins still have access to the user's files and devices. Keep hardware scenarios separate from unattended simulations.
