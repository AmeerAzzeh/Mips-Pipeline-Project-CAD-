/* Main controller: editor, settings, API calls, cycle control and all panels. */
(function () {
  "use strict";
  const $ = (s, root = document) => root.querySelector(s);
  const $$ = (s, root = document) => Array.from(root.querySelectorAll(s));
  const esc = Pipeline.esc;
  const regName = Pipeline.regName;
  const MODE_NAMES = { 1: "No Hazard Prevention", 2: "Forwarding", 3: "Reordering", 4: "Reordering + Forwarding" };
  const EDITABLE_REGS = [8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 16, 17, 18, 19, 20, 21, 22, 23, 2, 3, 4, 5, 6, 7, 1, 28, 29, 30, 31, 26, 27];

  const S = {
    data: null,          // response of /api/simulate (all four modes)
    mode: "1",
    cycle: 0,
    playing: false,
    timer: null,
    regFmt: "dec",
    tab: "pipeline",
    dirty: false,
    reorderView: null,
    exampleId: "ex4",
  };
  const cur = () => (S.data ? S.data.modes[S.mode] : null);
  const maxCycle = () => (cur() ? Pipeline.totalCycles(cur()) : 0);
  const I = (k) => "I" + (k + 1);

  /* ---------------------------------------------------------------- toast */
  let toastTimer = null;
  function toast(msg, bad) {
    const t = $("#toast");
    t.innerHTML = msg;
    t.className = "toast show" + (bad ? " bad" : "");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => (t.className = "toast"), 3800);
  }

  /* --------------------------------------------------------------- editor */
  const code = $("#code");
  const OPS = /^(add|addi|sub|mul|and|andi|or|ori|xor|xori|nor|sll|srl|sra|slt|slti|lw|sw|beq|bne|j|nop)$/i;
  let errorLines = new Set();

  function highlightLine(line) {
    let comment = "";
    const ci = line.search(/[#;]/);
    if (ci >= 0) { comment = line.slice(ci); line = line.slice(0, ci); }
    let out = esc(line).replace(/(\$[a-z0-9]+)|(-?0x[0-9a-f]+|-?\b\d+\b)|([A-Za-z_.][\w.]*:)|(\b[a-z]+\b)/gi, (m, reg, num, label, word) => {
      if (reg) return `<span class="tok-reg">${reg}</span>`;
      if (num) return `<span class="tok-num">${num}</span>`;
      if (label) return `<span class="tok-label">${label}</span>`;
      if (word && OPS.test(word)) return `<span class="tok-op">${word}</span>`;
      if (word) return `<span class="tok-label">${word}</span>`;
      return m;
    });
    if (comment) out += `<span class="tok-com">${esc(comment)}</span>`;
    return out;
  }
  function refreshEditor() {
    const lines = code.value.split("\n");
    $("#highlight").innerHTML = lines.map((l, i) => {
      const h = highlightLine(l) || " ";
      return errorLines.has(i + 1) ? `<span class="line-err">${h}</span>` : h;
    }).join("\n") + "\n";
    $("#gutter").innerHTML = lines.map((_, i) => (errorLines.has(i + 1) ? `<span class="err">${i + 1}</span>` : i + 1)).join("\n");
    syncScroll();
  }
  function syncScroll() {
    $("#highlight").scrollTop = code.scrollTop;
    $("#highlight").scrollLeft = code.scrollLeft;
    $("#gutter").scrollTop = code.scrollTop;
  }
  code.addEventListener("input", () => {
    errorLines = new Set();
    refreshEditor();
    if (S.data) { S.dirty = true; setStatus("edited — re-run", "warn"); }
  });
  code.addEventListener("scroll", syncScroll);
  code.addEventListener("keydown", (e) => {
    if (e.key === "Tab") {
      e.preventDefault();
      const s = code.selectionStart;
      code.setRangeText("    ", s, code.selectionEnd, "end");
      code.dispatchEvent(new Event("input"));
    } else if (e.key === "Enter" && (e.ctrlKey || e.metaKey)) {
      e.preventDefault();
      run();
    }
  });
  function setStatus(text, kind) {
    const b = $("#codeStatus");
    b.textContent = text;
    b.className = "badge" + (kind ? " " + kind : "");
  }
  function showDiagnostics(errors, warnings, okMsg) {
    errorLines = new Set((errors || []).map((e) => e.line).filter(Boolean));
    refreshEditor();
    let h = "";
    for (const e of errors || []) h += `<div class="e">✖ ${e.line ? "Line " + e.line + ": " : ""}${esc(e.message)}</div>`;
    for (const w of warnings || []) h += `<div class="w">⚠ Line ${w.line}: ${esc(w.message)}</div>`;
    if (!h && okMsg) h = `<div class="ok">✔ ${okMsg}</div>`;
    $("#diag").innerHTML = h || '<span class="hint">No problems found.</span>';
  }

  /* -------------------------------------------------------- initial state */
  function buildInitEditors() {
    $("#initRegs").innerHTML = EDITABLE_REGS.map((r) => `<label title="register ${r}">${regName(r)}<input data-reg="${r}" type="text" value="0"></label>`).join("");
    $("#initRegs").addEventListener("input", markDirty);
  }
  function setInitRegs(regs) {
    $$("#initRegs input").forEach((inp) => (inp.value = regs[inp.dataset.reg] ?? 0));
  }
  function memRow(addr, value) {
    const d = document.createElement("div");
    d.className = "r";
    d.innerHTML = `<input type="text" class="ma" placeholder="address" value="${addr}"><input type="text" class="mv" placeholder="value" value="${value}"><button class="btn small ghost" title="remove">✕</button>`;
    d.querySelector("button").onclick = () => { d.remove(); markDirty(); };
    d.addEventListener("input", markDirty);
    return d;
  }
  function setInitMem(mem) {
    const box = $("#initMem");
    box.innerHTML = "";
    const entries = Object.entries(mem);
    if (!entries.length) box.appendChild(memRow("", ""));
    for (const [a, v] of entries) box.appendChild(memRow(a, v));
  }
  function parseNum(s) {
    s = String(s).trim();
    if (s === "") return null;
    const neg = s.startsWith("-");
    const body = neg ? s.slice(1) : s;
    const v = /^0x[0-9a-f]+$/i.test(body) ? parseInt(body, 16) : /^\d+$/.test(body) ? parseInt(body, 10) : NaN;
    return Number.isNaN(v) ? NaN : neg ? -v : v;
  }
  function collectInit() {
    const registers = {};
    for (const inp of $$("#initRegs input")) {
      const v = parseNum(inp.value);
      if (Number.isNaN(v)) throw new Error(`Initial value of ${regName(+inp.dataset.reg)} is not a number.`);
      if (v) registers[inp.dataset.reg] = v;
    }
    const memory = {};
    for (const row of $$("#initMem .r")) {
      const a = parseNum(row.querySelector(".ma").value), v = parseNum(row.querySelector(".mv").value);
      if (a === null && v === null) continue;
      if (Number.isNaN(a) || a === null || a < 0 || a % 4) throw new Error(`Memory address "${row.querySelector(".ma").value}" must be a non-negative multiple of 4.`);
      if (Number.isNaN(v)) throw new Error(`Memory value at ${a} is not a number.`);
      memory[a] = v ?? 0;
    }
    return { registers, memory };
  }
  function markDirty() {
    if (S.data) { S.dirty = true; setStatus("edited — re-run", "warn"); }
  }

  /* ------------------------------------------------------------- examples */
  function loadExample(id) {
    const ex = MIPS_EXAMPLES.find((e) => e.id === id) || MIPS_EXAMPLES[0];
    S.exampleId = ex.id;
    $("#exampleSelect").value = ex.id;
    code.value = ex.code;
    setInitRegs(ex.regs);
    setInitMem(ex.mem);
    errorLines = new Set();
    refreshEditor();
    showDiagnostics([], [], `Loaded "${ex.name}". Press Run Simulation.`);
  }

  /* ------------------------------------------------------------------ API */
  function requestBody() {
    const init = collectInit();
    return {
      code: code.value,
      registers: init.registers,
      memory: init.memory,
      splitRegisterFile: $("#optSplit").checked,
      memBytes: +$("#optMem").value,
      maxCycles: +$("#optMaxCycles").value || 2000,
      clockPeriodNs: +$("#optClock").value || 1,
    };
  }
  async function post(url, body) {
    const r = await fetch(url, { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) });
    let data;
    try { data = await r.json(); } catch { throw new Error(`Server error (${r.status})`); }
    return data;
  }
  async function validate() {
    let body;
    try { body = requestBody(); } catch (e) { return toast(esc(e.message), true); }
    const d = await post("/api/validate", body).catch((e) => ({ ok: false, errors: [{ line: 0, message: e.message }] }));
    showDiagnostics(d.errors, d.warnings, d.ok ? `Valid program: ${d.program.length} instruction(s), ${d.dependencies.filter((x) => x.type === "RAW").length} RAW dependencies.` : "");
    setStatus(d.ok ? "valid" : "errors", d.ok ? "ok" : "bad");
  }
  async function run() {
    stop();
    let body;
    try { body = requestBody(); } catch (e) { return toast(esc(e.message), true); }
    if (!code.value.trim()) return toast("Write or load a program first.", true);
    document.body.classList.add("loading");
    const d = await post("/api/simulate", body).catch((e) => ({ ok: false, errors: [{ line: 0, message: e.message }] }));
    document.body.classList.remove("loading");
    if (!d.ok) {
      showDiagnostics(d.errors, d.warnings);
      setStatus("errors", "bad");
      toast("Fix the highlighted errors and run again.", true);
      return;
    }
    S.data = d;
    S.dirty = false;
    const res = d.modes[S.mode];
    const rt = res.runtimeError;
    showDiagnostics([], res.warnings, `Simulated ${res.program.length} instruction(s) in all 4 modes.` + (d.statesConsistent ? " All modes reach the same final state." : ""));
    if (rt) $("#diag").innerHTML += `<div class="e">✖ Runtime: ${esc(rt)}</div>`;
    setStatus("simulated", "ok");
    for (const c of d.comparison) $(`[data-stat="${c.mode}"]`).textContent = `${c.cycles} cycles · ${c.stalls} stalls`;
    renderMode(true);
  }

  /* --------------------------------------------------------------- modes */
  function setMode(m, keepCycle) {
    S.mode = String(m);
    $$(".mode-btn").forEach((b) => b.classList.toggle("active", b.dataset.mode === S.mode));
    $("#optFwd").checked = S.mode === "2" || S.mode === "4";
    $("#optReorder").checked = S.mode === "3" || S.mode === "4";
    if (S.data) renderMode(!keepCycle);
  }
  $$(".mode-btn").forEach((b) => b.addEventListener("click", () => setMode(b.dataset.mode, true)));
  function modeFromToggles() {
    setMode(1 + ($("#optFwd").checked ? 1 : 0) + ($("#optReorder").checked ? 2 : 0), true);
  }
  $("#optFwd").addEventListener("change", modeFromToggles);
  $("#optReorder").addEventListener("change", modeFromToggles);
  ["#optSplit", "#optMem", "#optMaxCycles", "#optClock"].forEach((id) => $(id).addEventListener("change", () => S.data && run()));

  function renderMode(resetCycle) {
    const res = cur();
    if (!res) return;
    Pipeline.render($("#pipelineMount"), res, {
      depColors: $("#optDepColors").checked,
      arrows: () => $("#optArrows").checked,
      reveal: () => $("#optReveal").checked,
      onSelectCycle: (c) => { stop(); setCycle(c); },
      onCellClick: (dyn, c, st) => {
        const box = $("#cellDetail");
        box.innerHTML = Pipeline.cellDetail(res, dyn, c, st);
        box.classList.add("show");
        if (st !== "WAIT") { stop(); setCycle(c); }
      },
    });
    $("#cellDetail").classList.remove("show");
    renderPerf();
    const mc = maxCycle();
    $("#cycleSlider").max = mc;
    const c = resetCycle ? 0 : Math.min(S.cycle, mc);
    renderTab(S.tab);
    setCycle(c, true);
  }

  /* ------------------------------------------------ speedup & throughput */
  function renderPerf() {
    const d = S.data;
    const c = d && d.comparison.find((x) => String(x.mode) === S.mode);
    const m1 = d && d.comparison.find((x) => String(x.mode) === "1");
    if (!c || !m1) return;
    const N = c.instructions, C = c.cycles, clk = d.clockPeriodNs;
    const f = (v, n = 3) => (Number.isFinite(v) ? +v.toFixed(n) : "—");
    const tPipe = C * clk, tSeq = 5 * N * clk;
    const sSeq = tPipe ? tSeq / tPipe : 0, sM1 = C ? m1.cycles / C : 0;
    const ipc = C ? N / C : 0, perNs = tPipe ? N / tPipe : 0, mips = perNs * 1000;
    const ideal = N ? (5 * N) / (N + 4) : 0;
    $("#perfMode").textContent = `Mode ${S.mode} · ${MODE_NAMES[S.mode]}`;
    $("#perfMount").innerHTML = `
      <div class="perf-grid">
        <div class="ptile sp"><div class="k">Speedup vs non-pipelined</div><div class="v">${f(sSeq, 2)}×</div>
          <div class="f">= (5 × N × T) / (C × T) = (5 × ${N}) / ${C}</div><div class="bar"><i style="width:${Math.min(100, (sSeq / 5) * 100)}%"></i></div>
          <div class="f">ideal for this program ${f(ideal, 2)}× · limit 5× (number of stages)</div></div>
        <div class="ptile sp2"><div class="k">Speedup vs Mode 1 (stalls only)</div><div class="v">${f(sM1, 2)}×</div>
          <div class="f">= C<sub>Mode 1</sub> / C = ${m1.cycles} / ${C}</div><div class="bar"><i style="width:${Math.max(0, (1 - C / m1.cycles) * 100)}%"></i></div>
          <div class="f">${m1.cycles - C} of ${m1.cycles} cycles saved (${f(100 * (1 - C / m1.cycles), 1)}%)</div></div>
        <div class="ptile tp"><div class="k">Throughput (per cycle)</div><div class="v">${f(ipc, 3)} <small>instr/cycle</small></div>
          <div class="f">= N / C = ${N} / ${C}</div><div class="bar"><i style="width:${Math.min(100, ipc * 100)}%"></i></div>
          <div class="f">ideal pipeline 1 instr/cycle · non-pipelined 0.2</div></div>
        <div class="ptile tp2"><div class="k">Throughput (per time)</div><div class="v">${f(mips, 1)} <small>M instr/s</small></div>
          <div class="f">= N / (C × T) = ${N} / (${C} × ${clk} ns) = ${f(perNs, 4)} instr/ns</div><div class="bar"><i style="width:${Math.min(100, ipc * 100)}%"></i></div>
          <div class="f">non-pipelined: ${f(1000 / (5 * clk), 1)} MIPS · ideal: ${f(1000 / clk, 1)} MIPS</div></div>
      </div>
      <div class="hint perf-legend">N = ${N} committed instructions · C = ${C} cycles · T = ${clk} ns clock · pipelined time ${f(tPipe, 3)} ns vs non-pipelined ${f(tSeq, 3)} ns (5 cycles per instruction). Change T in <i>Pipeline configuration</i>.</div>`;
  }

  /* ------------------------------------------------------------- cycles */
  function setCycle(c, force) {
    const res = cur();
    const mc = maxCycle();
    c = Math.max(0, Math.min(mc, c));
    if (c === S.cycle && !force && res) { /* still refresh dependent views */ }
    S.cycle = c;
    $("#cycleSlider").value = c;
    $("#cycleReadout").textContent = `Cycle ${c} / ${mc}`;
    if (!res) return;
    Pipeline.update(c);
    $("#inspector").innerHTML = Pipeline.stageCards(res, c);
    $("#cycleExplain").innerHTML = Pipeline.cycleExplanation(res, c);
    renderRegisters();
    renderMemory();
    if (S.tab === "datapath") Datapath.update($("#datapathMount"), res, c);
    if (S.tab === "log") {
      $$("#logMount .cyc").forEach((el) => el.classList.toggle("cur", +el.dataset.c === c));
      const el = $(`#logMount .cyc[data-c="${c}"]`);
      if (el && S.playing) el.scrollIntoView({ block: "nearest" });
    }
  }
  function play() {
    if (!cur()) return toast("Run a simulation first.", true);
    if (S.cycle >= maxCycle()) setCycle(0);
    S.playing = true;
    $("#btnPlay").textContent = "⏸ Pause";
    const tick = () => {
      if (!S.playing) return;
      if (S.cycle >= maxCycle()) return stop();
      setCycle(S.cycle + 1);
      S.timer = setTimeout(tick, +$("#speed").value);
    };
    S.timer = setTimeout(tick, 150);
  }
  function stop() {
    S.playing = false;
    clearTimeout(S.timer);
    $("#btnPlay").textContent = "▶ Play";
  }
  $("#btnPlay").onclick = () => (S.playing ? stop() : play());
  $("#btnNext").onclick = () => { stop(); setCycle(S.cycle + 1); };
  $("#btnPrev").onclick = () => { stop(); setCycle(S.cycle - 1); };
  $("#btnFirst").onclick = () => { stop(); setCycle(0); };
  $("#btnLast").onclick = () => { stop(); setCycle(maxCycle()); };
  $("#cycleSlider").addEventListener("input", (e) => { stop(); setCycle(+e.target.value); });
  ["#optArrows", "#optReveal"].forEach((id) => $(id).addEventListener("change", () => setCycle(S.cycle, true)));
  $("#optDepColors").addEventListener("change", () => renderMode(false));
  document.addEventListener("keydown", (e) => {
    if (e.target.closest("textarea, input, select")) return;
    if (["ArrowRight", "ArrowLeft", "Home", "End"].includes(e.key)) e.preventDefault();
    if (e.key === "ArrowRight") { stop(); setCycle(S.cycle + 1); }
    else if (e.key === "ArrowLeft") { stop(); setCycle(S.cycle - 1); }
    else if (e.key === " ") { e.preventDefault(); S.playing ? stop() : play(); }
    else if (e.key === "Home") { stop(); setCycle(0); }
    else if (e.key === "End") { stop(); setCycle(maxCycle()); }
  });

  /* ---------------------------------------------------- registers / memory */
  function fmt(v) {
    if (S.regFmt === "hex") return "0x" + (v >>> 0).toString(16).toUpperCase().padStart(8, "0");
    if (S.regFmt === "bin") return (v >>> 0).toString(2).padStart(32, "0").replace(/(.{8})(?!$)/g, "$1 ");
    return String(v);
  }
  $$("#regFmt button").forEach((b) => b.addEventListener("click", () => {
    S.regFmt = b.dataset.f;
    $$("#regFmt button").forEach((x) => x.classList.toggle("active", x === b));
    renderRegisters();
    renderMemory();
  }));
  function renderRegisters() {
    const res = cur();
    const vals = !res ? new Array(32).fill(0) : S.cycle === 0 ? res.initialRegs : res.cycles[S.cycle - 1].regs;
    const rec = res && S.cycle > 0 ? res.cycles[S.cycle - 1] : null;
    const written = new Set(rec ? rec.events.filter((e) => e.type === "regwrite").map((e) => e.reg) : []);
    const read = new Set(rec ? rec.regReads.map((r) => r.reg) : []);
    let h = "";
    for (let r = 0; r < 32; r++) {
      const cls = [written.has(r) ? "written" : "", read.has(r) ? "read" : "", res && vals[r] !== res.initialRegs[r] ? "changed" : ""].join(" ");
      h += `<tr class="${cls}"><td class="n">${regName(r)}</td><td class="i">$${r}</td><td class="v">${fmt(vals[r])}</td></tr>`;
    }
    $("#regTable").innerHTML = h;
  }
  function renderMemory() {
    const res = cur();
    if (!res) { $("#memTable").innerHTML = '<tr><td class="hint">Run a simulation to view memory.</td></tr>'; return; }
    const mem = new Map(res.initialMemory.map(([a, v]) => [a, v]));
    const touched = new Set(res.initialMemory.map(([a]) => a));
    for (const w of res.memWrites) {
      touched.add(w.addr);
      if (w.cycle <= S.cycle) mem.set(w.addr, w.value);
    }
    for (const c of res.cycles) if (c.mem && c.mem.type) touched.add(c.mem.addr);
    const rec = S.cycle > 0 ? res.cycles[S.cycle - 1] : null;
    const all = $("#memShowAll").checked;
    const addrs = all ? Array.from({ length: res.memBytes / 4 }, (_, i) => i * 4) : [...touched].sort((a, b) => a - b);
    if (!addrs.length) { $("#memTable").innerHTML = '<tr><td class="hint">No memory words used. Tick “all words” to browse.</td></tr>'; return; }
    $("#memTable").innerHTML = addrs.map((a) => {
      const cls = rec && rec.mem && rec.mem.addr === a ? (rec.mem.type === "store" ? "stored" : "loaded") : "";
      return `<tr class="${cls}"><td class="n">0x${a.toString(16).padStart(4, "0")}</td><td class="i">${a}</td><td class="v">${fmt(mem.get(a) || 0)}</td></tr>`;
    }).join("");
  }
  $("#memShowAll").addEventListener("change", renderMemory);

  /* ----------------------------------------------------------------- tabs */
  $$(".tab").forEach((t) => t.addEventListener("click", () => {
    S.tab = t.dataset.tab;
    $$(".tab").forEach((x) => x.classList.toggle("active", x === t));
    $$(".tabpanel").forEach((p) => p.classList.toggle("active", p.id === "tab-" + S.tab));
    renderTab(S.tab);
    setCycle(S.cycle, true);
  }));
  function renderTab(tab) {
    if (tab === "ref") return renderReference();
    if (tab === "quiz") return Quiz.render($("#quizMount"), {
      getOpts: () => ({ splitRegisterFile: $("#optSplit").checked, memBytes: +$("#optMem").value, maxCycles: 2000, clockPeriodNs: +$("#optClock").value || 1 }),
      loadIntoEditor: (src, regs, mem, mode) => {
        code.value = src; setInitRegs(regs); setInitMem(mem); errorLines = new Set(); refreshEditor();
        S.mode = String(mode);
        $$(".tab").forEach((t) => t.classList.toggle("active", t.dataset.tab === "pipeline"));
        $$(".tabpanel").forEach((p) => p.classList.toggle("active", p.id === "tab-pipeline"));
        S.tab = "pipeline";
        setMode(mode, true);
        run();
      },
    });
    const res = cur();
    const mounts = { deps: "#depsMount", forwarding: "#fwdMount", reorder: "#reorderMount", compare: "#compareMount", control: "#controlMount", log: "#logMount", datapath: "#datapathMount" };
    if (!res) {
      if (mounts[tab] && tab !== "datapath") $(mounts[tab]).innerHTML = '<div class="empty-state">Run a simulation to populate this view.</div>';
      if (tab === "datapath") Datapath.update($("#datapathMount"), null, 0);
      return;
    }
    if (tab === "deps") renderDeps(res);
    if (tab === "forwarding") renderForwarding(res);
    if (tab === "reorder") renderReorder();
    if (tab === "compare") renderCompare();
    if (tab === "control") renderControl(res);
    if (tab === "log") renderLog(res);
  }

  const instrLabel = (res, idx) => `<span class="mono"><b style="color:var(--accent)">${I(idx)}</b> ${esc(res.program[idx].text)}</span>`;

  /* ------------------------------------------------------- dependencies */
  function renderDeps(res) {
    const deps = res.dependencies;
    const raw = deps.filter((d) => d.type === "RAW");
    const hazards = raw.filter((d) => d.pipelineHazard);
    const lu = raw.filter((d) => d.stallsForwarding > 0);
    const observed = {};
    for (const s of res.stallEvents) {
      const k = s.producerIdx + ":" + s.consumerIdx + ":" + s.reg;
      observed[k] = (observed[k] || 0) + 1;
    }
    const filt = S.depFilter || { RAW: true, WAR: true, WAW: true };
    S.depFilter = filt;
    let h = `<div class="summary-cards">
      <div class="scard"><div class="v">${raw.length}</div><div class="k">RAW dependencies</div></div>
      <div class="scard"><div class="v" style="color:var(--bad)">${hazards.length}</div><div class="k">RAW pipeline hazards (no fwd)</div></div>
      <div class="scard"><div class="v" style="color:var(--warn)">${lu.length}</div><div class="k">Load-use (stall even with fwd)</div></div>
      <div class="scard"><div class="v">${deps.filter((d) => d.type === "WAR").length}</div><div class="k">WAR (name) dependencies</div></div>
      <div class="scard"><div class="v">${deps.filter((d) => d.type === "WAW").length}</div><div class="k">WAW (output) dependencies</div></div>
      <div class="scard"><div class="v">${res.stats.stalls}</div><div class="k">Stall cycles observed (${MODE_NAMES[S.mode]})</div></div>
    </div>
    <div class="note"><b>Dependency vs hazard.</b> A <i>dependency</i> is a property of the program (two instructions use the same register).
    It becomes a <i>hazard</i> only if the pipeline timing could make the consumer use a wrong value. In this in-order five-stage pipeline
    only <b>RAW</b> dependencies at distance ≤ ${res.config.splitRegisterFile ? 2 : 3} are hazards: operands are read in RR (stage 2) but results are written in WR (stage 5).
    <b>WAR</b> and <b>WAW</b> can never cause wrong results here because reads always precede later writes and writes happen in program order —
    they matter only when <i>reordering</i> instructions.</div>
    <div class="diagram-tools">${["RAW", "WAR", "WAW"].map((t) => `<label><input type="checkbox" class="depf" value="${t}" ${filt[t] ? "checked" : ""}> ${t}</label>`).join("")}
    <span class="hint">Analysed on the ${res.reorder && res.reorder.changed ? "reordered" : "executed"} program in straight-line order. Colours match the pipeline diagram.</span></div>
    <div class="scroll"><table class="grid"><thead><tr><th>Type</th><th>Producer (first)</th><th>Consumer (second)</th><th>Register</th><th>Dist.</th>
    <th>Hazard?</th><th>Stalls no fwd</th><th>Stalls with fwd</th><th>Stages / path without forwarding</th><th>With forwarding</th><th>Observed</th></tr></thead><tbody>`;
    for (const d of deps) {
      if (!filt[d.type]) continue;
      const obs = d.type === "RAW" ? observed[d.first + ":" + d.second + ":" + d.reg] || 0 : 0;
      h += `<tr title="${esc(d.explanation)}"><td><span class="badge ${d.type.toLowerCase()}">${d.type}</span></td>
        <td>${instrLabel(res, d.first)}</td><td>${instrLabel(res, d.second)}</td><td class="mono">${d.regName}</td><td class="mono">${d.distance}</td>
        <td>${d.type === "RAW" ? (d.pipelineHazard ? '<span class="badge bad">yes</span>' : '<span class="badge">no</span>') : '<span class="badge">no</span>'}</td>
        <td class="mono">${d.type === "RAW" ? d.stallsNoForwarding : "—"}</td>
        <td class="mono">${d.type === "RAW" ? d.stallsForwarding + (d.stallsForwarding ? " (load-use)" : "") : "—"}</td>
        <td>${esc(d.stagesNoForwarding)}</td><td>${d.type === "RAW" ? esc(d.stagesForwarding) : "not applicable"}</td>
        <td class="mono">${d.type === "RAW" ? (obs ? `<span style="color:var(--bad)">${obs} stall${obs > 1 ? "s" : ""}</span>` : "0") : "—"}</td></tr>`;
    }
    h += `</tbody></table></div><p class="hint">“Stalls” columns are isolated estimates (only that pair in flight). “Observed” is what the cycle-accurate simulation actually produced in the selected mode — overlapping hazards can share stall cycles. Hover a row for its explanation.</p>`;
    $("#depsMount").innerHTML = h;
    $$("#depsMount .depf").forEach((c) => c.addEventListener("change", () => { filt[c.value] = c.checked; renderDeps(res); }));
  }

  /* --------------------------------------------------------- forwarding */
  function renderForwarding(res) {
    let shown = res, note = "";
    if (!res.config.forwarding) {
      const alt = S.mode === "3" ? "4" : "2";
      shown = S.data.modes[alt];
      note = `<div class="note assume">Forwarding is <b>OFF</b> in ${MODE_NAMES[S.mode]}: every RAW hazard is resolved by stalling until the producer's WR.
      Below are the forwarding events of <b>Mode ${alt} (${MODE_NAMES[alt]})</b> for the same program, for comparison.</div>`;
    }
    const ev = shown.forwardEvents;
    const by = (p) => ev.filter((e) => e.path === p).length;
    let h = note + `<div class="note lecture"><b>Lecture:</b> “as soon as the ALU creates the sum for the add, we can supply it as an input for the subtract.
    Adding extra hardware to retrieve the missing item early from the internal resources is called forwarding or bypassing.” A forwarding path is
    valid only if the destination stage is later in time than the source stage — so a loaded value (available after MA) cannot reach the EX stage of
    the very next instruction: one stall remains (load-use).</div>
    <div class="summary-cards">
      <div class="scard"><div class="v" style="color:var(--fwd)">${ev.length}</div><div class="k">forwarding operations</div></div>
      <div class="scard"><div class="v">${by("EX/MA → EX")}</div><div class="k">EX/MA → EX <span class="hint">(EX/MEM)</span></div></div>
      <div class="scard"><div class="v">${by("MA/WR → EX")}</div><div class="k">MA/WR → EX <span class="hint">(MEM/WB)</span></div></div>
      <div class="scard"><div class="v">${by("WR → RR")}</div><div class="k">WR → RR register-file bypass</div></div>
      <div class="scard"><div class="v">${shown.stats.loadUseStalls}</div><div class="k">load-use stalls remaining</div></div>
    </div>
    <div class="note"><b>Reading the arrows:</b> an arrow starts where the value is <i>produced</i> — the end of <b>EX</b> for ALU
    instructions (add, sub, and, …) and the end of <b>MA</b> only for <b>lw</b> — and ends at the consumer's EX. The path name says which
    pipeline register carries the value at that moment: one instruction apart it is still in <b>EX/MA</b>; two apart the same ALU result has
    moved on to <b>MA/WR</b> (the textbook's MEM/WB). That is <i>not</i> a memory read: for add/sub the MA stage just passes the ALU result through.</div>
    <h3 class="sec">Forwarding unit logic</h3>
    <pre class="codelist" style="white-space:pre-wrap">if (EX/MA.RegWrite and EX/MA.Rd ≠ 0 and EX/MA.Rd = RR/EX.Rs and not EX/MA.isLoad)  ForwardA = 10   # newest value has priority
else if (MA/WR.RegWrite and MA/WR.Rd ≠ 0 and MA/WR.Rd = RR/EX.Rs)                ForwardA = 01
else                                                                            ForwardA = 00   # value read in RR
(same for ForwardB with Rt — also used for SW store data and BEQ/BNE operands)
Hazard detection (load-use):  if RR/EX.isLoad and RR/EX.Rt ∈ {IF/RR.Rs, IF/RR.Rt}  →  stall 1 cycle (PCWrite = 0, IF/RR.Write = 0, bubble into RR/EX)</pre>
    <h3 class="sec">Forwarding events</h3>`;
    if (!ev.length) h += '<p class="hint">No forwarding was needed: no RAW dependency is close enough to require it.</p>';
    else {
      h += `<div class="scroll"><table class="grid"><thead><tr><th>Cycle</th><th>Path</th><th>Register</th><th>Value</th><th>Producer</th><th>Consumer</th><th>Operand / signal</th></tr></thead><tbody>`;
      for (const e of ev) {
        h += `<tr data-c="${e.cycle}" style="cursor:pointer"><td class="mono">C${e.cycle}</td><td class="mono" style="color:var(--fwd)">${e.path}</td><td class="mono">${e.regName}</td><td class="mono">${e.value}</td>
        <td>${instrLabel(shown, e.producerIdx)}</td><td>${instrLabel(shown, e.consumerIdx)}</td><td class="mono">${e.operand === "rs" ? "ForwardA" : "ForwardB"} = ${e.signal}</td></tr>`;
      }
      h += "</tbody></table></div><p class='hint'>Click a row to jump to that cycle (switch to the forwarding mode to see the arrows).</p>";
    }
    $("#fwdMount").innerHTML = h;
    $$("#fwdMount tr[data-c]").forEach((tr) => tr.addEventListener("click", () => { stop(); setCycle(+tr.dataset.c); }));
  }

  /* ---------------------------------------------------------- reordering */
  function renderReorder() {
    const which = S.reorderView || (S.mode === "3" ? "3" : "4");
    S.reorderView = which;
    const res = S.data.modes[which];
    const r = res.reorder;
    let h = `<div class="subtabs"><button class="btn small ${which === "3" ? "primary" : ""}" data-rv="3">A · Reordering WITHOUT forwarding (Mode 3)</button>
      <button class="btn small ${which === "4" ? "primary" : ""}" data-rv="4">B · Reordering WITH forwarding (Mode 4)</button></div>`;
    h += `<div class="summary-cards">
      <div class="scard"><div class="v">${r.originalCycles} → ${res.stats.cycles}</div><div class="k">cycles (original → reordered)</div></div>
      <div class="scard"><div class="v" style="color:var(--ok)">${r.cyclesSaved}</div><div class="k">cycles saved</div></div>
      <div class="scard"><div class="v">${r.originalStalls} → ${res.stats.stalls}</div><div class="k">stall cycles</div></div>
      <div class="scard"><div class="v">${r.stateVerified ? '<span style="color:var(--ok)">✔</span>' : '<span style="color:var(--bad)">✖</span>'}</div><div class="k">final registers &amp; memory identical to original order</div></div>
    </div>`;
    for (const n of r.notes) h += `<div class="note">${esc(n)}</div>`;
    const moved = new Set(r.moves.map((m) => m.origIndex));
    const list = (prog, isNew) => prog.map((p, i) => {
      const orig = isNew ? r.order[i] : i;
      const labels = p.labels.map((l) => `<div class="ln"><span class="n"></span><span class="lab">${esc(l)}:</span></div>`).join("");
      return labels + `<div class="ln ${isNew && moved.has(orig) ? "moved" : ""}"><span class="n">${i + 1}</span><span>${esc(p.text)}</span>${isNew && orig !== i ? `<span class="hint">(I${orig + 1})</span>` : ""}</div>`;
    }).join("");
    h += `<div class="two"><div><h3 class="sec">Original sequence</h3><div class="codelist">${list(r.originalProgram, false)}</div></div>
      <div><h3 class="sec">Reordered sequence ${r.changed ? "" : "(unchanged)"}</h3><div class="codelist">${list(res.program, true)}</div></div></div>`;
    h += `<h3 class="sec">Moved instructions</h3>`;
    h += r.moves.length ? "<ul>" + r.moves.map((m) => `<li style="margin:6px 0">${esc(m.reason)}</li>`).join("") + "</ul>" : '<p class="hint">No instruction was moved.</p>';
    h += `<h3 class="sec">Hazards eliminated</h3>`;
    h += r.eliminated.length ? tableHaz(r.eliminated, r.originalProgram, true) : '<p class="hint">None.</p>';
    h += `<h3 class="sec">Remaining hazards (still stalling)</h3>`;
    h += r.remaining.length ? tableHaz(r.remaining, r.originalProgram, false) : '<p class="hint" style="color:var(--ok)">None — the reordered code runs without data stalls in this mode.</p>';
    h += `<div class="note lecture"><b>Lecture (slides 16-21):</b> both add instructions depend on the immediately preceding lw. Moving the third lw up to become the third
      instruction eliminates both hazards; with forwarding the reordered sequence completes in two fewer cycles (13 → 11). Load <b>Example 4</b> to reproduce it.
      For Mode 3 the scheduler optimises for the no-forwarding timing, so it may choose a different (better) order than the slide; load
      <b>“Lecture · reordered code”</b> and run Mode 1 to reproduce slide 19 exactly (19 cycles).</div>`;
    h += `<details class="fold"><summary>Dependency graph used by the scheduler (${r.edges.length} edges, ${r.blocks.length} basic block${r.blocks.length > 1 ? "s" : ""})</summary>
      <p class="hint">Edges i → j mean j must stay after i. RAW/WAR/WAW = register dependencies, MEM = possible memory alias (store involved, addresses not provably different), CTRL = branch/jump stays at the end of its basic block.</p>
      <div class="codelist">${r.edges.map(([a, b, k]) => `<div class="ln"><span>I${a + 1} → I${b + 1}</span><span class="hint" style="margin-left:auto">${k}</span></div>`).join("") || "no edges"}</div></details>`;
    $("#reorderMount").innerHTML = h;
    $$("#reorderMount [data-rv]").forEach((b) => b.addEventListener("click", () => { S.reorderView = b.dataset.rv; renderReorder(); }));
  }
  function tableHaz(rows, prog, elim) {
    return `<table class="grid"><thead><tr><th>Producer</th><th>Consumer</th><th>Register</th><th>${elim ? "Stalls before → after" : "Stall cycles"}</th></tr></thead><tbody>` +
      rows.map((x) => `<tr><td class="mono">I${x.producerIdx + 1} ${esc(prog[x.producerIdx].text)}</td><td class="mono">I${x.consumerIdx + 1} ${esc(prog[x.consumerIdx].text)}</td>
      <td class="mono">${x.regName}</td><td class="mono">${elim ? `${x.before} → ${x.after}` : x.stalls}</td></tr>`).join("") + "</tbody></table>";
  }

  /* -------------------------------------------------------------- compare */
  function renderCompare() {
    const d = S.data;
    const best = Math.min(...d.comparison.map((c) => c.cycles));
    let h = `<div class="note ${d.statesConsistent ? "lecture" : "assume"}">${d.statesConsistent ? "✔ All four modes produce <b>identical final registers and memory</b> — hazard handling changes timing, never results." : "⚠ Final states differ between modes (check for runtime errors or the cycle limit)."}</div>
    <div class="scroll"><table class="grid"><thead><tr><th>Mode</th><th>Cycles</th><th>Instructions</th><th>Stalls</th><th>Forwards</th><th>Flushed</th><th>CPI</th><th>Efficiency</th><th>Time (${d.clockPeriodNs} ns clock)</th><th>Speedup vs M1</th><th>vs non-pipelined</th></tr></thead><tbody>`;
    for (const c of d.comparison) {
      h += `<tr class="${c.cycles === best ? "best" : ""}" style="${c.mode === S.mode ? "outline:1px solid var(--accent)" : ""}"><td><b>M${c.mode}</b> ${c.name}</td><td class="mono">${c.cycles}</td><td class="mono">${c.instructions}</td><td class="mono">${c.stalls}</td>
        <td class="mono">${c.forwards}</td><td class="mono">${c.flushes}</td><td class="mono">${c.cpi.toFixed(3)}</td><td class="mono">${c.efficiency.toFixed(1)}%</td>
        <td class="mono">${c.timeNs} ns</td><td class="mono">${c.speedup.toFixed(3)}×</td><td class="mono">${c.speedupVsUnpipelined.toFixed(2)}×</td></tr>`;
    }
    h += `</tbody></table></div>
    <details class="fold"><summary>How the metrics are calculated</summary><div class="formula">
      N = committed instructions (flushed wrong-path instructions excluded) · C = total clock cycles until the last WR<br>
      Ideal cycles = N + 4 (pipeline fill, then one instruction per cycle)<br>
      CPI = C / N<br>
      Pipeline efficiency = (N + 4) / C × 100%<br>
      Execution time = C × clock period<br>
      Speedup vs Mode 1 = C<sub>Mode 1</sub> / C<sub>mode</sub><br>
      Speedup vs non-pipelined (5 cycles per instruction, same clock) = 5N / C<br>
      Stalls = cycles in which the hazard detection unit held an instruction in RR · Forwards = operand values delivered by a bypass path</div></details>
    <div class="charts" id="chartsMount"></div>
    <h3 class="sec">Timing diagrams side by side</h3><div class="mini-grid">`;
    for (const m of ["1", "2", "3", "4"]) {
      const r = d.modes[m];
      h += `<div class="mini"><h4><span>Mode ${m} · ${MODE_NAMES[m]}</span><span class="mono">${r.stats.cycles} cycles</span></h4>${Pipeline.mini(r)}</div>`;
    }
    h += "</div>";
    $("#compareMount").innerHTML = h;
    Charts.render($("#chartsMount"), d.comparison);
  }

  /* -------------------------------------------------------------- control */
  function renderControl(res) {
    const ctrl = res.program.filter((p) => p.isControl);
    const branchEv = [];
    res.cycles.forEach((c) => c.events.forEach((e) => { if (["branch", "jump", "flush"].includes(e.type)) branchEv.push([c.cycle, e]); }));
    let h = `<div class="summary-cards">
      <div class="scard"><div class="v">${ctrl.length}</div><div class="k">control instructions</div></div>
      <div class="scard"><div class="v">${res.stats.branchesTaken}</div><div class="k">branches taken</div></div>
      <div class="scard"><div class="v">${res.stats.jumps}</div><div class="k">jumps executed</div></div>
      <div class="scard"><div class="v" style="color:#c9a8ff">${res.stats.flushes}</div><div class="k">instructions flushed</div></div>
    </div>
    <div class="note assume"><b>Branch resolution policy (standard MIPS assumption — the lecture slides do not cover control hazards):</b><br>
      • <b>Predict not taken:</b> the pipeline keeps fetching PC+4 after a branch.<br>
      • <b>BEQ/BNE are resolved in EX</b> (the ALU compares the operands, using forwarding when enabled). If taken, the two younger instructions in
        <b>RR</b> and <b>IF</b> are flushed (turned into bubbles) and PC ← target: a 2-cycle penalty. If not taken there is no penalty.<br>
      • <b>J is resolved in RR</b> (decode): the one instruction fetched behind it is flushed: a 1-cycle penalty.<br>
      • Flushed (wrong-path) instructions never reach MA or WR, so they can never change memory or registers.<br>
      • No branch delay slot and no dynamic branch predictor are modelled.</div>`;
    if (!ctrl.length) h += '<p class="hint">This program has no branches or jumps. Try the “Branch Instructions”, “Loop” or “Jump” examples.</p>';
    else {
      h += `<h3 class="sec">Control-flow events</h3><table class="grid"><thead><tr><th>Cycle</th><th>Event</th></tr></thead><tbody>` +
        branchEv.map(([c, e]) => `<tr data-c="${c}" style="cursor:pointer"><td class="mono">C${c}</td><td class="ev-${e.type}">${esc(e.msg)}</td></tr>`).join("") + "</tbody></table>";
    }
    $("#controlMount").innerHTML = h;
    $$("#controlMount tr[data-c]").forEach((tr) => tr.addEventListener("click", () => { stop(); setCycle(+tr.dataset.c); }));
  }

  /* ------------------------------------------------------------------ log */
  function renderLog(res) {
    const on = new Set($$(".logf").filter((c) => c.checked).map((c) => c.value));
    const cat = (t) => (t === "memread" || t === "memwrite" ? "mem" : ["branch", "jump", "flush"].includes(t) ? "control" : t);
    let h = "";
    for (const c of res.cycles) {
      const evs = c.events.filter((e) => on.has(cat(e.type)));
      let body = evs.map((e) => `<div class="ev-${e.type}">• ${esc(e.msg)}</div>`).join("");
      if (on.has("stages")) body += Pipeline.STAGES.map((s) => `<div class="stg">${s}: ${c.stages[s].dyn != null ? "I" + (c.stages[s].idx + 1) + " — " : ""}${esc(c.stages[s].desc)}</div>`).join("");
      if (!body) body = '<div class="stg">no hazards or state changes</div>';
      h += `<div class="cyc ${c.cycle === S.cycle ? "cur" : ""}" data-c="${c.cycle}"><span class="h">Cycle ${c.cycle}</span> <span class="stg">PC 0x${c.pc.toString(16).padStart(4, "0")}</span>${body}</div>`;
    }
    if (res.runtimeError) h += `<div class="cyc"><span class="h" style="color:var(--bad)">Stopped:</span> ${esc(res.runtimeError)}</div>`;
    $("#logMount").innerHTML = h;
  }
  $$(".logf").forEach((c) => c.addEventListener("change", () => cur() && renderLog(cur())));
  $("#logMount").addEventListener("click", (e) => {
    const el = e.target.closest(".cyc[data-c]");
    if (el) { stop(); setCycle(+el.dataset.c); }
  });

  /* ------------------------------------------------------------ reference */
  function renderReference() {
    let h = `<table class="grid"><thead><tr><th>Instruction</th><th>Syntax</th><th>Operation</th><th>Format</th><th>Class</th></tr></thead><tbody>` +
      MIPS_ISA.map((r) => `<tr><td><b>${r[0]}</b></td><td class="mono">${esc(r[1])}</td><td class="mono">${esc(r[2])}</td><td>${r[3]}</td><td>${r[4]}</td></tr>`).join("") +
      `</tbody></table>
      <h3 class="sec">Syntax rules</h3>
      <ul class="hint">
        <li>Registers: <span class="mono">$zero $at $v0-$v1 $a0-$a3 $t0-$t9 $s0-$s7 $k0-$k1 $gp $sp $fp $ra</span> or numbers <span class="mono">$0-$31</span>. <span class="mono">$zero</span> is always 0.</li>
        <li>Immediates: decimal (<span class="mono">-12</span>) or hexadecimal (<span class="mono">0x1F</span>). ADDI/SLTI: −32768…32767 (sign-extended); ANDI/ORI/XORI: 0…65535 (zero-extended); shift amount 0…31.</li>
        <li>Comments start with <span class="mono">#</span> (or <span class="mono">;</span>). Labels: <span class="mono">name:</span> on its own line or before an instruction. Commas are optional.</li>
        <li>Memory is byte-addressed, word accesses must be 4-byte aligned. Data memory starts at address 0.</li>
      </ul>
      <h3 class="sec">Architectural assumptions &amp; simplifications</h3>
      <ul class="hint">
        <li><b>Lecture model:</b> without forwarding, an instruction reads its operands in RR only <i>after</i> the producer's WR cycle (no split-cycle register file) → 3 stalls for adjacent RAW. Enable “split-cycle register file” for the textbook variant (2 stalls).</li>
        <li>With forwarding: EX/MA → EX and MA/WR → EX paths, plus a WR → RR register-file bypass (needed at distance 3 when the register file is not split-cycle). Load-use costs exactly 1 stall.</li>
        <li>During a stall the IF/RR register and PC are held and the next instruction is <i>not</i> fetched (as drawn in the lecture: “–” before its IF).</li>
        <li>Branches: predict-not-taken, resolved in EX (2-cycle penalty); J resolved in RR (1-cycle penalty). No delay slots.</li>
        <li>Arithmetic wraps modulo 2³² (no overflow exceptions); MUL keeps the low 32 bits in rd (MIPS32 <span class="mono">mul</span>). No HI/LO registers, no syscalls, no exceptions other than reporting invalid memory accesses.</li>
        <li>Instruction memory is separate from data memory (Harvard), PC starts at 0x0000 and advances by 4.</li>
      </ul>`;
    $("#refMount").innerHTML = h;
  }

  /* ---------------------------------------------------------------- misc */
  function resetAll() {
    stop();
    S.data = null;
    S.cycle = 0;
    setMode("1");
    $("#pipelineMount").innerHTML = '<div class="empty-state">Run a simulation to generate the pipeline timing diagram from real simulation events.</div>';
    $("#inspector").innerHTML = "";
    $("#cycleExplain").innerHTML = "";
    $("#cellDetail").classList.remove("show");
    $$("[data-stat]").forEach((e) => (e.textContent = "—"));
    $("#perfMode").textContent = "run a program";
    $("#perfMount").innerHTML = '<span class="hint">Run a simulation to compute the speedup and throughput of the selected mode.</span>';
    $("#cycleSlider").max = 0;
    $("#cycleReadout").textContent = "Cycle 0 / 0";
    loadExample(S.exampleId);
    setStatus("not run");
    renderRegisters();
    renderMemory();
    renderTab(S.tab);
    toast("Simulator reset.");
  }

  async function health() {
    const el = $("#health");
    try {
      const r = await fetch("/api/health");
      const d = await r.json();
      el.innerHTML = `<span class="dot ${d.engine ? "ok" : "bad"}"></span>${d.engine ? "C++ engine ready" : "engine missing"}`;
    } catch {
      el.innerHTML = '<span class="dot bad"></span>server offline';
    }
  }

  /* ----------------------------------------------------------------- boot */
  $("#exampleSelect").innerHTML = [...new Set(MIPS_EXAMPLES.map((e) => e.group))].map((g) =>
    `<optgroup label="${esc(g)}">` + MIPS_EXAMPLES.filter((e) => e.group === g).map((e) => `<option value="${e.id}">${esc(e.name)}</option>`).join("") + "</optgroup>").join("");
  $("#btnLoadExample").onclick = () => loadExample($("#exampleSelect").value);

  /* export */
  const exportBase = () => `mips_mode${S.mode}_${(S.exampleId && code.value === (MIPS_EXAMPLES.find((e) => e.id === S.exampleId) || {}).code) ? S.exampleId : "custom"}`;
  function needRun() { if (!cur()) { toast("Run a simulation first.", true); return true; } return false; }
  $("#btnExportPng").onclick = () => {
    if (needRun()) return;
    const res = cur(), c = S.data.comparison.find((x) => String(x.mode) === S.mode);
    Exporter.png(res, {
      title: `MIPS Pipeline — Mode ${S.mode}: ${MODE_NAMES[S.mode]}`,
      subtitle: `${c.instructions} instructions · ${c.cycles} cycles · ${c.stalls} stalls · ${c.forwards} forwards · CPI ${c.cpi.toFixed(2)} · speedup vs non-pipelined ${c.speedupVsUnpipelined.toFixed(2)}×`,
      arrows: $("#optArrows").checked,
    }, exportBase() + ".png");
    toast("Diagram saved as PNG.");
  };
  $("#btnExportCsv").onclick = () => { if (needRun()) return; Exporter.csvTimeline(cur(), exportBase() + "_timeline.csv"); toast("Timeline saved as CSV."); };
  $("#btnExportCmp").onclick = () => { if (needRun()) return; Exporter.csvCompare(S.data, exportBase().replace(/_mode\d/, "") + "_comparison.csv"); toast("Comparison saved as CSV."); };

  /* theme */
  function applyTheme(light) {
    document.body.classList.toggle("light", light);
    $("#btnTheme").textContent = light ? "☾ Dark" : "☀ Light";
    try { localStorage.setItem("mips-theme", light ? "light" : "dark"); } catch { /* private mode */ }
    if (S.data) renderMode(false);
  }
  $("#btnTheme").onclick = () => applyTheme(!document.body.classList.contains("light"));
  try { if (localStorage.getItem("mips-theme") === "light") applyTheme(true); } catch { /* ignore */ }
  $("#exampleSelect").addEventListener("change", () => loadExample($("#exampleSelect").value));
  $("#btnClear").onclick = () => { code.value = ""; errorLines = new Set(); refreshEditor(); showDiagnostics([], [], "Editor cleared."); code.focus(); };
  $("#btnValidate").onclick = validate;
  $("#btnRun").onclick = run;
  $("#btnResetAll").onclick = resetAll;
  $("#btnZeroInit").onclick = () => { setInitRegs({}); setInitMem({}); markDirty(); };
  $("#btnAddMem").onclick = () => { $("#initMem").appendChild(memRow("", "")); };

  buildInitEditors();
  loadExample("ex4");
  renderRegisters();
  renderMemory();
  renderTab("pipeline");
  health().then(run);
})();