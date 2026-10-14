#!/usr/bin/env python3
"""Random-policy reward report for robocode, rcssfull, and rcssemptynet.

Builds the env, plays 400 episodes with uniform random actions, and writes
an HTML page that shows whether those rewards can reach the policy under the
configured gamma, GAE lambda, and rollout horizon.

    python mytools/coldstart.py robocode
    python mytools/coldstart.py rcssfull
    python mytools/coldstart.py rcssemptynet
"""

import argparse
import json
import math
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENVS = ("robocode", "rcssfull", "rcssemptynet")
CREDIT_FLOOR = 0.05


def decay_len(base, thresh=CREDIT_FLOOR):
    """Largest distance d where base**d is still at least thresh."""
    if base >= 1.0:
        return 10**9
    if base <= 0.0:
        return 0
    d = 0
    value = 1.0
    while d < 100000 and value * base >= thresh:
        value *= base
        d += 1
    return d


def median(values):
    if not values:
        return None
    ordered = sorted(values)
    n = len(ordered)
    mid = n // 2
    if n % 2:
        return ordered[mid]
    return 0.5 * (ordered[mid - 1] + ordered[mid])


def load_ini(path):
    sections = {}
    current = None
    if not path.exists():
        return sections
    for raw in path.read_text().splitlines():
        line = raw.split("#", 1)[0].split(";", 1)[0].strip()
        if not line:
            continue
        if line.startswith("[") and line.endswith("]"):
            current = line[1:-1].strip()
            sections.setdefault(current, {})
            continue
        if current is None or "=" not in line:
            continue
        key, value = line.split("=", 1)
        sections[current][key.strip()] = value.strip()
    return sections


def overlay_ini(env_name):
    merged = {}
    for path in (ROOT / "config" / "default.ini", ROOT / "config" / f"{env_name}.ini"):
        for section, items in load_ini(path).items():
            merged.setdefault(section, {}).update(items)
    return merged


def read_trace(path):
    data = path.read_bytes()
    if data[:4] != b"CSF1":
        raise SystemExit(f"{path} is not a cold-start trace")
    offset = 4

    def take(fmt):
        nonlocal offset
        value = struct.unpack_from(fmt, data, offset)[0]
        offset += 4
        return value

    num_agents = take("<I")
    take("<I")  # continuous flag, unused; older traces still line up
    n_episodes = take("<I")
    max_steps = take("<I")
    horizon = take("<i")
    gamma = take("<f")
    gae_lambda = take("<f")
    ent_coef = take("<f")
    episodes = []
    for _ in range(n_episodes):
        length = take("<I")
        truncated = take("<I")
        count = length * num_agents
        flat = struct.unpack_from(f"<{count}f", data, offset)
        offset += 4 * count
        rewards = [
            list(flat[t * num_agents:(t + 1) * num_agents]) for t in range(length)
        ]
        episodes.append({"rewards": rewards, "truncated": bool(truncated)})
    return {
        "num_agents": num_agents,
        "max_steps": max_steps,
        "horizon": horizon,
        "gamma": gamma,
        "gae_lambda": gae_lambda,
        "ent_coef": ent_coef,
        "episodes": episodes,
    }


def agent_series(episode, agent):
    return [step[agent] for step in episode["rewards"]]


def first_nonzero(series):
    for t, value in enumerate(series):
        if value != 0.0:
            return t
    return None


def gaps(series):
    found = [t for t, value in enumerate(series) if value != 0.0]
    return [b - a for a, b in zip(found, found[1:])]


def lit_mask(series, reach):
    """A step is lit when the next nonzero reward is within `reach` steps."""
    length = len(series)
    nxt = length
    dist = [length] * length
    for t in range(length - 1, -1, -1):
        if series[t] != 0.0:
            nxt = t
        dist[t] = nxt - t if nxt < length else length
    return [1 if d <= reach else 0 for d in dist]


def summarize_agent(episodes, agent, reach):
    firsts = []
    returns = []
    gap_values = []
    steps = 0
    nonzero = 0
    positive = 0
    negative = 0
    lit = 0
    episodes_with = 0
    terminal_only = 0
    for episode in episodes:
        series = agent_series(episode, agent)
        steps += len(series)
        total = 0.0
        nz_idx = []
        for t, value in enumerate(series):
            total += value
            if value != 0.0:
                nz_idx.append(t)
                nonzero += 1
                if value > 0.0:
                    positive += 1
                else:
                    negative += 1
        returns.append(total)
        if nz_idx:
            episodes_with += 1
            firsts.append(nz_idx[0])
            if len(nz_idx) == 1 and nz_idx[0] == len(series) - 1:
                terminal_only += 1
        gap_values.extend(gaps(series))
        lit += sum(lit_mask(series, reach))
    n_ep = len(episodes)
    return {
        "agent": agent,
        "episodes_with_reward": episodes_with / n_ep if n_ep else 0.0,
        "median_first": median(firsts),
        "mean_return": (sum(returns) / len(returns)) if returns else 0.0,
        "nonzero_steps": nonzero / steps if steps else 0.0,
        "positive_steps": positive / steps if steps else 0.0,
        "negative_steps": negative / steps if steps else 0.0,
        "lit_steps": lit / steps if steps else 0.0,
        "median_gap": median(gap_values),
        "terminal_only": terminal_only / n_ep if n_ep else 0.0,
    }


def downsample_rate(episodes, agent, bins):
    max_len = max((len(ep["rewards"]) for ep in episodes), default=0)
    if max_len == 0:
        return []
    width = max(1, math.ceil(max_len / bins))
    cols = math.ceil(max_len / width)
    hits = [0] * cols
    alive = [0] * cols
    for episode in episodes:
        series = agent_series(episode, agent)
        for t, value in enumerate(series):
            b = t // width
            alive[b] += 1
            if value != 0.0:
                hits[b] += 1
    return [hits[i] / alive[i] if alive[i] else 0.0 for i in range(cols)]


def first_cdf(episodes, agent, bins):
    max_len = max((len(ep["rewards"]) for ep in episodes), default=0)
    if max_len == 0:
        return [], []
    width = max(1, math.ceil(max_len / bins))
    cols = math.ceil(max_len / width)
    n = len(episodes)
    firsts = []
    for episode in episodes:
        found = first_nonzero(agent_series(episode, agent))
        if found is not None:
            firsts.append(found)
    xs = []
    ys = []
    for b in range(cols):
        end = min(max_len, (b + 1) * width - 1)
        got = sum(1 for t in firsts if t <= end)
        xs.append(end)
        ys.append(got / n if n else 0.0)
    return xs, ys


def heatmap(episodes, agent, cols):
    max_len = max((len(ep["rewards"]) for ep in episodes), default=1)
    width = max(1, math.ceil(max_len / cols))
    used = math.ceil(max_len / width)
    rows = []
    for episode in episodes:
        series = agent_series(episode, agent)
        row = []
        for b in range(used):
            start = b * width
            if start >= len(series):
                row.append(None)
                continue
            chunk = series[start:start + width]
            row.append(sum(chunk))
        rows.append(row)
    return {"width": width, "rows": rows}


def gap_hist(episodes, agent, reach):
    values = []
    for episode in episodes:
        values.extend(gaps(agent_series(episode, agent)))
    if not values:
        return {"edges": [], "counts": [], "reach": reach}
    hi = max(max(values), reach, 1)
    bins = 24
    width = max(1, math.ceil(hi / bins))
    counts = [0] * math.ceil((hi + 1) / width)
    for value in values:
        counts[min(len(counts) - 1, value // width)] += 1
    edges = [i * width for i in range(len(counts))]
    return {"edges": edges, "counts": counts, "width": width, "reach": reach}


def hyper_rows(ini, trace, reach, gae_k, disc_k):
    train = ini.get("train", {})
    env = ini.get("env", {})
    rows = [
        ("train", "gamma", f"{trace['gamma']:.6g}"),
        ("train", "gae_lambda", f"{trace['gae_lambda']:.6g}"),
        ("train", "horizon", str(trace["horizon"])),
        ("credit", "GAE window (γλ)^d ≥ 5%", str(gae_k)),
        ("credit", "discount window γ^d ≥ 5%", str(disc_k)),
        ("credit", "steps a reward can teach", str(reach)),
        ("train", "ent_coef", f"{trace['ent_coef']:.6g}"),
        ("train", "learning_rate", train.get("learning_rate", "")),
        ("train", "clip_coef", train.get("clip_coef", "")),
        ("train", "vf_coef", train.get("vf_coef", "")),
    ]
    for key, value in env.items():
        if "reward" in key or key.endswith(("_noise", "_decay", "_time", "_difficulty")) or key in {
            "dr", "num_agents", "num_bots", "max_ticks",
            "side", "bot_eval", "bot_policy", "curriculum_progress",
            "success_update_rate", "target_success_rate", "difficulty_rate",
        }:
            rows.append(("env", key, value))
    return [{"section": s, "key": k, "value": v} for s, k, v in rows if v != ""]


def fmt_num(value, digits=3):
    if value is None:
        return "—"
    if isinstance(value, float):
        if abs(value) >= 100:
            return f"{value:.0f}"
        return f"{value:.{digits}g}"
    return str(value)


def fmt_pct(value):
    return f"{100.0 * value:.1f}%"


def agent_view(episodes, summary, reach, mean_len, truncated, max_steps):
    agent = summary["agent"]
    who = f"agent {agent}"
    cdf_x, cdf_y = first_cdf(episodes, agent, 160)
    cards = [
        ("Episodes with a reward", fmt_pct(summary["episodes_with_reward"]), who),
        ("Median steps to first reward", fmt_num(summary["median_first"], 4),
         "among episodes that get one"),
        ("Steps with a nonzero reward", fmt_pct(summary["nonzero_steps"]), who),
        ("Steps inside the credit window", fmt_pct(summary["lit_steps"]),
         f"next reward ≤ {reach} steps"),
        ("Median gap between rewards", fmt_num(summary["median_gap"], 4), who),
        ("Mean return", fmt_num(summary["mean_return"]), f"{who}, one episode"),
        ("Mean episode length", fmt_num(mean_len, 4),
         f"{truncated} truncated at {max_steps}"),
        ("Reward only on the last step", fmt_pct(summary["terminal_only"]),
         "share of episodes"),
    ]
    return {
        "cards": [{"label": a, "value": b, "sub": c} for a, b, c in cards],
        "cdfX": cdf_x,
        "cdfY": cdf_y,
        "rate": downsample_rate(episodes, agent, 160),
        "heat": heatmap(episodes, agent, 120),
        "traces": [
            [0 if value == 0.0 else round(value, 5) for value in agent_series(ep, agent)]
            for ep in episodes
        ],
        "gaps": gap_hist(episodes, agent, reach),
    }


def build_page(env_name, trace, ini):
    episodes = trace["episodes"]
    n_agents = trace["num_agents"]
    gae_base = trace["gamma"] * trace["gae_lambda"]
    gae_k = decay_len(gae_base)
    disc_k = decay_len(trace["gamma"])
    reach = min(trace["horizon"], gae_k)
    agents = [summarize_agent(episodes, a, reach) for a in range(n_agents)]
    primary = agents[0]
    lengths = [len(ep["rewards"]) for ep in episodes]
    truncated = sum(1 for ep in episodes if ep["truncated"])
    mean_len = sum(lengths) / len(lengths) if lengths else 0.0
    views = [
        agent_view(episodes, summary, reach, mean_len, truncated, trace["max_steps"])
        for summary in agents
    ]
    payload = {
        "env": env_name,
        "episodes": len(episodes),
        "reach": reach,
        "horizon": trace["horizon"],
        "gaeK": gae_k,
        "gamma": trace["gamma"],
        "lam": trace["gae_lambda"],
        "views": views,
        "agents": [
            {
                "agent": a["agent"],
                "with": fmt_pct(a["episodes_with_reward"]),
                "first": fmt_num(a["median_first"], 4),
                "ret": fmt_num(a["mean_return"]),
                "nz": fmt_pct(a["nonzero_steps"]),
                "pos": fmt_pct(a["positive_steps"]),
                "neg": fmt_pct(a["negative_steps"]),
                "lit": fmt_pct(a["lit_steps"]),
                "gap": fmt_num(a["median_gap"], 4),
            }
            for a in agents
        ],
        "hypers": hyper_rows(ini, trace, reach, gae_k, disc_k),
    }
    html = PAGE.replace("__DATA__", json.dumps(payload))
    return html, primary


PAGE = r"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Cold start</title>
<style>
  :root {
    color-scheme: dark;
    --bg: #10141a;
    --card: #181e29;
    --line: #2a3344;
    --text: #e7edf6;
    --muted: #93a0b4;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0;
    overflow-x: hidden;
    background: var(--bg);
    color: var(--text);
    font: 15px/1.45 ui-sans-serif, system-ui, sans-serif;
  }
  main { max-width: 1100px; margin: 0 auto; padding: 28px 20px 64px; }
  h1 { font-size: 22px; font-weight: 650; margin: 0 0 6px; }
  h2 { font-size: 15px; font-weight: 650; margin: 28px 0 8px; }
  p { margin: 0; }
  .sub { color: var(--muted); margin-bottom: 18px; }
  .cards { display: grid; grid-template-columns: repeat(4, 1fr); gap: 10px; margin-top: 28px; }
  .card {
    background: var(--card);
    border: 1px solid var(--line);
    border-radius: 10px;
    padding: 12px 12px 10px;
  }
  .card .k { color: var(--muted); font-size: 12px; }
  .card .v { font-size: 22px; font-weight: 650; margin-top: 4px; }
  .card .s { color: var(--muted); font-size: 12px; }
  .charts { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; }
  .panel {
    background: var(--card);
    border: 1px solid var(--line);
    border-radius: 12px;
    padding: 12px;
  }
  canvas { width: 100%; height: 220px; display: block; }
  canvas.plot { cursor: crosshair; }
  canvas.heat { height: 480px; cursor: pointer; }
  .wide {
    box-sizing: border-box;
    width: 100vw;
    margin-left: calc(50% - 50vw);
    padding: 0 20px;
  }
  .strip-view { display: flex; align-items: flex-start; }
  .strip-names {
    position: relative; width: 56px; height: 108px; flex: none;
    color: var(--muted); font-size: 11px;
  }
  .strip-names span { position: absolute; left: 0; line-height: 1; }
  .strip-names span:first-child { top: 27px; }
  .strip-names span:last-child { top: 70px; }
  .strip-scroll { flex: 1; min-width: 0; overflow-x: auto; }
  canvas.strip { width: auto; height: 108px; cursor: crosshair; }
  table { width: 100%; border-collapse: collapse; font-size: 13px; }
  th, td { text-align: left; padding: 6px 8px; border-bottom: 1px solid var(--line); }
  th { color: var(--muted); font-weight: 550; }
  td.num, th.num { text-align: right; font-variant-numeric: tabular-nums; }
  .legend { color: var(--muted); font-size: 12px; margin-top: 6px; }
  .pick { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; margin-bottom: 8px; }
  .pick button, .pick input {
    background: var(--bg);
    color: var(--text);
    border: 1px solid var(--line);
    border-radius: 6px;
    padding: 4px 8px;
    font: inherit;
  }
  .pick input { width: 5.5em; }
  .pick button.on { background: #243044; border-color: #e7edf6; }
  #agents tr.on td { background: #243044; }
  .key { color: var(--muted); font-size: 12px; margin-top: 8px; line-height: 1.7; }
  #tip {
    position: fixed; z-index: 5; pointer-events: none;
    background: #0e131c; border: 1px solid var(--line); border-radius: 8px;
    padding: 6px 8px; font-size: 12px; white-space: nowrap; display: none;
  }
  .swatch { display: inline-block; width: 10px; height: 10px; border-radius: 2px; margin: 0 4px 0 10px; vertical-align: -1px; }
  @media (max-width: 800px) {
    .cards, .charts { grid-template-columns: 1fr 1fr; }
  }
</style>
</head>
<body>
<main>
  <h1 id="title"></h1>
  <p class="sub" id="sub"></p>
  <div class="pick" id="agent-pick"><span>Agent</span></div>
  <h2>Episodes</h2>
  <div class="panel">
    <canvas id="heat" class="heat"></canvas>
    <div class="legend">
      Each row is one episode, time runs left to right, <span id="heat-who">agent 0</span>.
      <span class="swatch" style="background:#3dce8a"></span>positive
      <span class="swatch" style="background:#f07178"></span>negative
      <span class="swatch" style="background:#2c3548"></span>zero
      <span class="swatch" style="background:#0c0f14"></span>episode ended
    </div>
  </div>
  <div class="wide">
  <h2>One episode, up close</h2>
  <div class="panel">
    <div class="pick">
      <button type="button" id="ep-prev">Prev</button>
      <label>Episode <input id="ep" type="number" min="0" value="0"></label>
      <button type="button" id="ep-next">Next</button>
      <span class="legend" id="strip-note"></span>
    </div>
    <div class="strip-view">
      <div class="strip-names"><span>reward</span><span>credit</span></div>
      <div class="strip-scroll"><canvas id="strip" class="strip"></canvas></div>
    </div>
    <div class="legend">Top row is the reward. Bottom row is gold where that step is still inside the credit window of a later reward.</div>
  </div>
  </div>
  <div class="cards" id="cards"></div>
  <h2>When the first reward arrives</h2>
  <div class="charts">
    <div class="panel"><canvas id="cdf" class="plot"></canvas><div class="key" id="cdf-key"></div></div>
    <div class="panel"><canvas id="rate" class="plot"></canvas><div class="key" id="rate-key"></div></div>
  </div>
  <h2>How far a reward can teach</h2>
  <div class="charts">
    <div class="panel"><canvas id="decay" class="plot"></canvas><div class="key" id="decay-key"></div></div>
    <div class="panel"><canvas id="gaps" class="plot"></canvas><div class="key" id="gaps-key"></div></div>
  </div>
  <h2>Agents</h2>
  <div class="panel">
    <table id="agents"></table>
  </div>
  <h2>Hyperparameters</h2>
  <div class="panel">
    <table id="hypers"></table>
  </div>
</main>
<div id="tip"></div>
<script>
const D = __DATA__;
let agent = 0;
let V = D.views[0];
document.title = "Cold start — " + D.env;
document.getElementById("title").textContent = D.env;

function canvas(id) {
  const c = document.getElementById(id);
  const r = c.getBoundingClientRect();
  const dpr = window.devicePixelRatio || 1;
  c.width = Math.max(1, Math.floor(r.width * dpr));
  c.height = Math.max(1, Math.floor(r.height * dpr));
  const g = c.getContext("2d");
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  return {g, w: r.width, h: r.height};
}
const PAD = {l: 72, r: 14, t: 14, b: 40};
const tip = document.getElementById("tip");
function num(v) {
  if (v == null || Number.isNaN(v)) return "—";
  if (v === 0) return "0";
  const a = Math.abs(v);
  if (a < 0.001 || a >= 10000) return v.toExponential(2);
  if (a >= 100) return String(Math.round(v));
  const p = a >= 10 ? 10 : a >= 1 ? 100 : 1000;
  return String(Math.round(v * p) / p);
}
function paint(c, cursorX) {
  const spec = c._spec;
  const {g, w, h} = canvas(c.id);
  const x0 = spec.x0;
  const x1 = spec.x1 === x0 ? x0 + 1 : spec.x1;
  const y0 = spec.y0;
  const y1 = spec.y1 === y0 ? y0 + 1 : spec.y1;
  const plotR = w - PAD.r;
  const plotB = h - PAD.b;
  const X = x => PAD.l + (x - x0) / (x1 - x0) * (plotR - PAD.l);
  const Y = y => PAD.t + (1 - (y - y0) / (y1 - y0)) * (plotB - PAD.t);
  g.font = "11px ui-sans-serif, system-ui, sans-serif";
  g.textBaseline = "middle";
  g.lineWidth = 1;
  g.textAlign = "center";
  for (const x of [x0, (x0 + x1) / 2, x1]) {
    const px = X(x);
    g.strokeStyle = "#2a3344";
    g.beginPath(); g.moveTo(px, PAD.t); g.lineTo(px, plotB); g.stroke();
    g.fillStyle = "#93a0b4";
    g.fillText(num(x), px, plotB + 12);
  }
  g.textAlign = "right";
  for (const y of [y0, (y0 + y1) / 2, y1]) {
    const py = Y(y);
    g.strokeStyle = "#2a3344";
    g.beginPath(); g.moveTo(PAD.l, py); g.lineTo(plotR, py); g.stroke();
    g.fillStyle = "#93a0b4";
    g.fillText(num(y), PAD.l - 8, py);
  }
  g.textAlign = "center";
  g.fillStyle = "#e7edf6";
  g.fillText(spec.xlabel, (PAD.l + plotR) / 2, h - 8);
  g.save();
  g.translate(14, (PAD.t + plotB) / 2);
  g.rotate(-Math.PI / 2);
  g.fillText(spec.ylabel, 0, 0);
  g.restore();
  if (spec.bars && spec.bars.length) {
    const bw = (plotR - PAD.l) / spec.bars.length;
    for (let i = 0; i < spec.bars.length; i++) {
      const b = spec.bars[i];
      const bh = (b.v - y0) / (y1 - y0) * (plotB - PAD.t);
      g.fillStyle = b.color;
      g.fillRect(PAD.l + i * bw + 1, plotB - bh, Math.max(1, bw - 2), Math.max(0, bh));
    }
  }
  g.lineWidth = 2;
  for (const line of spec.lines || []) {
    if (!line.pts.length) continue;
    g.beginPath();
    g.strokeStyle = line.color;
    g.setLineDash(line.dash || []);
    line.pts.forEach((p, i) => i ? g.lineTo(X(p[0]), Y(p[1])) : g.moveTo(X(p[0]), Y(p[1])));
    g.stroke();
  }
  g.lineWidth = 1;
  for (const m of spec.marks || []) {
    if (m.x < x0 || m.x > x1) continue;
    g.strokeStyle = m.color;
    g.setLineDash([4, 3]);
    g.beginPath(); g.moveTo(X(m.x), PAD.t); g.lineTo(X(m.x), plotB); g.stroke();
  }
  g.setLineDash([]);
  if (spec.note) {
    g.fillStyle = "#93a0b4";
    g.textAlign = "center";
    g.fillText(spec.note, (PAD.l + plotR) / 2, (PAD.t + plotB) / 2);
  }
  if (cursorX != null) {
    g.strokeStyle = "#e7edf6";
    g.beginPath(); g.moveTo(cursorX, PAD.t); g.lineTo(cursorX, plotB); g.stroke();
  }
}
function drawChart(id, spec) {
  const c = document.getElementById(id);
  c._spec = spec;
  paint(c, null);
  const key = document.getElementById(id + "-key");
  key.replaceChildren();
  for (const item of spec.key) {
    const sw = document.createElement("span");
    sw.className = "swatch";
    sw.style.background = item.color;
    key.appendChild(sw);
    key.appendChild(document.createTextNode(item.name));
  }
}
function at(pts, x) {
  if (!pts.length) return null;
  if (x <= pts[0][0]) return pts[0][1];
  for (let i = 1; i < pts.length; i++) {
    if (x <= pts[i][0]) {
      const a = pts[i - 1], b = pts[i];
      const span = b[0] - a[0] || 1;
      return a[1] + (x - a[0]) / span * (b[1] - a[1]);
    }
  }
  return pts[pts.length - 1][1];
}
function tipLine(color, text) {
  const row = document.createElement("div");
  if (color) {
    const sw = document.createElement("span");
    sw.className = "swatch";
    sw.style.marginLeft = "0";
    sw.style.background = color;
    row.appendChild(sw);
  }
  row.appendChild(document.createTextNode(text));
  tip.appendChild(row);
}
function bindChart(id) {
  const c = document.getElementById(id);
  c.addEventListener("mousemove", (ev) => {
    const spec = c._spec;
    if (!spec) return;
    const rect = c.getBoundingClientRect();
    const px = ev.clientX - rect.left;
    const plot = rect.width - PAD.l - PAD.r;
    if (px < PAD.l || px > rect.width - PAD.r) {
      tip.style.display = "none";
      paint(c, null);
      return;
    }
    paint(c, px);
    const x1 = spec.x1 === spec.x0 ? spec.x0 + 1 : spec.x1;
    const x = spec.x0 + (px - PAD.l) / plot * (x1 - spec.x0);
    tip.replaceChildren();
    tipLine(null, spec.xlabel + "  " + num(x));
    for (const line of spec.lines || []) {
      if (line.pts.length) tipLine(line.color, line.name + "  " + num(at(line.pts, x)));
    }
    if (spec.bars && spec.bars.length) {
      const i = Math.min(spec.bars.length - 1, Math.max(0, Math.floor((x - spec.x0) / (x1 - spec.x0) * spec.bars.length)));
      tipLine(spec.bars[i].color, spec.bars[i].name + "  " + spec.bars[i].v);
    }
    for (const m of spec.marks || []) {
      const mx = PAD.l + (m.x - spec.x0) / (x1 - spec.x0) * plot;
      if (Math.abs(px - mx) < 8) tipLine(m.color, m.name);
    }
    placeTip(ev);
  });
  c.addEventListener("mouseleave", () => {
    tip.style.display = "none";
    if (c._spec) paint(c, null);
  });
}
function placeTip(ev) {
  tip.style.display = "block";
  const left = Math.min(ev.clientX + 14, window.innerWidth - tip.offsetWidth - 8);
  let top = ev.clientY + 14;
  if (top + tip.offsetHeight > window.innerHeight) top = ev.clientY - tip.offsetHeight - 8;
  tip.style.left = Math.max(8, left) + "px";
  tip.style.top = Math.max(8, top) + "px";
}
function samples(base, span) {
  const pts = [];
  const step = Math.max(span / 80, 1);
  for (let d = 0; d < span; d += step) pts.push([d, Math.pow(base, d)]);
  pts.push([span, Math.pow(base, span)]);
  return pts;
}
function drawLines() {
  const xs = V.cdfX;
  const x1 = xs.length ? xs[xs.length - 1] : 1;
  drawChart("cdf", {
    xlabel: "step", ylabel: "share of episodes", x0: 0, x1: x1, y0: 0, y1: 1,
    lines: [{name: "seen a reward", color: "#7aa2f7", pts: xs.map((x, i) => [x, V.cdfY[i]])}],
    marks: [{x: D.reach, color: "#e6c364", name: "credit window"}],
    key: [
      {color: "#7aa2f7", name: "episodes that have seen a reward by this step"},
      {color: "#e6c364", name: "dashed line: credit window, " + D.reach + " steps"},
    ],
  });
  const peak = Math.max(0.01, ...V.rate, 0);
  drawChart("rate", {
    xlabel: "step", ylabel: "nonzero share", x0: 0, x1: x1, y0: 0, y1: peak,
    lines: [{name: "nonzero reward", color: "#3dce8a", pts: xs.map((x, i) => [x, V.rate[i] || 0])}],
    key: [{color: "#3dce8a", name: "share of steps in the bin with a nonzero reward"}],
  });
  const span = Math.min(4000, Math.max(D.horizon * 2, D.gaeK * 2, 32));
  drawChart("decay", {
    xlabel: "steps later", ylabel: "credit left", x0: 0, x1: span, y0: 0, y1: 1,
    lines: [
      {name: "γ^d", color: "#7aa2f7", pts: samples(D.gamma, span)},
      {name: "(γλ)^d", color: "#e6c364", pts: samples(D.gamma * D.lam, span)},
    ],
    marks: [{x: D.horizon, color: "#93a0b4", name: "rollout horizon"}],
    key: [
      {color: "#7aa2f7", name: "γ^d, discount alone"},
      {color: "#e6c364", name: "(γλ)^d, what GAE keeps while the value is ~0"},
      {color: "#93a0b4", name: "dashed line: rollout horizon, " + D.horizon + " steps"},
    ],
  });
  const counts = V.gaps.counts || [];
  const width = V.gaps.width || 1;
  const edges = V.gaps.edges || [];
  const bars = counts.map((v, i) => ({
    v: v, color: edges[i] <= D.reach ? "#e6c364" : "#3d4d66",
    name: "gaps of " + edges[i] + "–" + (edges[i] + width) + " steps",
  }));
  drawChart("gaps", {
    xlabel: "steps between rewards", ylabel: "count",
    x0: 0, x1: counts.length ? edges[edges.length - 1] + width : 1,
    y0: 0, y1: Math.max(1, ...counts, 0),
    bars: bars,
    note: counts.length ? "" : "no episode had two rewards",
    key: counts.length ? [
      {color: "#e6c364", name: "gap inside the credit window"},
      {color: "#3d4d66", name: "gap outside the credit window"},
    ] : [],
  });
}
function colorOf(v, scale) {
  if (v === null || v === undefined) return "#0c0f14";
  if (v === 0) return "#2c3548";
  const t = Math.min(1, Math.log1p(Math.abs(v)) / scale);
  const mix = 0.25 + 0.75 * t;
  if (v > 0) return "rgb(" + Math.round(30*mix) + "," + Math.round(180*mix) + "," + Math.round(110*mix) + ")";
  return "rgb(" + Math.round(210*mix) + "," + Math.round(70*mix) + "," + Math.round(80*mix) + ")";
}
function drawHeat() {
  const {g, w, h} = canvas("heat");
  const rows = V.heat.rows;
  if (!rows.length) return;
  const cols = rows[0].length;
  let peak = 0.01;
  for (const row of rows) for (const v of row) if (v) peak = Math.max(peak, Math.abs(v));
  const scale = Math.log1p(peak);
  const cw = w / cols, ch = h / rows.length;
  for (let r = 0; r < rows.length; r++) {
    for (let c = 0; c < cols; c++) {
      g.fillStyle = colorOf(rows[r][c], scale);
      g.fillRect(c * cw, r * ch, cw + 0.4, ch + 0.4);
    }
  }
}
function litMask(rewards) {
  const n = rewards.length;
  const lit = new Array(n);
  let nxt = n;
  for (let t = n - 1; t >= 0; t--) {
    if (rewards[t] !== 0) nxt = t;
    const d = nxt < n ? nxt - t : n;
    lit[t] = d <= D.reach ? 1 : 0;
  }
  return lit;
}
function drawStrip(hover) {
  const c = document.getElementById("strip");
  const rewards = V.traces[epIndex] || [];
  const lit = litMask(rewards);
  const n = rewards.length;
  const rewardY = 16, rewardH = 34;
  const creditY = 62, creditH = 28;
  const view = Math.max(1, c.parentElement.clientWidth);
  const cellW = n ? Math.max(1, view / n) : view;
  const cssW = n && view / n < 1 ? n : view;
  const cssH = 108;
  c.style.width = cssW + "px";
  c.style.height = cssH + "px";
  const dpr = Math.min(window.devicePixelRatio || 1, 16384 / cssW);
  const bw = Math.max(1, Math.floor(cssW * dpr));
  const bh = Math.max(1, Math.floor(cssH * dpr));
  if (c.width !== bw || c.height !== bh) { c.width = bw; c.height = bh; }
  const g = c.getContext("2d");
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.clearRect(0, 0, cssW, cssH);
  let peak = 0.01;
  for (const v of rewards) peak = Math.max(peak, Math.abs(v));
  const scale = Math.log1p(peak);
  c._strip = {
    n: n, cellW: cellW,
    rewardY: rewardY, rewardH: rewardH, creditY: creditY, creditH: creditH,
    rewards: rewards, lit: lit,
  };
  document.getElementById("strip-note").textContent = n ? "length " + n : "";
  if (!n) return;
  for (let i = 0; i < n; i++) {
    const x = i * cellW;
    g.fillStyle = colorOf(rewards[i], scale);
    g.fillRect(x, rewardY, cellW, rewardH);
    g.fillStyle = lit[i] ? "#e6c364" : "#242b3a";
    g.fillRect(x, creditY, cellW, creditH);
  }
  if (hover != null && hover >= 0 && hover < n) {
    const x = hover * cellW;
    g.fillStyle = "rgba(231, 237, 246, 0.38)";
    g.fillRect(x, rewardY, cellW, creditY + creditH - rewardY);
  }
}
function rewardSwatch(v) {
  if (v > 0) return "#3dce8a";
  if (v < 0) return "#f07178";
  return "#8b9bb4";
}
function bindStrip() {
  const c = document.getElementById("strip");
  c.addEventListener("mousemove", (ev) => {
    const rect = c.getBoundingClientRect();
    const px = ev.clientX - rect.left;
    const py = ev.clientY - rect.top;
    const spec = c._strip;
    if (!spec || !spec.n) return;
    const onReward = py >= spec.rewardY && py < spec.rewardY + spec.rewardH;
    const onCredit = py >= spec.creditY && py < spec.creditY + spec.creditH;
    let i = Math.floor(px / spec.cellW);
    if (i === spec.n) i = spec.n - 1;
    if (i < 0 || i >= spec.n || (!onReward && !onCredit)) {
      tip.style.display = "none";
      if (c._hover != null) { c._hover = null; drawStrip(null); }
      return;
    }
    if (c._hover !== i) { c._hover = i; drawStrip(i); }
    const cell = c._strip;
    tip.replaceChildren();
    tipLine(null, "step  " + i);
    tipLine(rewardSwatch(cell.rewards[i]), "reward  " + num(cell.rewards[i]));
    tipLine(cell.lit[i] ? "#e6c364" : "#8b9bb4", "credit  " + (cell.lit[i] ? "in window" : "outside"));
    placeTip(ev);
  });
  c.addEventListener("mouseleave", () => {
    tip.style.display = "none";
    c._hover = null;
    drawStrip(null);
  });
}
function setEpisode(index) {
  const n = V.traces.length;
  if (!n) return;
  epIndex = Math.max(0, Math.min(n - 1, index));
  document.getElementById("ep").value = epIndex;
  tip.style.display = "none";
  document.getElementById("strip")._hover = null;
  drawStrip(null);
}
function selectAgent(index) {
  agent = index;
  V = D.views[agent];
  document.getElementById("sub").textContent = D.episodes + " episodes, random policy, agent " + agent;
  document.getElementById("heat-who").textContent = "agent " + agent;
  document.querySelectorAll("#agent-pick button").forEach((b, i) => b.classList.toggle("on", i === agent));
  document.querySelectorAll("#agents tr").forEach((tr, i) => tr.classList.toggle("on", i === agent + 1));
  const cards = document.getElementById("cards");
  cards.replaceChildren();
  for (const c of V.cards) {
    const el = document.createElement("div");
    el.className = "card";
    el.innerHTML = '<div class="k"></div><div class="v"></div><div class="s"></div>';
    el.children[0].textContent = c.label;
    el.children[1].textContent = c.value;
    el.children[2].textContent = c.sub;
    cards.appendChild(el);
  }
  tip.style.display = "none";
  document.getElementById("strip")._hover = null;
  drawLines();
  drawHeat();
  drawStrip(null);
}

function fillTable(id, headers, rows) {
  const table = document.getElementById(id);
  const hr = document.createElement("tr");
  headers.forEach((h, i) => {
    const th = document.createElement("th");
    th.textContent = h;
    if (i) th.className = "num";
    hr.appendChild(th);
  });
  table.appendChild(hr);
  for (const row of rows) {
    const tr = document.createElement("tr");
    row.forEach((cell, i) => {
      const td = document.createElement("td");
      td.textContent = cell;
      if (i) td.className = "num";
      tr.appendChild(td);
    });
    table.appendChild(tr);
  }
}
fillTable("agents",
  ["agent", "episodes with reward", "median steps to first", "mean return",
   "nonzero steps", "positive", "negative", "steps lit", "median gap"],
  D.agents.map(a => [a.agent, a.with, a.first, a.ret, a.nz, a.pos, a.neg, a.lit, a.gap]));
fillTable("hypers", ["section", "key", "value"],
  D.hypers.map(h => [h.section, h.key, h.value]));
let epIndex = 0;
const epInput = document.getElementById("ep");
epInput.max = Math.max(0, D.views[0].traces.length - 1);
epInput.addEventListener("change", () => setEpisode(Number(epInput.value)));
document.getElementById("ep-prev").addEventListener("click", () => setEpisode(epIndex - 1));
document.getElementById("ep-next").addEventListener("click", () => setEpisode(epIndex + 1));
document.getElementById("heat").addEventListener("click", (ev) => {
  const rect = ev.currentTarget.getBoundingClientRect();
  const row = Math.floor((ev.clientY - rect.top) / rect.height * V.traces.length);
  setEpisode(row);
});
const agentPick = document.getElementById("agent-pick");
D.views.forEach((_, i) => {
  const b = document.createElement("button");
  b.type = "button";
  b.textContent = String(i);
  b.addEventListener("click", () => selectAgent(i));
  agentPick.appendChild(b);
});
document.querySelectorAll("#agents tr").forEach((tr, i) => {
  if (!i) return;
  tr.style.cursor = "pointer";
  tr.addEventListener("click", () => selectAgent(i - 1));
});
selectAgent(0);
["cdf", "rate", "decay", "gaps"].forEach(bindChart);
bindStrip();
window.addEventListener("resize", () => {
  const strip = document.getElementById("strip");
  drawStrip(strip._hover == null ? null : strip._hover);
});
</script>
</body>
</html>
"""


def main():
    parser = argparse.ArgumentParser(description="Random-policy reward report")
    parser.add_argument("env", choices=ENVS)
    parser.add_argument("--episodes", type=int, default=400)
    parser.add_argument("--max-steps", type=int, default=8192)
    args = parser.parse_args()
    if args.episodes < 1 or args.max_steps < 1:
        raise SystemExit("episodes and max-steps must be positive")

    out_dir = Path(__file__).resolve().parent
    binary = Path(__file__).resolve().parent / f"coldstart_{args.env}"
    trace_path = out_dir / f"{args.env}.bin"
    html_path = out_dir / f"{args.env}.html"

    cmd = ["./mybuild.sh"]
    if args.env != "rcssfull":
        cmd.append(args.env)
    subprocess.run(cmd, cwd=ROOT, check=True)
    subprocess.run(
        [str(binary), str(trace_path), str(args.episodes), str(args.max_steps)],
        cwd=ROOT,
        check=True,
    )
    trace = read_trace(trace_path)
    ini = overlay_ini(args.env)
    html, primary = build_page(args.env, trace, ini)
    html_path.write_text(html)
    print(f"{args.env}")
    print(f"  episodes with reward   {primary['episodes_with_reward']:.1%}")
    print(f"  median steps to first  {primary['median_first']}")
    print(f"  nonzero steps          {primary['nonzero_steps']:.1%}")
    print(f"  steps in credit window {primary['lit_steps']:.1%}")
    print(f"  median reward gap      {primary['median_gap']}")
    print(f"  mean return            {primary['mean_return']:.4g}")
    print(f"wrote {html_path.relative_to(ROOT)}")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as exc:
        sys.exit(exc.returncode)
