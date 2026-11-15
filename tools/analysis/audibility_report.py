#!/usr/bin/env python3
"""Turns hk_audibility's JSON into one self-contained HTML page.

The page lists every control on every instrument with its verdict, a curve of how far each point of
its range sounds from the start of the range, the strongest change in each measure (level, timbre,
time, width, texture, pitch, motion) as a heat strip, and, for flagged controls, the two renders
the verdict is about, to check by ear. A row opens to the matrix of every point against every
other: a dark block on the diagonal is a stretch of travel that sounds the same.

Usage: python3 -P tools/analysis/audibility_report.py [build/audibility.json] [--out build/audibility.html]
       [--wav-dir audibility_wav]   (the WAV folder, relative to the page)
"""
from __future__ import annotations

import argparse
import datetime
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))

PAGE = r"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Audibility audit</title>
<style>
:root {
  --bg: #f7f6f3; --card: #ffffff; --ink: #1f1e1c; --muted: #6b6963; --line: rgba(31,30,28,.12);
  --amber: #c17a12; --amber-bg: #fbefd9; --red: #b93a32; --red-bg: #fbe6e4; --violet: #6a52b8; --violet-bg: #ece8fb;
  --green: #3f7a1a; --green-bg: #e8f2dc; --gray-bg: #efede8;
  --heat0: #f1efe9; --heat1: #f6d38c; --heat2: #e79a2c; --heat3: #b85c0c;
}
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) {
    --bg: #161514; --card: #1f1e1c; --ink: #ecebe7; --muted: #a09d96; --line: rgba(236,235,231,.12);
    --amber: #f0b04a; --amber-bg: #3a2a0f; --red: #f08a80; --red-bg: #3d1a17; --violet: #b3a3f2; --violet-bg: #2a2340;
    --green: #9fd06b; --green-bg: #1e2c12; --gray-bg: #2a2926;
    --heat0: #2a2926; --heat1: #6b4a12; --heat2: #b8700f; --heat3: #f0a63a;
  }
}
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--ink); font: 14px/1.5 -apple-system, BlinkMacSystemFont, "Helvetica Neue", sans-serif; }
main { max-width: 1280px; margin: 0 auto; padding: 24px 16px 64px; }
h1 { font-size: 22px; font-weight: 600; margin: 0 0 4px; }
h2 { font-size: 17px; font-weight: 600; margin: 32px 0 8px; }
p.lede { color: var(--muted); margin: 0 0 16px; max-width: 900px; }
.chips { display: flex; flex-wrap: wrap; gap: 8px; margin: 16px 0; }
.chip { border: 1px solid var(--line); background: var(--card); border-radius: 999px; padding: 4px 12px; cursor: pointer; font-size: 13px; color: var(--ink); }
.chip b { font-weight: 600; margin-right: 4px; }
.chip.on { outline: 2px solid var(--amber); }
.bar { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; margin: 8px 0 12px; }
.bar input, .bar select { background: var(--card); color: var(--ink); border: 1px solid var(--line); border-radius: 8px; padding: 6px 10px; font: inherit; }
.bar input[type=search] { min-width: 220px; }
.bar label { color: var(--muted); font-size: 13px; display: flex; gap: 6px; align-items: center; }
.tablewrap { overflow-x: auto; background: var(--card); border: 1px solid var(--line); border-radius: 12px; }
table { width: 100%; border-collapse: collapse; }
th, td { text-align: left; padding: 8px 10px; border-bottom: 1px solid var(--line); vertical-align: middle; }
th { font-size: 12px; font-weight: 600; color: var(--muted); position: sticky; top: 0; background: var(--card); }
tr.row { cursor: pointer; }
tr.row:hover td { background: var(--gray-bg); }
.status { display: inline-block; border-radius: 6px; padding: 2px 8px; font-size: 12px; font-weight: 600; white-space: nowrap; }
.s-dead, .s-inaudible { background: var(--red-bg); color: var(--red); }
.s-subtle { background: var(--amber-bg); color: var(--amber); }
.s-dead-zone, .s-same-options, .s-masked { background: var(--violet-bg); color: var(--violet); }
.s-ok { background: var(--green-bg); color: var(--green); }
.name { font-weight: 600; }
.sub { color: var(--muted); font-size: 12px; }
.detail { min-width: 240px; max-width: 420px; }
.heat { display: flex; gap: 3px; }
.heat span { width: 22px; height: 18px; border-radius: 4px; display: inline-flex; align-items: center; justify-content: center; font-size: 10px; color: var(--ink); }
audio { height: 28px; width: 180px; }
.listen { display: flex; flex-direction: column; gap: 4px; }
.listen div { display: flex; align-items: center; gap: 6px; font-size: 12px; color: var(--muted); }
tr.more td { background: var(--bg); }
.more-inner { display: flex; flex-wrap: wrap; gap: 24px; padding: 8px 0; }
.points { border-collapse: collapse; font-size: 12px; }
.points td, .points th { padding: 3px 8px; border-bottom: 1px solid var(--line); position: static; background: none; }
.legend { color: var(--muted); font-size: 12px; margin: 6px 0 0; }
svg text { fill: var(--muted); font-size: 10px; }
.empty { color: var(--muted); padding: 24px; text-align: center; }
</style>
</head>
<body>
<main>
<h1>Audibility audit</h1>
<p class="lede" id="lede"></p>
<div class="chips" id="chips"></div>
<div class="bar">
  <input type="search" id="q" placeholder="Search controls" aria-label="Search controls">
  <select id="inst" aria-label="Instrument"><option value="">All instruments</option></select>
  <label><input type="checkbox" id="flagged" checked> Flagged only</label>
</div>
<div class="tablewrap"><table>
<thead><tr><th>Verdict</th><th>Control</th><th>Instrument</th><th>Over its range</th>
<th title="Largest change in each measure, over its threshold: Level, Timbre, Time, Width, Texture, Pitch, Motion">L T Ti W Tx P M</th>
<th>What it does</th><th>Listen</th></tr></thead>
<tbody id="rows"></tbody></table></div>
<p class="legend">Curve: how far each point of the range sounds from the start of the range (solid) and from the sound's own setting (dashed); the line is "just audible". Heat strip: the largest change of each measure over its threshold, from pale (nothing) to dark (three times audible). Click a row for every point against every other.</p>
<div id="masking"></div>
</main>
<script>
const DATA = __DATA__;
const WAV = __WAV__;
const MEASURES = ["level","timbre","time","width","texture","pitch","motion"];
const ORDER = ["dead","inaudible","subtle","dead-zone","same-options","ok"];
const T = DATA.thresholds;
const esc = s => String(s).replace(/[&<>"]/g, c => ({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]));
const css = n => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
const heatColor = v => v < 0.5 ? "var(--heat0)" : v < 1 ? "var(--heat1)" : v < 2 ? "var(--heat2)" : "var(--heat3)";

function measureMax(s, m) {
  let best = 0;
  for (const p of s.points) for (const d of [p.fromStart, p.fromFirst]) {
    if (d && d[m] != null) best = Math.max(best, Math.abs(d[m]) / T[m]);
  }
  return best;
}

function curve(s) {
  const w = 150, h = 40, n = s.points.length;
  if (n < 2) return "";
  const top = Math.max(2, ...s.points.map(p => Math.max(p.fromFirst.score || 0, p.fromStart.score || 0)));
  const x = i => 4 + i * (w - 8) / (n - 1), y = v => h - 4 - Math.min(v, top) / top * (h - 8);
  const line = key => s.points.map((p, i) => (i ? "L" : "M") + x(i).toFixed(1) + " " + y(p[key].score || 0).toFixed(1)).join(" ");
  return `<svg width="${w}" height="${h}" role="img" aria-label="Sensitivity over the range">
    <line x1="4" x2="${w-4}" y1="${y(1)}" y2="${y(1)}" stroke="${css('--muted')}" stroke-dasharray="2 3" stroke-width="1"/>
    <path d="${line('fromStart')}" fill="none" stroke="${css('--muted')}" stroke-dasharray="4 3" stroke-width="1.2"/>
    <path d="${line('fromFirst')}" fill="none" stroke="${css('--amber')}" stroke-width="2"/></svg>`;
}

function matrix(s) {
  const n = s.points.length, cell = Math.max(10, Math.min(26, 220 / n)), pad = 90;
  let out = `<svg width="${pad + n * cell + 4}" height="${pad + n * cell + 4}" role="img" aria-label="Every point against every other">`;
  s.points.forEach((p, i) => {
    out += `<text x="${pad - 4}" y="${pad + i * cell + cell * 0.65}" text-anchor="end">${esc(p.label).slice(0, 14)}</text>`;
    out += `<text transform="translate(${pad + i * cell + cell * 0.65},${pad - 4}) rotate(-60)">${esc(p.label).slice(0, 14)}</text>`;
  });
  s.pairs.forEach((row, i) => row.forEach((v, j) => {
    out += `<rect x="${pad + j * cell}" y="${pad + i * cell}" width="${cell - 1}" height="${cell - 1}" rx="2" fill="${i === j ? 'var(--gray-bg)' : heatColor(v)}"><title>${esc(s.points[i].label)} vs ${esc(s.points[j].label)}: ${v.toFixed(2)}</title></rect>`;
  }));
  return out + "</svg>";
}

function pointsTable(s) {
  let out = `<table class="points"><tr><th>Setting</th><th>Score</th><th>Strongest</th>${MEASURES.map(m => `<th>${m}</th>`).join("")}<th>Brightness</th><th>Sample null</th></tr>`;
  for (const p of s.points) {
    const d = p.fromStart;
    out += `<tr><td>${esc(p.label)}${p.label === s.currentLabel ? " (start)" : ""}</td><td>${(d.score||0).toFixed(2)}</td><td>${esc(d.strongest||"")}</td>` +
      MEASURES.map(m => `<td>${d[m] == null ? "" : d[m].toFixed(2)}</td>`).join("") +
      `<td>${d.brightness == null ? "" : d.brightness.toFixed(0) + "%"}</td><td>${d.nullDb == null ? "" : d.nullDb.toFixed(0) + " dB"}</td></tr>`;
  }
  return out + "</table>";
}

function listen(s) {
  if (!s.listen) return "";
  return `<div class="listen">${s.listen.map((f, i) => `<div>${i ? "B" : "A"} <audio controls preload="none" src="${esc(WAV + "/" + f)}"></audio></div>`).join("")}</div>`;
}

const rowsEl = document.getElementById("rows");
const state = { q: "", inst: "", flagged: true, status: "" };

function render() {
  const q = state.q.toLowerCase();
  const list = DATA.sweeps.filter(s =>
    (!state.inst || s.instrument === state.inst) &&
    (!state.flagged || s.status !== "ok") &&
    (!state.status || s.status === state.status) &&
    (!q || (s.param + " " + s.name + " " + s.group).toLowerCase().includes(q)))
    .sort((a, b) => ORDER.indexOf(a.status) - ORDER.indexOf(b.status) || a.group.localeCompare(b.group) || a.param.localeCompare(b.param));
  rowsEl.innerHTML = list.length ? "" : `<tr><td colspan="7" class="empty">Nothing matches.</td></tr>`;
  for (const s of list) {
    const tr = document.createElement("tr");
    tr.className = "row";
    const needs = s.prerequisites.length ? `<div class="sub">with ${s.prerequisites.map(p => esc(p.param) + " " + p.value).join(", ")}</div>` : "";
    tr.innerHTML = `<td><span class="status s-${s.status}">${s.status}</span></td>
      <td><div class="name">${esc(s.name)} <span class="sub">${esc(s.group)}</span></div><div class="sub">${esc(s.param)}</div>${needs}</td>
      <td>${esc(s.instrument)}<div class="sub">${esc(s.preset)}</div></td>
      <td>${curve(s)}</td>
      <td><div class="heat">${MEASURES.map(m => { const v = measureMax(s, m); return `<span style="background:${heatColor(v)}" title="${m}: ${v.toFixed(2)} x threshold">${v >= 1 ? v.toFixed(0) : ""}</span>`; }).join("")}</div></td>
      <td class="detail">${esc(s.detail)}</td><td>${listen(s)}</td>`;
    const more = document.createElement("tr");
    more.className = "more";
    more.hidden = true;
    tr.addEventListener("click", e => {
      if (e.target.closest("audio")) return;
      if (!more.dataset.built) {
        more.innerHTML = `<td colspan="7"><div class="more-inner"><div>${matrix(s)}</div><div>${pointsTable(s)}</div></div></td>`;
        more.dataset.built = "1";
      }
      more.hidden = !more.hidden;
    });
    rowsEl.append(tr, more);
  }
}

// Header, chips and filters.
const counts = {};
for (const s of DATA.sweeps) counts[s.status] = (counts[s.status] || 0) + 1;
const t = DATA.thresholds;
document.getElementById("lede").textContent =
  `${DATA.sweeps.length} controls, each swept over its range on its instrument's reference sound (a phrase with ${DATA.seconds} s of tail, and a held chord), judged by a listener model rather than by samples. ` +
  `A score of 1 is "just audible": level ${t.level} dB, one third-octave band ${t.timbre} dB, envelope ${t.time} dB, width ${t.width} dB, spectrogram ${t.texture} dB, pitch ${t.pitch} cents, modulation ${t.motion} dB. Generated ${DATA.generated}.`;
const chips = document.getElementById("chips");
for (const st of ORDER) {
  if (!counts[st]) continue;
  const b = document.createElement("button");
  b.className = "chip";
  b.innerHTML = `<b>${counts[st]}</b>${st}`;
  b.addEventListener("click", () => {
    state.status = state.status === st ? "" : st;
    if (st === "ok" && state.status) { state.flagged = false; document.getElementById("flagged").checked = false; }
    [...chips.children].forEach(c => c.classList.toggle("on", c === b && state.status === st));
    render();
  });
  chips.append(b);
}
const inst = document.getElementById("inst");
for (const name of [...new Set(DATA.sweeps.map(s => s.instrument))]) inst.add(new Option(name, name));
inst.addEventListener("change", () => { state.inst = inst.value; render(); });
document.getElementById("q").addEventListener("input", e => { state.q = e.target.value; render(); });
document.getElementById("flagged").addEventListener("change", e => { state.flagged = e.target.checked; render(); });
render();

// Masking in factory sounds.
if (DATA.masking && DATA.masking.length) {
  const rows = DATA.masking.filter(m => m.masked.length).sort((a, b) => b.masked.length / b.tested - a.masked.length / a.tested);
  let html = `<h2>In the factory sounds</h2><p class="lede">Each control set to its ends on ${DATA.presetsTried.length} factory sounds as they are. Masked means neither end is heard in that sound. Where setting its prerequisites brings it back, the mask is explained and not counted here.</p>`;
  html += `<div class="tablewrap"><table><thead><tr><th>Masked in</th><th>Control</th><th>Instrument</th><th>Sounds where it does nothing</th><th>Explained</th></tr></thead><tbody>`;
  for (const m of rows) {
    const share = m.masked.length / m.tested;
    html += `<tr><td><span class="status ${share >= 0.5 ? "s-masked" : "s-ok"}">${m.masked.length} of ${m.tested}</span></td><td class="name">${esc(m.param)}</td><td>${esc(m.instrument)}</td>
      <td class="detail sub">${m.masked.map(esc).join(", ")}</td><td class="detail sub">${m.explained.map(esc).join(", ")}</td></tr>`;
  }
  html += `</tbody></table></div>`;
  document.getElementById("masking").innerHTML = html;
}
</script>
</body>
</html>
"""


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("json", nargs="?", default=os.path.join(ROOT, "build", "audibility.json"))
    parser.add_argument("--out", default=None, help="HTML file (default: next to the JSON)")
    parser.add_argument("--wav-dir", default="audibility_wav", help="WAV folder, relative to the page")
    args = parser.parse_args()

    with open(args.json, encoding="utf-8") as f:
        data = json.load(f)
    data["generated"] = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    out = args.out or os.path.join(os.path.dirname(os.path.abspath(args.json)), "audibility.html")
    page = PAGE.replace("__DATA__", json.dumps(data, separators=(",", ":")).replace("</", "<\\/"))
    page = page.replace("__WAV__", json.dumps(args.wav_dir))
    with open(out, "w", encoding="utf-8") as f:
        f.write(page)

    counts: dict[str, int] = {}
    for s in data["sweeps"]:
        counts[s["status"]] = counts.get(s["status"], 0) + 1
    print(f"{out}: {len(data['sweeps'])} controls, " + ", ".join(f"{v} {k}" for k, v in sorted(counts.items())))
    return 0


if __name__ == "__main__":
    sys.exit(main())
