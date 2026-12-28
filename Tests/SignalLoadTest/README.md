# Native state machine tests

From the extracted SDK's `Testing` directory, run the supplied example with the matching libraries in the adjacent `Dist` directory. On Windows use `amc_test.exe`.

```sh
./amc_test --testdefinition signalloadtest.xml --list
./amc_test --testdefinition signalloadtest.xml --test SignalDelivery --repeat 2 --junit results.xml
```

The example sends 100,000 numbered signals with at most 1,024 requests in flight. Both machines verify sequence numbers starting at zero. Ping waits for every reply before sending the stop signal. Pong checks its total before accepting the stop. Each run gets a private working directory and SQLite database. The supervisor removes them after collecting the result.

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
