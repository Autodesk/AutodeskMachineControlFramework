# Native state machine tests

From the extracted SDK's `Testing` directory, run the supplied example with the matching libraries in the adjacent `Dist` directory. On Windows use `amc_test.exe`.

```sh
./amc_test --testdefinition signalloadtest.xml --list
./amc_test --testdefinition signalloadtest.xml --test SignalDelivery --repeat 2 --junit results.xml
./amc_test --testdefinition manufacturing.xml --junit manufacturing-results.xml
./amc_test --testdefinition manufacturing.xml --test ResumeJob --repeat 3
./amc_test --testdefinition manufacturing.xml --test RestartUnconfirmedCommit --repeat 3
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
| `DuplicateLayer` | Refuse a second copy of layer 1, keep both checkpoints at 1 and finish the build in order. |
| `SkippedLayer` | Refuse layer 3 until layer 2 completes. |
| `QueueBackpressure` | Fill both command slots. Reject a third deposit, drain in order and retry the same signal successfully. |
| `CancelQueuedLayers` | Clear both queued deposits before motion. Both signals reach `Cleared`, and the next build starts at zero. |
| `ExpiredLayer` | Let the first deposit expire before the station claims it. Only the replacement can commit layer 1. |
| `DelayedCompletion` | A short caller wait expires while the command remains `InProcess`. Complete it once under its original UUID. |
| `CancelInFlight` | Cancel a claimed deposit before motion. The command fails and both workers stop at layer 1. |
| `InterlockTrip` | Trip the simulated interlock before layer 2. Refuse reset and further motion while the interlock remains latched. |
| `ResetFailure` | A disconnect followed by a refused reset stops both workers at layer 1. |
| `RetryExhausted` | Disconnect again on the single permitted retry and stop with the drive disabled. |
| `UnconfirmedCommit` | Commit layer 2 but return a failed reply with no usable position. Query station status before proceeding to layer 3. |
| `RestartUnconfirmedCommit` | Stop with controller checkpoint 1 and station checkpoint 2. Reopen SQLite in a new process, confirm layer 2 and deposit only layer 3. |
| `RestartAfterAbort` | Restart after a disconnect before layer 2. Both workers resume from layer 1. |
| `RestartCheckpointMismatch` | Override the controller checkpoint to 2 on restart while the station remains at 1. Reject the connection and leave the drive disabled. |

### Published operation sequences

The controller registers the `coat` operation, publishes a three-layer recipe and dispatches each enabled step to the `deposit` state. The independent station checks the layer number before moving. After recovery the controller advances the cursor over acknowledged steps without sending another deposit.

| Case | Expected outcome |
| --- | --- |
| `SequenceOrder` | Dispatch layers 1, 2 and 3 in order and reach the completed state. |
| `SequenceSkipDisabled` | Skip a disabled duplicate of layer 1 before dispatching layer 2. |
| `SequencePause` | Pause at the first checkpoint, confirm the station position and resume at layer 2. |
| `SequenceFault` | A disconnect before layer 2 fails the execution and leaves both checkpoints at 1. |
| `SequenceRetry` | Reset after that disconnect and complete the recipe without repeating layer 1. |
| `SequenceRevision` | Change the next layer in a new revision. The running recipe still completes revision 1 in order. |
| `SequenceRestart` | Recover the published sequence and both checkpoints in a fresh worker process and complete only the remaining deposits. |

### Injecting faults

The `controller.job.mode` override selects the command sequence and expected outcome. The independent `station.job.mode` override selects the simulated equipment behavior. For example, `recover` with `disconnect` expects a failed deposit, a successful reset and one retry. Removing the disconnect makes this test fail. Unknown modes also fail the scenario.

The station uses `ClaimSignalFromQueue` to move a command into `InProcess`. In `gated` mode it waits on a separate `release` signal before claiming queued motion. In `hold` mode it first sends the claimed command UUID to the controller and waits for a decision before moving. This makes the ordering explicit even when the command queue is full. Signal waits are bounded at five seconds and each process has a 15-second deadline.

An expected equipment failure passes only when the controller sees the expected signal phase, fault and layer, and both machines complete shutdown. These software tests cover the simulated protocol. They do not validate physical interlocks or hardware stopping behavior.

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
