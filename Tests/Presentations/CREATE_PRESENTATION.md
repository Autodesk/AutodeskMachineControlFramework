# Create one AMCF unit test presentation

Work from the repository root. Read AGENTS.md and the target group's C++ registration, fixture and implementation first. Use [MeshEdgesAPI](MeshEdgesAPI.html) or [SignalTimeout](SignalTimeout.html) as an offline template. Deliver one self-contained UTF-8 file named `Tests/Presentations/<Group>.html`. Preserve existing work. No web service, build step or external asset should be needed to read the file.

## Establish the inventory

1. Confirm the exact case-sensitive name returned by `getTestGroupName()`. Find the call to `registerTestGroup` and every `registerTest`, including helpers, generated cases and headers. For example, run `rg -n 'SignalTimeout|registerSignalLifecycleTests' Implementation/UnitTest`.
2. Build the runner and obtain the actual cases. In PowerShell, use the commands below. Inspect the exit code and the generated XML. A focused report is sufficient for drafting one group. For the final audit use a fresh, complete run as described in [the scanning guide](SCAN_PRESENTATIONS.md).
3. Reconcile `testcase@classname` and `@name` with C++ and the `unit/<Group>/` entries of [the mandatory inventory](../../DevTools/required_tests.txt). Include optional cases too. The system scenario XML files and coverage function names do not define native unit groups. If registration varies by platform, label the conditions and record the platform used.

```powershell
$group = 'SignalTimeout'
cmake --build build_win64 --config Release --target amc_unittest
Push-Location build_win64
try { .\Output\amc_unittest.exe --group $group --junit presentation-group.xml }
finally { Pop-Location }
Select-String -Path DevTools/required_tests.txt -SimpleMatch "unit/$group/"
```

## Author each page

- Keep registration order. Create exactly one `section.slide` per case with the test ID as `id`, the one-based registration line as `data-line`, the exact registration description as `data-description` and a unique heading linked with `aria-labelledby`. Escape HTML attributes, text and C++ in templates. For dynamic registrations use the line invoking the generator and the expanded runtime name.
- Write a short title, one paragraph explaining the initial state, action and risk, and an independently checkable expected result. Identify units, limits and exact error codes where relevant. Describe what the assertions establish. Avoid claims about hardware or concurrency that the fixture simulates.
- Quote a meaningful assertion and embed the complete registration in a `template` for the source dialog. Show the real fixture setup. Preserve literal strings, types, comparisons and error expectations. Label helper calls and explain their effects. Link the source relative to the deck and support the command `./Output/amc_unittest --group <Group> --test <Case>` from the build directory.
- Use an inline diagram if useful. Show the actual values or state transition, caption it, provide an accessible label and leave a readable final frame with reduced motion and in print. Avoid duplicate SVG IDs.
- Update the title, header, index and print counters. Preserve keyboard navigation, direct case links, index, replay, source dialog, copy command and print styles. Verify the first, middle and last cases, both dialogs, narrow and desktop widths and one printed page per case. Long commands and code must remain reachable.

## Add the group to the index

Save the deck directly in this directory. Keep the **All groups** link to `index.html`. Use a short title and a one-sentence summary in the metadata below. The index takes each test link from its slide ID and registration description. Run `python -B DevTools/presentation_site.py --refresh` from the repository root and include the updated [index](index.html) with the deck. Check a direct test link and search for the new group. A default icon is provided for new groups.

## Record the source revision

Use Git's canonical blob ID so line-ending conversion on Windows is consistent. From the root run

```powershell
$src = 'Implementation/UnitTest/amc_unittests_signallifecycle.cpp'
$rev = git rev-parse HEAD
$blob = git hash-object --path=$src $src
$baseBlob = git rev-parse --verify --quiet "${rev}:$src"
$state = if ($baseBlob -eq $blob) { 'committed' } else { 'working-tree' }
$rev, $blob, $state
```

Insert the following unique meta elements inside `head`, substituting the actual values. Display abbreviated revision and blob in the source dialog as well.

```html
<meta name="amcf-test-group" content="SignalTimeout">
<meta name="amcf-group-title" content="Signal timeouts">
<meta name="amcf-group-summary" content="What happens when a signal reaches its deadline, a reply arrives late or a queued request expires.">
<meta name="amcf-source-path" content="Implementation/UnitTest/amc_unittests_signallifecycle.cpp">
<meta name="amcf-source-commit" content="FULL_40_HEX_REVISION">
<meta name="amcf-source-blob" content="FULL_40_HEX_BLOB">
<meta name="amcf-source-state" content="committed">
```

For changed or new C++ use `working-tree`, label the commit as the base and always record the current blob. Once the source lands, recheck it and use a commit containing those bytes. Never attempt to embed the hash of the commit that will contain the HTML itself. Record additional fixture and registration files in review notes and check them separately. Run the [scanner](SCAN_PRESENTATIONS.md) for your group, then report coverage, discrepancies, provenance and any unverified behavior. Leave unrelated sources and the required inventory untouched.
