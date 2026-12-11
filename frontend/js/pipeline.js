/* Pipeline timing diagram, forwarding arrows, cycle inspector.
   Everything is generated from the engine's simulation events. */
(function () {
  "use strict";
  const STAGES = ["IF", "RR", "EX", "MA", "WR"];
  const STAGE_INFO = {
    IF: "Instruction Fetch", RR: "Register Read / Decode", EX: "Execute (ALU)", MA: "Memory Access", WR: "Write Result",
  };
  const PALETTE = ["#ff5c7a", "#6fc6ff", "#5fe3a1", "#ffcf5c", "#c9a8ff", "#f7c948", "#fb7185", "#a3e635", "#f472b6", "#38bdf8"];

  const esc = (s) => String(s ?? "").replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));

  let view = null; // current render state

  function totalCycles(res) {
    let n = res.stats.cycles;
    for (const r of res.timeline) for (const k of Object.keys(r.cells)) n = Math.max(n, +k);
    return n;
  }

  /* Colour RAW pairs that are real pipeline hazards: producer dest + consumer source share a colour. */
  function dependencyColors(res) {
    const prog = res.program;
    const colors = prog.map(() => ({ dest: null, src: {} }));
    let k = 0;
    const key = {};
    for (const d of res.dependencies) {
      if (d.type !== "RAW" || !d.pipelineHazard) continue;
      const id = d.first + ":" + d.reg;
      if (!(id in key)) key[id] = PALETTE[k++ % PALETTE.length];
      colors[d.first].dest = key[id];
      colors[d.second].src[d.regName] = key[id];
    }
    return colors;
  }

  function coloredText(text, instr, col) {
    if (!col) return esc(text);
    let first = true;
    const hasDest = instr && instr.dest != null;
    return esc(text).replace(/\$[a-z0-9]+/gi, (tok) => {
      let c = null;
      if (first && hasDest) c = col.dest;
      else c = col.src[tok] || null;
      first = false;
      return c ? `<span class="dep-reg" style="background:${c}33;color:${c};box-shadow:0 0 0 1px ${c}88">${tok}</span>` : tok;
    });
  }

  function render(mount, res, opts) {
    const n = totalCycles(res);
    const colors = opts.depColors ? dependencyColors(res) : null;
    const rows = res.timeline;
    const reordered = res.reorder && res.reorder.changed;
    let html = '<div class="diagram-scroll" id="diagScroll"><div style="position:relative;display:inline-block;min-width:100%">';
    html += '<table class="pipe"><thead><tr><th class="instr">Instruction</th>';
    for (let c = 1; c <= n; c++) html += `<th data-c="${c}">C${c}</th>`;
    html += "</tr></thead><tbody>";
    rows.forEach((r, ri) => {
      const instr = res.program[r.idx];
      const orig = reordered ? res.toOriginal[r.idx] : r.idx;
      const tag = reordered && orig !== r.idx ? ` <span class="hint" title="original position">(was I${orig + 1})</span>` : "";
      html += `<tr data-row="${ri}" class="${r.flushed ? "flushed" : ""}"><td class="instr" title="${esc(r.text)} — PC 0x${r.pc.toString(16).padStart(4, "0")}">` +
        `<span class="iid">I${r.idx + 1}</span>${coloredText(r.text, instr, colors && colors[r.idx])}${tag}</td>`;
      // "fetch delayed" markers (lecture shows '-' before IF while the previous instruction stalls)
      const prev = ri > 0 ? rows[ri - 1] : null;
      const ifC = +Object.keys(r.cells).find((k) => r.cells[k] === "IF");
      for (let c = 1; c <= n; c++) {
        let st = r.cells[c];
        if (!st && prev && c < ifC && prev.cells[c] === "STALL") st = "WAIT";
        if (st) {
          const label = st === "WAIT" ? "–" : st;
          html += `<td data-c="${c}"><div class="cell ${st}" data-dyn="${r.id}" data-c="${c}" data-st="${st}">${label}</div></td>`;
        } else html += `<td data-c="${c}"></td>`;
      }
      html += "</tr>";
    });
    html += '</tbody></table><svg class="arrows" id="arrowSvg"><defs><marker id="ah" markerWidth="8" markerHeight="8" refX="6" refY="4" orient="auto"><path d="M0,0 L8,4 L0,8 z" fill="#3fd6e0"/></marker></defs></svg></div></div>';
    mount.innerHTML = html;

    const scroll = mount.querySelector("#diagScroll");
    const cellMap = {};
    mount.querySelectorAll(".cell").forEach((el) => { cellMap[el.dataset.dyn + ":" + el.dataset.c] = el; });
    view = { mount, res, n, cellMap, scroll, opts, selected: null, lastCycle: -1 };

    mount.querySelector("thead").addEventListener("click", (e) => {
      const th = e.target.closest("th[data-c]");
      if (th) opts.onSelectCycle(+th.dataset.c);
    });
    mount.querySelector("tbody").addEventListener("click", (e) => {
      const cell = e.target.closest(".cell");
      if (!cell) return;
      if (view.selected) view.selected.classList.remove("sel");
      cell.classList.add("sel");
      view.selected = cell;
      opts.onCellClick(+cell.dataset.dyn, +cell.dataset.c, cell.dataset.st);
    });
    mount.querySelector("tbody").addEventListener("mouseover", (e) => {
      const tr = e.target.closest("tr");
      mount.querySelectorAll("tr.hl").forEach((x) => x.classList.remove("hl"));
      if (tr) tr.classList.add("hl");
    });
  }

  function update(cycle) {
    if (!view) return;
    const { mount, opts } = view;
    mount.querySelectorAll(".cur, .colcur").forEach((el) => el.classList.remove("cur", "colcur"));
    mount.querySelectorAll(`[data-c="${cycle}"]`).forEach((el) => {
      if (el.tagName === "TH") el.classList.add("cur");
      else if (el.tagName === "TD") el.classList.add("colcur");
    });
    const stepping = Math.abs(cycle - view.lastCycle) === 1;
    for (const key in view.cellMap) {
      const el = view.cellMap[key];
      const c = +el.dataset.c;
      const fut = opts.reveal() && c > cycle;
      el.classList.toggle("future", fut);
      el.classList.remove("enter");
      if (stepping && c === cycle && !fut) { void el.offsetWidth; el.classList.add("enter"); }
    }
    view.lastCycle = cycle;
    drawArrows(cycle);
    // keep the selected column visible
    const th = mount.querySelector(`th[data-c="${cycle}"]`);
    if (th && view.scroll) {
      const s = view.scroll;
      const left = th.offsetLeft - 260;
      if (left < s.scrollLeft || th.offsetLeft + 60 > s.scrollLeft + s.clientWidth) s.scrollLeft = Math.max(0, left - 100);
    }
  }

  function drawArrows(cycle) {
    const svg = view.mount.querySelector("#arrowSvg");
    if (!svg) return;
    svg.querySelectorAll("g").forEach((g) => g.remove());
    const table = view.mount.querySelector("table.pipe");
    svg.setAttribute("width", table.offsetWidth);
    svg.setAttribute("height", table.offsetHeight);
    if (!view.opts.arrows()) return;
    const ns = "http://www.w3.org/2000/svg";
    const g = document.createElementNS(ns, "g");
    for (const f of view.res.forwardEvents) {
      if (view.opts.reveal() && f.cycle > cycle) continue;
      // Arrow starts where the value is PRODUCED (lecture convention): the end of
      // EX for ALU instructions, the end of MA for lw. The pipeline register that
      // carries it (EX/MA or MA/WR) is given in f.path.
      const prodRow = view.res.timeline[f.producerDyn];
      const srcStage = view.res.program[prodRow.idx].isLoad ? "MA" : "EX";
      const dstCycle = f.cycle;
      let srcCycle = +Object.keys(prodRow.cells).find((k) => prodRow.cells[k] === srcStage);
      const a = view.cellMap[f.producerDyn + ":" + srcCycle];
      const b = view.cellMap[f.consumerDyn + ":" + dstCycle];
      if (!a || !b) continue;
      const pa = pos(a), pb = pos(b);
      const p = document.createElementNS(ns, "path");
      let d, tx, ty;
      if (srcCycle === dstCycle) {
        // WR -> RR bypass inside one cycle: short vertical hop
        const x = pa.x + pa.w / 2, y1 = pa.y + pa.h, y2 = pb.y - 1;
        d = `M${x},${y1} L${x},${y2}`;
        tx = x + 5; ty = (y1 + y2) / 2 + 3;
      } else {
        const x1 = pa.x + pa.w, y1 = pa.y + pa.h / 2;
        const x2 = pb.x - 1, y2 = pb.y + pb.h / 2;
        const dx = Math.max(10, (x2 - x1) * 0.6);
        d = `M${x1},${y1} C${x1 + dx},${y1} ${x2 - dx},${y2} ${x2},${y2}`;
        tx = x1 + 3; ty = y1 - 5;
      }
      p.setAttribute("d", d);
      p.setAttribute("marker-end", "url(#ah)");
      if (f.cycle === cycle) p.style.strokeWidth = "3.4";
      else p.style.opacity = "0.75";
      g.appendChild(p);
      const t = document.createElementNS(ns, "text");
      t.setAttribute("x", tx);
      t.setAttribute("y", ty);
      t.textContent = f.regName;
      g.appendChild(t);
    }
    svg.appendChild(g);
  }

  function pos(el) {
    const td = el.parentElement;
    return { x: td.offsetLeft + el.offsetLeft, y: td.parentElement.offsetTop + el.offsetTop, w: el.offsetWidth, h: el.offsetHeight };
  }

  /* ------------------------------------------------------------ inspector */
  function stageCards(res, cycle) {
    if (cycle < 1) {
      return STAGES.map((s) => `<div class="stagecard empty" style="border-top-color:var(--${s})"><h4><span style="color:var(--${s})">${s}</span><span class="hint">${STAGE_INFO[s]}</span></h4><div class="who">empty</div><div class="what">Before cycle 1: the pipeline is empty and PC = 0x0000.</div></div>`).join("");
    }
    const rec = res.cycles[cycle - 1];
    return STAGES.map((s) => {
      const v = rec.stages[s];
      const who = v.dyn != null ? `I${v.idx + 1}: ${esc(v.text)}` : v.state === "bubble" ? "bubble (nop)" : v.state === "held" ? "— (fetch held)" : "empty";
      const tag = v.state === "stall" ? '<span class="badge bad">STALL</span>' : v.state === "flushed" ? '<span class="badge">FLUSHED</span>' : v.state === "bubble" ? '<span class="badge warn">BUBBLE</span>' : "";
      return `<div class="stagecard ${v.state}" style="border-top-color:var(--${s})"><h4><span style="color:var(--${s})">${s}</span>${tag}</h4>` +
        `<div class="who">${who}</div><div class="what">${esc(v.desc)}</div></div>`;
    }).join("");
  }

  function cycleExplanation(res, cycle) {
    if (cycle < 1) return `<h3>Cycle 0 — initial state</h3><p class="hint">Registers and memory hold their initial values. Press <b>Next</b> to fetch the first instruction.</p>`;
    const rec = res.cycles[cycle - 1];
    const items = rec.events.map((e) => `<li class="ev-${e.type}">${esc(e.msg)}</li>`);
    const fw = rec.forwardA !== "00" || rec.forwardB !== "00" ? ` · ForwardA=${rec.forwardA}, ForwardB=${rec.forwardB}` : "";
    let summary = `PC at start of cycle: 0x${rec.pc.toString(16).padStart(4, "0")} → next PC 0x${rec.nextPc.toString(16).padStart(4, "0")}${fw}`;
    if (rec.stall) summary += " · <span class='ev-stall'>Hazard detection unit: PCWrite=0, IF/RR.Write=0, bubble → RR/EX</span>";
    if (rec.regReads.length) summary += "<br>Register reads in RR: " + rec.regReads.map((r) => `${regName(r.reg)}=${r.value}`).join(", ");
    if (rec.alu && rec.alu.desc) summary += `<br>ALU (EX): ${esc(rec.alu.desc)}`;
    if (rec.mem && rec.mem.type) summary += `<br>Memory (MA): ${rec.mem.type === "load" ? "read" : "write"} Mem[${rec.mem.addr}] ${rec.mem.type === "load" ? "=" : "←"} ${rec.mem.value}`;
    return `<h3>Cycle ${cycle} — what happens</h3><div class="hint" style="margin-bottom:6px">${summary}</div>` +
      (items.length ? `<ul>${items.join("")}</ul>` : '<p class="hint">No hazards, forwarding or state changes in this cycle.</p>');
  }

  function cellDetail(res, dyn, cycle, st) {
    const row = res.timeline[dyn];
    const instr = res.program[row.idx];
    let html = `<h3>I${row.idx + 1}: <span class="mono">${esc(row.text)}</span> — cycle ${cycle}: <span style="color:var(--${STAGES.includes(st) ? st : "accent"})">${st === "WAIT" ? "fetch delayed" : st}</span></h3><div class="kv">`;
    html += `<div>PC</div><div class="mono">0x${row.pc.toString(16).padStart(4, "0")}</div>`;
    html += `<div>Category</div><div>${instr.category}${instr.dest != null ? ` · writes ${regName(instr.dest)}` : ""}${instr.sources.length ? ` · reads ${instr.sources.map(regName).join(", ")}` : ""}</div>`;
    if (st === "WAIT") {
      html += `<div>Why empty?</div><div>The previous instruction is stalled in RR, so the IF/RR register and PC are held: this instruction cannot be fetched yet (shown as "–" in the lecture diagrams).</div>`;
    } else if (st === "FLUSH") {
      html += `<div>Flushed</div><div>Fetched on the wrong path after a taken branch/jump. It was turned into a bubble and never writes registers or memory.</div>`;
    } else {
      const rec = res.cycles[cycle - 1];
      let stageName = null;
      for (const s of STAGES) if (rec.stages[s].dyn === dyn) stageName = s;
      const v = stageName ? rec.stages[stageName] : null;
      if (v) html += `<div>${stageName} stage</div><div>${esc(v.desc)}</div>`;
      if (st === "STALL" && rec.stallInfo) html += `<div>Stall reason</div><div class="ev-stall">${esc(rec.stallInfo.reason)}</div>`;
      if (stageName === "RR" && rec.regReads.length) html += `<div>Registers read</div><div class="mono">${rec.regReads.map((r) => `${regName(r.reg)} = ${r.value}`).join(", ")}</div>`;
      if (stageName === "EX" && rec.alu) html += `<div>ALU inputs</div><div class="mono">A = ${rec.alu.a}, B = ${rec.alu.b} → result ${rec.alu.result} (ForwardA=${rec.alu.forwardA}, ForwardB=${rec.alu.forwardB})</div>`;
      const fws = rec.events.filter((e) => e.type === "forward" && e.consumerDyn === dyn);
      if (fws.length) html += `<div>Forwarding</div><div class="ev-forward">${fws.map((e) => esc(e.msg)).join("<br>")}</div>`;
      const fromMe = rec.events.filter((e) => e.type === "forward" && e.producerDyn === dyn);
      if (fromMe.length) html += `<div>Forwards its value</div><div class="ev-forward">${fromMe.map((e) => esc(e.msg)).join("<br>")}</div>`;
      if (stageName === "MA" && rec.mem && rec.mem.type) html += `<div>Memory</div><div class="mono">${rec.mem.type} Mem[${rec.mem.addr}] = ${rec.mem.value}</div>`;
    }
    html += "</div>";
    return html;
  }

  function regName(r) {
    return ["$zero", "$at", "$v0", "$v1", "$a0", "$a1", "$a2", "$a3", "$t0", "$t1", "$t2", "$t3", "$t4", "$t5", "$t6", "$t7",
      "$s0", "$s1", "$s2", "$s3", "$s4", "$s5", "$s6", "$s7", "$t8", "$t9", "$k0", "$k1", "$gp", "$sp", "$fp", "$ra"][r];
  }

  function mini(res) {
    const n = totalCycles(res);
    let h = "<table>";
    h += "<tr><td class='lbl'></td>" + Array.from({ length: n }, (_, i) => `<td style="color:var(--dim)">${(i + 1) % 5 === 0 ? i + 1 : ""}</td>`).join("") + "</tr>";
    for (const r of res.timeline) {
      h += `<tr><td class="lbl" title="${esc(r.text)}">I${r.idx + 1} ${esc(r.text.split(" ")[0])}</td>`;
      for (let c = 1; c <= n; c++) {
        const st = r.cells[c];
        h += st ? `<td class="${st}" title="C${c} ${st}">${st === "STALL" ? "·" : st === "FLUSH" ? "×" : st[0]}</td>` : "<td></td>";
      }
      h += "</tr>";
    }
    return h + "</table>";
  }

  window.Pipeline = { render, update, stageCards, cycleExplanation, cellDetail, mini, regName, esc, totalCycles, STAGES };
})();
