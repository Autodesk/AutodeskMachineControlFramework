"use strict";

const $ = selector => document.querySelector(selector);
const {view, root} = document.documentElement.dataset;
const {history: runs, modules, repository, warnings, samples, gates} = JSON.parse($("#data").textContent);
const latest = runs.at(-1);
const repo = "https://github.com/" + repository;
const labels = {lines: "Lines", functions: "Functions", branches: "Branches"};
const metrics = Object.keys(labels);
const fmt = n => n.toLocaleString("en-US");
const percent = row => row.total ? 100 * row.hit / row.total : null;
const score = row => row.total ? percent(row).toFixed(1) + "%" : "N/A";
const date = run => new Date(run.measured_at).toISOString().slice(0, 10);
const stamp = run => date(run) + " · " + new Date(run.measured_at).toISOString().slice(11, 16) + " UTC";
const accent = key => "var(--" + key + ")";
const element = (tag, parent, text, className) => {
  const node = document.createElement(tag);
  if (text !== undefined) node.textContent = text;
  if (className) node.className = className;
  parent.append(node);
  return node;
};

$("#" + view).setAttribute("aria-current", "page");
$("#repo").href = repo;
$("#revision").href = repo + "/commit/" + latest.revision;
$("#revision").textContent = latest.revision.slice(0, 8);
$("#time").dateTime = latest.measured_at;
$("#time").textContent = stamp(latest);
if (warnings) $("#warnings").textContent = fmt(warnings) + " LCOV metadata warnings recorded in CI.";

function svgNode(parent, tag, attributes) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [key, value] of Object.entries(attributes)) node.setAttribute(key, value);
  parent.append(node);
  return node;
}

for (const key of view === "Reliability" ? [] : [...metrics, "tests"]) {
  const card = element("div", $("#metrics"), undefined, "metric");
  card.style.setProperty("--accent", accent(key));
  const copy = element("div", card);
  const isTests = key === "tests";
  const value = latest[key];
  element("div", copy, isTests ? "Unit tests" : labels[key], "label");
  element("strong", copy, isTests ? fmt(value) : score(value));
  element("small", copy, isTests ? fmt(value) + " passed · 0 failed" :
    fmt(value.hit) + " / " + fmt(value.total) + " hit");
  const ring = svgNode(card, "svg", {viewBox:"0 0 72 72", "aria-hidden":true});
  const circle = {cx:36, cy:36, r:30};
  svgNode(ring, "circle", circle);
  const amount = isTests ? 100 : percent(value);
  if (amount) svgNode(ring, "circle", {...circle, pathLength:100, "stroke-dasharray":amount+" 100",
    transform:"rotate(-90 36 36)"});
  if (isTests) svgNode(ring, "path", {d:"M24 36l8 8 16-17"});
}

function metricCell(row, key, values, previous) {
  const item = values?.[key];
  const cell = element("td", row);
  if (!item) {
    cell.textContent = "—";
    return;
  }
  const meter = element("div", cell, undefined, "measure");
  meter.style.setProperty("--accent", accent(key));
  const track = element("div", meter, undefined, "track");
  element("i", track).style.width = (percent(item) || 0) + "%";
  element("b", meter, score(item));
  cell.title = fmt(item.hit) + " of " + fmt(item.total) + " " + key + " hit";
  if (previous?.[key]?.total && item.total) {
    const delta = percent(item) - percent(previous[key]);
    if (Math.abs(delta) >= .005) {
      element("div", cell, (delta > 0 ? "+" : "") + delta.toFixed(2) + " pp",
        "movement " + (delta > 0 ? "gain" : "loss"));
    }
  }
}

function overview() {
  $("#alternate").href = "history/index.html";
  $("#alternate").textContent = "View coverage history →";
  $("#note").textContent = "Expand a module to inspect individual files. Select a filename to open its annotated source.";
  const prior = runs.at(-2);
  const comparable = prior?.series === latest.series ? prior.modules : null;
  if (comparable && Object.keys(comparable).length) {
    $("#note").textContent += " Changes are in percentage points since " + prior.revision.slice(0, 8) + ".";
  }
  const expanded = new Set();
  const search = $("input");
  let sort = "name", direction = 1;
  const columns = {name:"Module", ...labels, missed:"Missed lines"};
  const header = element("tr", $("thead"));
  const headers = {};
  for (const [key, label] of Object.entries(columns)) {
    const th = headers[key] = element("th", header);
    th.scope = "col";
    const button = element("button", th, label);
    element("span", button).setAttribute("aria-hidden", "true");
    button.onclick = () => {
      direction = key === sort ? -direction : key === "name" ? 1 : -1;
      sort = key;
      render();
      button.focus();
    };
  }

  function compare(a, b) {
    const byName = a.name.localeCompare(b.name);
    if (sort === "name") return direction * byName;
    const value = row => sort === "missed" ? row.lines.total - row.lines.hit : percent(row[sort]);
    const left = value(a.metrics), right = value(b.metrics);
    if (left === null || right === null) return (left === null) - (right === null);
    return direction * (left - right) || byName;
  }

  function fill(row, values, previous) {
    for (const key of metrics) metricCell(row, key, values, previous);
    element("td", row, fmt(values.lines.total - values.lines.hit));
  }

  function render(focus) {
    for (const [key, th] of Object.entries(headers)) {
      if (key === sort) th.setAttribute("aria-sort", direction === 1 ? "ascending" : "descending");
      else th.removeAttribute("aria-sort");
      th.querySelector("span").textContent = sort === key ? (direction === 1 ? "↑" : "↓") : "↕";
    }
    const query = search.value.toLowerCase().trim();
    const body = $("tbody");
    body.replaceChildren();
    const items = Object.entries(modules).map(([name, module]) => ({name, ...module})).sort(compare);
    let count = 0;
    for (const item of items) {
      const match = item.name.toLowerCase().includes(query);
      const files = item.files.filter(f => match || f.name.toLowerCase().includes(query));
      if (!files.length) continue;
      count++;
      const open = expanded.has(item.name);
      const row = element("tr", body, undefined, open ? "open" : "");
      const title = item.name.replace(/^Implementation\//, "");
      const button = element("button", element("td", row), title, "module");
      button.setAttribute("aria-expanded", String(open));
      button.onclick = () => {
        if (open) expanded.delete(item.name);
        else expanded.add(item.name);
        render(item.name);
      };
      if (focus === item.name) button.focus({preventScroll:true});
      fill(row, item.metrics, comparable?.[item.name]);
      if (open) for (const file of files.sort(compare)) {
        const child = element("tr", body, undefined, "file");
        const link = element("a", element("td", child), file.name.slice(item.name.length + 1));
        link.href = "latest/" + file.link;
        fill(child, file.metrics);
      }
    }
    $("#count").textContent = count;
    if (!count) element("td", element("tr", body), "No matching modules or files.").colSpan = 5;
  }
  search.oninput = () => {
    expanded.clear();
    const query = search.value.toLowerCase().trim();
    if (query) for (const [name, module] of Object.entries(modules)) {
      if (!name.toLowerCase().includes(query) && module.files.some(f => f.name.toLowerCase().includes(query))) {
        expanded.add(name);
      }
    }
    render();
  };
  render();
}

function historyView() {
  $("#heading").textContent = "Coverage history";
  $("#filter").hidden = true;
  $("#chart").hidden = false;
  $("#table-title").textContent = "Published runs";
  $("#count").textContent = runs.length;
  $("#alternate").href = "../index.html";
  $("#alternate").textContent = "Back to overview →";
  $("#note").textContent = "Each row represents one successful develop revision. Dashes indicate missing module data. Test counts cover the full suite.";
  const scope = element("select", $("#chart .toolbar"));
  scope.setAttribute("aria-label", "Coverage scope");
  element("option", scope, "All production").value = "";
  const names = new Set(runs.flatMap(run => Object.keys(run.modules)));
  for (const name of [...names].sort()) element("option", scope, name).value = name;
  const values = run => scope.value ? run.modules[scope.value] : run;
  const head = element("tr", $("thead"));
  for (const label of ["Measured (UTC)", "Commit", ...Object.values(labels), "Passed tests"]) {
    element("th", head, label).scope = "col";
  }
  function renderRows() {
    $("tbody").replaceChildren();
    for (let i = runs.length - 1; i >= 0; --i) {
      const run = runs[i], prior = runs[i - 1];
      const row = element("tr", $("tbody"));
      element("td", row, stamp(run).replace(" UTC", ""));
      const link = element("a", element("td", row), run.revision.slice(0, 8), "commit");
      link.href = repo + "/commit/" + run.revision;
      const before = prior?.series === run.series ? values(prior) : null;
      for (const key of metrics) metricCell(row, key, values(run), before);
      element("td", row, fmt(run.tests));
    }
  }
  let selected = "lines";
  const plot = $("#plot");
  function draw() {
    plot.replaceChildren();
    const tests = selected === "tests";
    scope.hidden = tests;
    $("#chart h2").textContent = tests ? "Passing unit tests" : "Coverage trend";
    plot.style.setProperty("--accent", accent(selected));
    for (const button of $(".tabs").children) {
      button.setAttribute("aria-pressed", String(selected === button.value));
    }
    const width = Math.max(240, plot.clientWidth - 48);
    const svg = svgNode(plot, "svg", {viewBox:"0 0 "+width+" 218", role:"img",
      "aria-label":(tests ? "Passing tests" : labels[selected])+" by published revision. Exact values in the table below."});
    const max = tests ? Math.ceil(Math.max(...runs.map(run => run.tests))/4)*4 : 100;
    const y = value => 183 - 165 * value / max;
    for (let tick = 0; tick <= max; tick += max/4) {
      svgNode(svg, "line", {x1:46, y1:y(tick), x2:width-15, y2:y(tick)});
      svgNode(svg, "text", {x:36, y:y(tick)+4, "text-anchor":"end"}).textContent = tests ? fmt(tick) : tick+"%";
    }
    const x = i => runs.length === 1 ? width/2 : 65 + i * (width-106)/(runs.length-1);
    let last = null;
    runs.forEach((run, i) => {
      const value = tests ? run.tests : values(run) ? percent(values(run)[selected]) : null;
      if (value !== null) {
        const a = x(i), b = y(value);
        if (last && last.series === run.series) {
          svgNode(svg, "path", {d:"M"+last.x+" "+last.y+"L"+a+" "+b});
        }
        const dot = svgNode(svg, "circle", {cx:a, cy:b, r:runs.length > 80 ? 3 : 5});
        svgNode(dot, "title", {}).textContent = stamp(run)+" · "+(tests ? fmt(value)+" tests" : score(values(run)[selected]));
        last = {x:a, y:b, series:run.series};
      } else last = null;
      if (i === 0 || i === runs.length-1) {
        svgNode(svg, "text", {x:x(i), y:208, "text-anchor":"middle"}).textContent = date(run);
      }
    });
    element("p", plot, runs.length === 1 ? "First measurement. The next eligible revision will add a second point." :
      "One point per revision, in publication order. A break indicates a change in measurement settings or missing data.");
  }
  for (const key of [...metrics, "tests"]) {
    const button = element("button", $(".tabs"), labels[key] || "Tests");
    button.value = key;
    button.onclick = () => {
      selected = key;
      if (key === "tests") scope.value = "";
      renderRows();
      draw();
    };
  }
  scope.onchange = () => { renderRows(); draw(); };
  renderRows();
  window.addEventListener("resize", draw);
  draw();
}

function gateReadiness() {
  if (!gates.length) return;
  const panel = element("section", $("main"));
  $("#chart").after(panel);
  const bar = element("div", panel, undefined, "toolbar");
  element("h2", bar, "PR gate readiness");
  const table = element("table", element("div", panel, undefined, "scroll"));
  table.setAttribute("aria-label", "PR gate readiness");
  const head = element("tr", element("thead", table));
  for (const label of ["Check", "Mode", "PR runs", "Flagged", "Weeks sampled", "Review"]) {
    element("th", head, label).scope = "col";
  }
  const body = element("tbody", table);
  for (const gate of gates) {
    const row = element("tr", body);
    element("td", row, gate.label);
    element("td", row, gate.mode);
    element("td", row, fmt(gate.evaluated));
    element("td", row, fmt(gate.failed), gate.failed ? "failure" : "");
    const progress = element("progress", element("td", row));
    progress.max = 4;
    progress.value = gate.weeks;
    progress.setAttribute("aria-label", gate.label + " weeks sampled");
    progress.after(gate.weeks + " / 4");
    element("td", row, gate.weeks === 4 ? "Review findings" : "Collecting data");
  }
  element("div", panel, "Each week needs a complete PR first attempt evaluated under matching settings. Four sampled weeks prompt a manual review. Enforcement never changes automatically.", "footnote");
}

function reliabilityView() {
  $("#heading").textContent = "Test reliability";
  $("#filter").hidden = true;
  $(".branch").textContent = "28 days";
  $("#table-title").textContent = "First attempts";
  $("#count").textContent = samples.length;
  $("#alternate").href = "../history/index.html";
  $("#alternate").textContent = "Coverage history →";
  $("footer div").textContent = "Updated with eligible develop publications. Open a workflow run for individual test results.";
  $("#note").textContent = samples.length
    ? "Retries never replace the first result. Partial runs include only reported cases. Skips are excluded from the failure rate."
    : "No first attempts available yet. Run Build and Test to collect reliability data.";
  const sum = key => samples.reduce((n, row) => n + row[key], 0);
  const tested = sum("executed"), failed = sum("failed"), recovered = sum("recovered");
  const prs = samples.filter(row => row.pr && row.seconds !== null);
  const durations = prs.map(row => row.seconds).sort((a, b) => a - b);
  const time = seconds => seconds === null ? "N/A" : Math.floor(seconds/60) + "m " + (seconds%60) + "s";
  const rate = (n, d) => d ? (100*n/d).toFixed(2) + "%" : "N/A";
  for (const [label, value, note, key] of [
    ["First-run failure rate", rate(failed, tested), fmt(failed) + " / " + fmt(tested) + " results", "lines"],
    ["Recovered on retry", fmt(recovered), "Case failures followed by a pass", "functions"],
    ["PR time · p95", time(durations[Math.ceil(.95*prs.length)-1] ?? null), fmt(prs.length) + " PRs to assessment", "branches"],
    ["Runs observed", fmt(samples.length), fmt(samples.filter(row => !row.complete).length) + " partial runs", "tests"]
  ]) {
    const card = element("div", $("#metrics"), undefined, "metric");
    card.style.setProperty("--accent", accent(key));
    const copy = element("div", card);
    element("div", copy, label, "label");
    element("strong", copy, value);
    element("small", copy, note);
  }
  const header = element("tr", $("thead"));
  for (const label of ["Started (UTC)", "Run", "Results", "Failed", "Recovered", "To assessment"]) {
    element("th", header, label).scope = "col";
  }
  const when = row => new Date(row.started).toISOString().slice(0, 16).replace("T", " ");
  for (const item of [...samples].reverse()) {
    const row = element("tr", $("tbody"));
    element("td", row, when(item));
    const title = item.run ? (item.pr ? "PR · " : "") + "#" + item.run : "Local replay";
    const cell = element("td", row);
    const label = title + (item.complete ? "" : " · partial");
    if (item.run) element("a", cell, label).href = repo + "/actions/runs/" + item.run;
    else cell.textContent = label;
    element("td", row, fmt(item.executed));
    element("td", row, fmt(item.failed), item.failed ? "failure" : "");
    element("td", row, fmt(item.recovered));
    element("td", row, time(item.seconds));
  }
  gateReadiness();
  if (!samples.length) return;
  $("#chart").hidden = false;
  $("#chart h2").textContent = "Recent workflow runs";
  let selected = "Failures";
  function draw() {
    const plot = $("#plot");
    plot.replaceChildren();
    for (const button of $(".tabs").children) button.setAttribute("aria-pressed", String(selected === button.value));
    const timing = selected === "PR time";
    const data = timing ? prs : samples;
    if (!data.length) {
      element("p", plot, "No timed pull requests in this window.");
      return;
    }
    const width = Math.max(220, plot.clientWidth - 48);
    const svg = svgNode(plot, "svg", {viewBox:"0 0 "+width+" 218", role:"img", "aria-label":selected+" by first attempt"});
    const step = (width-54)/data.length;
    const value = row => timing ? row.seconds/60 : row.failed;
    const max = Math.max(1, Math.ceil(Math.max(...data.map(value))));
    plot.style.setProperty("--accent", accent(timing ? "branches" : "lines"));
    for (const tick of new Set([0, Math.ceil(max/2), max])) {
      const y = 178-152*tick/max;
      svgNode(svg, "line", {x1:42, x2:width-8, y1:y, y2:y});
      svgNode(svg, "text", {x:36, y:y+4, "text-anchor":"end"}).textContent = tick;
    }
    data.forEach((item, index) => {
      const height = Math.max(3, value(item)*152/max);
      const bar = Math.min(42, step*.72);
      const rect = svgNode(svg, "rect", {x:42+step*(index+.5)-bar/2, y:178-height,
        width:bar, height, rx:2, class:!timing && item.failed ? "incident" : ""});
      svgNode(rect, "title", {}).textContent = when(item) + " · " +
        (timing ? time(item.seconds) : fmt(item.failed)+" failures");
    });
    svgNode(svg, "text", {x:42, y:204}).textContent = when(data[0]).slice(0,10);
    if (data.length > 1) svgNode(svg, "text", {x:width-8, y:204, "text-anchor":"end"}).textContent = when(data.at(-1)).slice(0,10);
    element("p", plot, timing ? "Minutes from PR workflow creation to the quality assessment." :
      "Failed cases per first attempt. A teal mark indicates zero reported failures.");
  }
  for (const label of ["Failures", "PR time"]) {
    const button = element("button", $(".tabs"), label);
    button.value = label;
    button.onclick = () => { selected = label; draw(); };
  }
  window.addEventListener("resize", draw);
  draw();
}

if (view === "Reliability") reliabilityView();
else if (view === "History") historyView();
else overview();
