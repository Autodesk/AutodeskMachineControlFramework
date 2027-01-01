# Audit AMCF unit test presentations

Run read-only from the repository root. Check the [index](index.html) with `python -B DevTools/presentation_site.py` and report any stale listings. Inventory the presentation files separately. Compare every deck against the actual C++ group and test names. A passing test run says nothing about whether its explanatory page is accurate.

## Choose a baseline

Use [the registration sources](../../Implementation/UnitTest), including headers, helpers, optional and platform-specific registrations. Confirm the group is wired into the runner. [required_tests.txt](../../DevTools/required_tests.txt) covers mandatory `unit/` entries only. Ignore other suites, including scenario XML and mirrored coverage results. For a complete baseline, rebuild and run without filters, retries or shuffle repeats, recording the revision, build configuration, platform and exit code. Use a fresh output name and check the timestamp. Investigate failures separately.

```powershell
cmake --build build_win64 --config Release --target amc_unittest
Push-Location build_win64
try { .\Output\amc_unittest.exe --junit presentation-full.xml }
finally { Pop-Location }
```

## Mechanical pass

The following PowerShell command executes the Python 3 standard-library block in this file. Review it before running. Remove the `--junit` pair for a mandatory-only lower bound. Append `--group SignalTimeout --group MeshEdgesAPI` for a scoped check. Without group filters, missing decks for groups yet to be documented are expected findings. A nonzero exit indicates findings or a failed scan.

```powershell
$guide = Get-Content -Raw Tests/Presentations/SCAN_PRESENTATIONS.md
$scan = ($guide -split '```python\r?\n', 2)[1] -split '```', 2
$scan[0] | python - --junit build_win64/presentation-full.xml
```

```python
from collections import Counter, defaultdict
from html.parser import HTMLParser
from pathlib import Path
import argparse, re, subprocess, xml.etree.ElementTree as ET

args = argparse.ArgumentParser()
args.add_argument("--group", action="append")
args.add_argument("--junit")
opt = args.parse_args()
scope = set(opt.group or [])
errors = []
def issue(group, reason):
    if not scope or group in scope:
        errors.append((group, reason))

def git(*args):
    return subprocess.run(["git", *args], stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, text=True).stdout.strip()

class Deck(HTMLParser):
    def __init__(self):
        super().__init__()
        self.meta, self.pages = {}, []
        self.duplicates = []
        self.in_code = False
    def handle_starttag(self, tag, attrs):
        d = dict(attrs)
        key = d.get("name", "")
        if tag == "meta" and key.startswith("amcf-"):
            if key in self.meta:
                self.duplicates.append(key)
            self.meta[key] = d.get("content", "")
        if tag == "section" and "slide" in d.get("class", "").split():
            self.pages.append(d)
        if tag == "template" and self.pages:
            self.in_code = True
            self.pages[-1]["snippet"] = ""
    def handle_endtag(self, tag):
        if tag == "template":
            self.in_code = False
    def handle_data(self, data):
        if self.in_code:
            self.pages[-1]["snippet"] += data

required = Counter()
for row in Path("DevTools/required_tests.txt").read_text("utf-8-sig").splitlines():
    if row.startswith("unit/"):
        _, g, t = row.split("/", 2)
        required[g,t] += 1
        if required[g,t] > 1:
            issue(g, "duplicate inventory " + t)
expected = set(required)
if opt.junit:
    root = ET.parse(opt.junit).getroot()
    cases = root.findall("testcase")
    if (root.get("name") != "amc_unittest" or root.get("filtered") != "false"
            or len(cases) != int(root.get("tests")) or not cases):
        raise SystemExit("Need a complete, unfiltered amc_unittest report")
    seen = set()
    for c in cases:
        key = g,t = c.attrib["classname"],c.attrib["name"]
        if key in seen:
            issue(g, "duplicate registration " + t)
        seen.add(key)
        category = c.get("category")
        if category not in ("mandatory", "optional") or (key in required) != (category == "mandatory"):
            issue(g, "category or inventory mismatch " + t)
    for g,t in expected - seen:
        issue(g, "missing from runner " + t)
    expected |= seen

wanted = defaultdict(set)
for g,t in expected:
    wanted[g].add(t)
found = {}
for path in sorted(Path("Tests/Presentations").rglob("*.html")):
    if path == Path("Tests/Presentations/index.html"):
        continue
    doc = Deck()
    doc.feed(path.read_text("utf-8-sig"))
    doc.close()
    m = doc.meta
    g = m.get("amcf-test-group") or path.stem
    if g != path.stem or not m.get("amcf-test-group"):
        issue(path.stem, "missing or inconsistent group " + g)
        issue(g, "check filename " + str(path))
    if scope and g not in scope:
        continue
    if g in found or doc.duplicates:
        issue(g, "duplicate deck or metadata " + str(path))
    pages = Counter(d.get("id","") for d in doc.pages)
    found[g] = pages
    for t,count in pages.items():
        if not t or count != 1:
            issue(g, "empty or duplicate page ID " + repr(t))
    src = m.get("amcf-source-path", "")
    rev = m.get("amcf-source-commit", "")
    blob = m.get("amcf-source-blob", "")
    state = m.get("amcf-source-state")
    if not re.fullmatch(r"Implementation/UnitTest/[\w./-]+\.(cpp|hpp)",src) or ".." in src or not Path(src).is_file():
        issue(g, "invalid or missing source " + src)
        continue
    if not all(re.fullmatch("[0-9a-f]{40}",s) for s in (rev,blob)) or state not in ("working-tree","committed"):
        issue(g, "invalid provenance")
    elif git("rev-parse","--verify","--quiet",rev+"^{commit}") != rev:
        issue(g, "commit unavailable locally")
    elif state == "committed" and git("rev-parse","--verify","--quiet",rev+":"+src) != blob:
        issue(g, "commit and blob disagree")
    elif state == "working-tree":
        print(g, "working-tree snapshot, refresh after commit")
    if git("hash-object","--path="+src,src) != blob:
        issue(g, "source changed, review all pages")
    lines = Path(src).read_text("utf-8-sig").splitlines()
    for page in doc.pages:
        n = page.get("data-line","")
        if not n.isdecimal() or not 1 <= int(n) <= len(lines) or not page.get("data-description"):
            issue(g, "invalid location or description " + page.get("id",""))
            continue
        start = int(n)-1
        line = lines[start]
        snippet = page.get("snippet", "").strip().splitlines()
        if not snippet:
            issue(g, "missing C++ snippet at " + n)
        elif 'registerTest("' in line:
            original = lines[start:start+len(snippet)]
            if [r.strip() for r in snippet] != [r.strip() for r in original] or snippet[-1].strip() != "});":
                issue(g, "C++ snippet differs or is incomplete at " + n)
        else:
            print(g, n, "review generated or multiline registration manually")
        if 'registerTest("' in line and ('registerTest("' + page.get("id","") + '", "' + page["data-description"] + '"') not in line:
            issue(g, "registration differs at " + n)

groups = scope or (set(found) | set(wanted))
for g in sorted(groups):
    if g not in found:
        issue(g, "missing deck (" + str(len(wanted.get(g,()))) + " expected cases)")
    if g not in wanted:
        issue(g, "unknown group" if opt.junit else "unverified group, check optional registrations")
    if g in found:
        for t in wanted.get(g,set()) - set(found[g]):
            issue(g, "missing page " + t)
        for t in set(found[g]) - wanted.get(g,set()):
            issue(g, ("extra page " if opt.junit else "unverified page, check optional registrations ") + t)
names = defaultdict(set)
for g in groups:
    names[g.casefold()].add(g)
    ids = defaultdict(set)
    for t in wanted.get(g,set()) | set(found.get(g,{})):
        ids[t.casefold()].add(t)
    for values in ids.values():
        if len(values) > 1:
            issue(g, "case collision " + repr(sorted(values)))
for values in names.values():
    if len(values) > 1:
        issue(sorted(values)[0], "group case collision " + repr(sorted(values)))
for g,reason in sorted(errors):
    print(g, reason)
print(len(groups), "groups,", len(found), "decks,", sum(sum(c.values()) for c in found.values()), "pages,", len(errors), "findings")
raise SystemExit(bool(errors))
```

## Review and report

1. Reconcile missing decks, missing or extra pages, duplicates, renamed or moved cases, casing and mandatory/optional changes. Match on exact group and case, never on counts or titles alone. Verify optional or conditional cases in C++ before calling a page obsolete. Do not silently drop one side of a suspected rename.
2. Follow the [metadata contract](CREATE_PRESENTATION.md). Check `git diff <source-commit> -- <source-path> <fixture-paths>` and the working tree, including new files. A changed blob warrants review of the affected group even when IDs match. An unrelated HEAD advance is fine. If a revision is unavailable after squash or shallow checkout, compare the blob, flag the missing history and identify a reachable equivalent before refreshing. A working-tree stamp is provisional.
3. Read each registration and helper. Compare behavior, units, errors, inputs, assertions, source lines, full snippets, diagrams and captions. The script compares embedded C++ with simple literal registrations, ignoring indentation. A differing or incomplete snippet needs manual review. Inspect dynamic, escaped and multiline registrations by hand. Verify fixture changes and implementation contracts even when the primary blob is unchanged. Check navigation and printing as in the creation guide.
4. Return a per-group table with expected mandatory and optional counts, unique pages, missing and extra IDs, source state, mismatches and proposed corrections. Include paths and lines, scope, revision, any stale runner evidence and manual checks left. Report absent decks separately from defects in existing decks. Keep the audit read-only unless asked for repairs.
