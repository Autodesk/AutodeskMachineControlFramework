"use strict";

const $ = selector => document.querySelector(selector);
const {view, root} = document.documentElement.dataset;
const {history: runs, modules, repository, warnings} = JSON.parse($("#data").textContent);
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

for (const key of [...metrics, "tests"]) {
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

function metricCell(row, key, values) {
  const item = values[key];
  const cell = element("td", row);
  const meter = element("div", cell, undefined, "measure");
  meter.style.setProperty("--accent", accent(key));
  const track = element("div", meter, undefined, "track");
  element("i", track).style.width = (percent(item) || 0) + "%";
  element("b", meter, score(item));
  cell.title = fmt(item.hit) + " of " + fmt(item.total) + " " + key + " hit";
}

function overview() {
  $("#alternate").href = "history/index.html";
  $("#alternate").textContent = "View coverage history →";
  $("#note").textContent = "Expand a module to inspect individual files. Select a filename to open its annotated source.";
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

  function fill(row, values) {
    for (const key of metrics) metricCell(row, key, values);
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
      fill(row, item.metrics);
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
  $("#note").textContent = "Each row represents one successful develop revision. Rebuilding the same commit replaces its entry.";
  const head = element("tr", $("thead"));
  for (const label of ["Measured (UTC)", "Commit", ...Object.values(labels), "Passed tests"]) {
    element("th", head, label).scope = "col";
  }
  for (const run of [...runs].reverse()) {
    const row = element("tr", $("tbody"));
    element("td", row, stamp(run).replace(" UTC", ""));
    const link = element("a", element("td", row), run.revision.slice(0, 8), "commit");
    link.href = repo + "/commit/" + run.revision;
    for (const key of metrics) metricCell(row, key, run);
    element("td", row, fmt(run.tests));
  }
  let selected = "lines";
  const plot = $("#plot");
  function draw() {
    plot.replaceChildren();
    plot.style.setProperty("--accent", accent(selected));
    for (const button of $(".tabs").children) {
      button.setAttribute("aria-pressed", String(selected === button.value));
    }
    const width = Math.max(240, plot.clientWidth - 48);
    const svg = svgNode(plot, "svg", {viewBox:"0 0 "+width+" 218", role:"img",
      "aria-label":labels[selected]+" by published revision. Exact values in the table below."});
    const y = value => 183 - 1.65 * value;
    for (let tick = 0; tick <= 100; tick += 25) {
      svgNode(svg, "line", {x1:46, y1:y(tick), x2:width-15, y2:y(tick)});
      svgNode(svg, "text", {x:36, y:y(tick)+4, "text-anchor":"end"}).textContent = tick+"%";
    }
    const x = i => runs.length === 1 ? width/2 : 65 + i * (width-106)/(runs.length-1);
    let last = null;
    runs.forEach((run, i) => {
      const value = percent(run[selected]);
      if (value !== null) {
        const a = x(i), b = y(value);
        if (last && last.series === run.series) {
          svgNode(svg, "path", {d:"M"+last.x+" "+last.y+"L"+a+" "+b});
        }
        const dot = svgNode(svg, "circle", {cx:a, cy:b, r:runs.length > 80 ? 3 : 5});
        svgNode(dot, "title", {}).textContent = stamp(run)+" · "+score(run[selected]);
        last = {x:a, y:b, series:run.series};
      } else last = null;
      if (i === 0 || i === runs.length-1) {
        svgNode(svg, "text", {x:x(i), y:208, "text-anchor":"middle"}).textContent = date(run);
      }
    });
    element("p", plot, runs.length === 1 ? "First measurement. The next eligible revision will add a second point." :
      "One point per revision, in publication order. A break indicates a change in measurement settings or missing data.");
  }
  for (const key of metrics) {
    const button = element("button", $(".tabs"), labels[key]);
    button.value = key;
    button.onclick = () => { selected = key; draw(); };
  }
  window.addEventListener("resize", draw);
  draw();
}

if (view === "History") historyView();
else overview();
