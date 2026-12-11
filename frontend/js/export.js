/* Export helpers: pipeline diagram as PNG (drawn on a canvas from the
   simulation data, so it matches the current theme) and CSV files. */
(function () {
  "use strict";
  const STAGES = ["IF", "RR", "EX", "MA", "WR"];

  function cssVar(name, fallback) {
    const v = getComputedStyle(document.body).getPropertyValue(name).trim();
    return v || fallback;
  }

  function download(name, blob) {
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = name;
    document.body.appendChild(a);
    a.click();
    setTimeout(() => { URL.revokeObjectURL(a.href); a.remove(); }, 1000);
  }

  function lastCycle(res) {
    let n = res.stats.cycles;
    for (const r of res.timeline) for (const k of Object.keys(r.cells)) n = Math.max(n, +k);
    return n;
  }

  /* Draw the timing diagram on a canvas. meta = { title, subtitle, arrows } */
  function diagramCanvas(res, meta) {
    const n = lastCycle(res);
    const rows = res.timeline;
    const S = 2;                      // render at 2x for a sharp image
    const cw = 46, rh = 32, lw = 260, top = 74, pad = 18;
    const W = pad * 2 + lw + n * cw, H = top + 30 + rows.length * rh + 44;
    const cv = document.createElement("canvas");
    cv.width = W * S; cv.height = H * S;
    const g = cv.getContext("2d");
    g.scale(S, S);
    const C = {
      bg: cssVar("--bg", "#110c18"), panel: cssVar("--panel", "#1b1328"), line: cssVar("--line", "#2f2443"),
      text: cssVar("--text", "#f3ecfb"), muted: cssVar("--muted", "#ad9fc9"), accent: cssVar("--accent", "#f7c948"),
      fwd: cssVar("--fwd", "#3fd6e0"), stall: cssVar("--stall", "#ff4d6d"),
    };
    STAGES.forEach((s) => (C[s] = cssVar("--" + s, "#888")));
    const mono = '"Cascadia Code", Consolas, monospace', sans = '"Segoe UI", system-ui, sans-serif';

    g.fillStyle = C.bg; g.fillRect(0, 0, W, H);
    g.fillStyle = C.text; g.font = `700 18px ${sans}`; g.fillText(meta.title, pad, 30);
    g.fillStyle = C.muted; g.font = `13px ${sans}`; g.fillText(meta.subtitle, pad, 52);

    // header row
    const y0 = top;
    g.fillStyle = C.panel; g.fillRect(pad, y0, lw + n * cw, 28);
    g.font = `600 12px ${mono}`; g.textAlign = "center"; g.textBaseline = "middle";
    for (let c = 1; c <= n; c++) { g.fillStyle = C.muted; g.fillText("C" + c, pad + lw + (c - 0.5) * cw, y0 + 14); }
    g.textAlign = "left"; g.fillText("Instruction", pad + 10, y0 + 14);

    const cellX = (c) => pad + lw + (c - 1) * cw;
    const rowY = (ri) => y0 + 30 + ri * rh;
    rows.forEach((r, ri) => {
      const y = rowY(ri);
      g.strokeStyle = C.line; g.beginPath(); g.moveTo(pad, y + rh); g.lineTo(pad + lw + n * cw, y + rh); g.stroke();
      g.textAlign = "left"; g.font = `700 12px ${mono}`; g.fillStyle = r.flushed ? C.muted : C.accent;
      g.fillText("I" + (r.idx + 1), pad + 8, y + rh / 2);
      g.font = `12px ${mono}`; g.fillStyle = r.flushed ? C.muted : C.text;
      g.fillText(r.text + (r.flushed ? "  (flushed)" : ""), pad + 44, y + rh / 2);
      for (const [k, st] of Object.entries(r.cells)) {
        const x = cellX(+k) + 3, w = cw - 6, h = rh - 8, yy = y + 4;
        g.globalAlpha = r.flushed && st !== "FLUSH" ? 0.5 : 1;
        if (st === "STALL") g.fillStyle = C.stall;
        else if (st === "FLUSH") g.fillStyle = C.line;
        else g.fillStyle = C[st] || C.line;
        g.beginPath(); g.roundRect ? g.roundRect(x, yy, w, h, 5) : g.rect(x, yy, w, h); g.fill();
        g.globalAlpha = 1;
        g.fillStyle = st === "EX" || st === "MA" ? "#1d0f05" : "#ffffff";
        g.font = `700 ${st.length > 2 ? 9 : 11}px ${mono}`; g.textAlign = "center";
        g.fillText(st, x + w / 2, yy + h / 2 + 1);
      }
    });

    // forwarding arrows: from the producer's EX (MA for lw) to the consumer's EX
    if (meta.arrows) {
      g.strokeStyle = C.fwd; g.fillStyle = C.fwd; g.lineWidth = 2;
      for (const f of res.forwardEvents || []) {
        const pr = rows[f.producerDyn], cr = rows[f.consumerDyn];
        if (!pr || !cr) continue;
        const src = res.program[pr.idx].isLoad ? "MA" : "EX";
        const sc = +Object.keys(pr.cells).find((k) => pr.cells[k] === src);
        const pi = rows.indexOf(pr), ci = rows.indexOf(cr);
        const x1 = cellX(sc) + cw - 4, y1 = rowY(pi) + rh / 2, x2 = cellX(f.cycle) + 6, y2 = rowY(ci) + rh / 2;
        g.beginPath(); g.moveTo(x1, y1);
        g.bezierCurveTo(x1 + 14, y1, x2 - 14, y2, x2, y2); g.stroke();
        const a = 0; // the curve always ends horizontally
        g.beginPath(); g.moveTo(x2, y2); g.lineTo(x2 - 7 * Math.cos(a - 0.5), y2 - 7 * Math.sin(a - 0.5));
        g.lineTo(x2 - 7 * Math.cos(a + 0.5), y2 - 7 * Math.sin(a + 0.5)); g.closePath(); g.fill();
      }
    }

    // legend
    let lx = pad; const ly = H - 22;
    g.font = `12px ${sans}`; g.textAlign = "left";
    [...STAGES, "STALL"].forEach((s) => {
      g.fillStyle = s === "STALL" ? C.stall : C[s]; g.fillRect(lx, ly - 6, 16, 12);
      g.fillStyle = C.muted; g.fillText(s, lx + 21, ly); lx += 70;
    });
    if (meta.arrows) { g.strokeStyle = C.fwd; g.beginPath(); g.moveTo(lx, ly); g.lineTo(lx + 18, ly); g.stroke(); g.fillStyle = C.muted; g.fillText("forwarding", lx + 24, ly); }
    return cv;
  }

  function png(res, meta, fileName) {
    diagramCanvas(res, meta).toBlob((b) => download(fileName, b), "image/png");
  }

  const csvCell = (v) => {
    const s = String(v ?? "");
    return /[",\n]/.test(s) ? `"${s.replace(/"/g, '""')}"` : s;
  };
  const toCsv = (rows) => "﻿" + rows.map((r) => r.map(csvCell).join(",")).join("\r\n");

  function csvTimeline(res, fileName) {
    const n = lastCycle(res);
    const head = ["#", "Instruction", "Flushed"];
    for (let c = 1; c <= n; c++) head.push("C" + c);
    const rows = [head];
    for (const r of res.timeline) {
      const row = ["I" + (r.idx + 1), r.text, r.flushed ? "yes" : ""];
      for (let c = 1; c <= n; c++) row.push(r.cells[c] || "");
      rows.push(row);
    }
    download(fileName, new Blob([toCsv(rows)], { type: "text/csv;charset=utf-8" }));
  }

  function csvCompare(data, fileName) {
    const rows = [["Mode", "Name", "Cycles", "Instructions", "Stalls", "Forwards", "Flushed", "CPI", "Efficiency %",
      `Time (ns, T=${data.clockPeriodNs})`, "Speedup vs Mode 1", "Speedup vs non-pipelined", "Throughput (instr/cycle)"]];
    for (const c of data.comparison) {
      rows.push([c.mode, c.name, c.cycles, c.instructions, c.stalls, c.forwards, c.flushes, c.cpi.toFixed(3),
        c.efficiency.toFixed(1), c.timeNs, c.speedup.toFixed(3), c.speedupVsUnpipelined.toFixed(3),
        (c.cycles ? c.instructions / c.cycles : 0).toFixed(3)]);
    }
    download(fileName, new Blob([toCsv(rows)], { type: "text/csv;charset=utf-8" }));
  }

  window.Exporter = { diagramCanvas, png, csvTimeline, csvCompare };
})();
