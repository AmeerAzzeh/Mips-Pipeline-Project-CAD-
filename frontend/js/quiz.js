/* Practice quiz: a random short program + a mode; the student predicts the
   total cycles and stall cycles (and forwards), then the real C++ engine
   checks the answer and explains every stall. */
(function () {
  "use strict";
  const esc = (s) => String(s ?? "").replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
  const MODE_NAMES = { 1: "No Hazard Prevention (stalls only)", 2: "Forwarding", 3: "Reordering (no forwarding)", 4: "Reordering + Forwarding" };
  const REGS = ["$t0", "$t1", "$t2", "$t3", "$t4", "$t5"];
  const INIT_REGS = { 8: 3, 9: 7, 10: 2, 11: 9, 12: 4, 13: 6 };
  const INIT_MEM = { 0: 5, 4: 9, 8: 2, 12: 7 };
  const LEVELS = {
    easy: { n: [3, 4], ops: ["add", "sub", "and", "or", "addi"], modes: ["1", "2"], askFwd: false },
    medium: { n: [4, 5], ops: ["add", "sub", "or", "addi", "lw", "lw"], modes: ["1", "2"], askFwd: true },
    hard: { n: [5, 6], ops: ["add", "sub", "and", "addi", "lw", "lw", "sw"], modes: ["1", "2", "3", "4"], askFwd: true },
  };

  const rnd = (a) => a[Math.floor(Math.random() * a.length)];
  const rint = (lo, hi) => lo + Math.floor(Math.random() * (hi - lo + 1));

  /* Random program in which sources are often taken from the last 1-3 results, so RAW hazards appear. */
  function generate(level) {
    const L = LEVELS[level];
    const n = rint(L.n[0], L.n[1]);
    const written = [];
    const src = () => (written.length && Math.random() < 0.65 ? rnd(written.slice(-3)) : rnd(REGS));
    const lines = [];
    for (let i = 0; i < n; i++) {
      let op = rnd(L.ops);
      if (op === "sw" && !written.length) op = "add";
      const d = rnd(REGS);
      const off = rnd([0, 4, 8, 12]);
      if (op === "lw") lines.push(`lw   ${d}, ${off}($zero)`);
      else if (op === "sw") lines.push(`sw   ${src()}, ${off}($zero)`);
      else if (op === "addi") lines.push(`addi ${d}, ${src()}, ${rint(1, 20)}`);
      else lines.push(`${op.padEnd(4)} ${d}, ${src()}, ${src()}`);
      if (op !== "sw") written.push(d);
    }
    // make sure at least one RAW dependency exists
    if (!lines.some((l, i) => i > 0 && /,\s*(\$t\d)/.test(l))) return generate(level);
    return lines.join("\n") + "\n";
  }

  const st = { level: "easy", q: null, score: 0, total: 0, checked: false, getOpts: () => ({}), loadIntoEditor: null };

  function newQuestion() {
    const L = LEVELS[st.level];
    st.q = { code: generate(st.level), mode: rnd(L.modes), askFwd: L.askFwd, data: null };
    st.checked = false;
    draw();
  }

  async function fetchAnswer() {
    if (st.q.data) return st.q.data;
    const body = Object.assign({}, st.getOpts(), { code: st.q.code, registers: INIT_REGS, memory: INIT_MEM });
    const r = await fetch("/api/simulate", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) });
    const d = await r.json();
    if (!d.ok) throw new Error((d.errors && d.errors[0] && d.errors[0].message) || "simulation failed");
    st.q.data = d;
    return d;
  }

  function explain(d, mode) {
    const res = d.modes[mode];
    const c = d.comparison.find((x) => String(x.mode) === mode);
    const N = c.instructions;
    // group stall cycles by (consumer, producer, register)
    const groups = {};
    for (const s of res.stallEvents || []) {
      const k = `${s.consumerIdx}|${s.producerIdx}|${s.regName}`;
      (groups[k] = groups[k] || { ...s, n: 0 }).n++;
    }
    const items = Object.values(groups).map((g) =>
      `<li><b>${g.n}</b> stall${g.n > 1 ? "s" : ""}: <span class="mono">I${g.consumerIdx + 1}</span> needs <span class="mono">${esc(g.regName)}</span> from <span class="mono">I${g.producerIdx + 1}</span>${g.loadUse && (mode === "2" || mode === "4") ? " — <b>load-use</b> (lw data is ready only after MA)" : ""}</li>`);
    const fw = (res.forwardEvents || []).map((f) =>
      `<li><span class="mono">${esc(f.regName)}</span>: I${f.producerIdx + 1} → I${f.consumerIdx + 1} via ${esc(f.path)}</li>`);
    let h = `<div class="formula">Cycles = (N + 4) + stalls${c.flushes ? " + flushes" : ""} = (${N} + 4) + ${c.stalls}${c.flushes ? " + " + c.flushes : ""} = <b>${c.cycles}</b></div>`;
    if (res.reorder && res.reorder.changed) {
      h += `<div class="note">The scheduler reordered the code first:<div class="codelist" style="margin-top:6px">${res.program.map((p, i) => `<div class="ln"><span class="n">${i + 1}</span>${esc(p.text)}</div>`).join("")}</div></div>`;
    }
    h += items.length ? `<h3 class="sec">Why the stalls</h3><ul>${items.join("")}</ul>` : `<p class="hint">No stalls: every dependency is far enough apart${mode === "2" || mode === "4" ? " or is covered by forwarding" : ""}.</p>`;
    if (fw.length) h += `<h3 class="sec">Forwarding paths used (${fw.length})</h3><ul>${fw.join("")}</ul>`;
    h += `<h3 class="sec">Timing diagram</h3><div class="mini">${Pipeline.mini(res)}</div>`;
    return h;
  }

  function field(id, label) {
    return `<label class="qfield"><span>${label}</span><input type="text" inputmode="numeric" autocomplete="off" id="${id}" ${st.checked ? "disabled" : ""}></label>`;
  }

  function draw() {
    const m = st.mount;
    if (!m) return;
    const q = st.q;
    const pct = st.total ? Math.round((100 * st.score) / st.total) : 0;
    const split = !!st.getOpts().splitRegisterFile;
    let h = `<div class="quiz-head">
      <div class="subtabs">${Object.keys(LEVELS).map((l) => `<button class="btn small ${l === st.level ? "primary" : ""}" data-level="${l}">${l[0].toUpperCase() + l.slice(1)}</button>`).join("")}</div>
      <span class="spacer" style="flex:1"></span>
      <span class="badge ${pct >= 70 ? "ok" : st.total ? "warn" : ""}">Score ${st.score} / ${st.total}${st.total ? ` · ${pct}%` : ""}</span>
      <button class="btn small" id="qNew">↻ New question</button></div>`;
    h += `<div class="two quiz-body"><div>
        <h3 class="sec">Program</h3><div class="codelist">${q.code.trim().split("\n").map((l, i) => `<div class="ln"><span class="n">I${i + 1}</span>${esc(l)}</div>`).join("")}</div>
        <div class="note">Mode <b>${q.mode} · ${MODE_NAMES[q.mode]}</b>. Pipeline IF RR EX MA WR, register file ${split ? "split-cycle (write then read in the same cycle)" : "not split (RR only after the producer's WR — lecture model)"}.</div>
      </div><div>
        <h3 class="sec">Your prediction</h3>
        <div class="qfields">${field("qCycles", "Total clock cycles")}${field("qStalls", "Stall cycles")}${q.askFwd && (q.mode === "2" || q.mode === "4") ? field("qFwd", "Forwarded operands") : ""}</div>
        <div class="run-row" style="padding:10px 0 0">
          <button class="btn primary" id="qCheck" ${st.checked ? "disabled" : ""}>✔ Check answer</button>
          <button class="btn" id="qShow" ${st.checked ? "disabled" : ""}>Show answer</button>
          <button class="btn" id="qLoad" title="Open this program in the editor and simulate it">Open in simulator</button>
        </div>
        <details class="fold"><summary>Hints (rules of this simulator)</summary><div class="formula">
          Ideal cycles = N + 4<br>
          No forwarding: consumer at distance d stalls ${split ? "max(0, 3 − d)" : "max(0, 4 − d)"} cycles<br>
          Forwarding: only a load followed immediately by a user stalls (1 cycle)<br>
          Reordering: independent instructions are moved into the stall slots</div></details>
        <div id="qResult"></div>
      </div></div>`;
    m.innerHTML = h;
    m.querySelectorAll("[data-level]").forEach((b) => (b.onclick = () => { st.level = b.dataset.level; newQuestion(); }));
    m.querySelector("#qNew").onclick = newQuestion;
    m.querySelector("#qCheck").onclick = () => check(false);
    m.querySelector("#qShow").onclick = () => check(true);
    m.querySelector("#qLoad").onclick = () => st.loadIntoEditor && st.loadIntoEditor(q.code, INIT_REGS, INIT_MEM, q.mode);
  }

  async function check(reveal) {
    const m = st.mount;
    const out = m.querySelector("#qResult");
    const val = (id) => {
      const e = m.querySelector("#" + id);
      const s = e ? e.value.trim().replace(/[٠-٩]/g, (ch) => ch.charCodeAt(0) - 0x0660).replace(/[۰-۹]/g, (ch) => ch.charCodeAt(0) - 0x06F0) : "";
      return s !== "" && /^\d+$/.test(s) ? +s : null;
    };
    const guess = { cycles: val("qCycles"), stalls: val("qStalls"), fwd: val("qFwd") };
    if (!reveal && (guess.cycles == null || guess.stalls == null)) {
      out.innerHTML = '<div class="note assume">Enter the total cycles and the stall cycles first.</div>';
      return;
    }
    let d;
    try { d = await fetchAnswer(); } catch (e) { out.innerHTML = `<div class="note assume">✖ ${esc(e.message)}</div>`; return; }
    const c = d.comparison.find((x) => String(x.mode) === st.q.mode);
    const hasFwd = !!m.querySelector("#qFwd");
    const rows = [["Total clock cycles", guess.cycles, c.cycles], ["Stall cycles", guess.stalls, c.stalls]];
    if (hasFwd) rows.push(["Forwarded operands", guess.fwd, c.forwards]);
    const allOk = !reveal && rows.every((r) => r[1] === r[2]);
    if (!reveal) { st.total++; if (allOk) st.score++; }
    st.checked = true;
    draw();
    m.querySelectorAll(".qfields input").forEach((e) => {
      const g = { qCycles: guess.cycles, qStalls: guess.stalls, qFwd: guess.fwd }[e.id];
      if (g != null) e.value = g;
    });
    m.querySelector("#qResult").innerHTML =
      `<div class="note ${allOk ? "lecture" : reveal ? "" : "assume"}">${reveal ? "Answer revealed (not counted)." : allOk ? "✔ Correct — well done!" : "✖ Not quite. Compare with the engine below."}</div>
      <table class="grid"><thead><tr><th></th><th>Your answer</th><th>Correct</th></tr></thead><tbody>` +
      rows.map((r) => `<tr><td>${r[0]}</td><td class="mono">${r[1] == null ? "—" : r[1]}</td><td class="mono" style="color:${r[1] === r[2] ? "var(--ok)" : "var(--accent)"}">${r[2]}</td></tr>`).join("") +
      `</tbody></table>${explain(d, st.q.mode)}`;
  }

  function render(mount, opts) {
    st.mount = mount;
    st.getOpts = opts.getOpts || st.getOpts;
    st.loadIntoEditor = opts.loadIntoEditor || st.loadIntoEditor;
    if (!st.q) newQuestion();
    else draw();
  }

  window.Quiz = { render, generate };
})();
