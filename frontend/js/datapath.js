/* Processor datapath view (SVG). Highlights the components and wires used
   by each stage in the selected cycle, forwarding paths, stalls and flushes. */
(function () {
  "use strict";
  const NS = "http://www.w3.org/2000/svg";
  const esc = (s) => String(s ?? "").replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
  const COLORS = { IF: "#5c8dff", RR: "#a571ff", EX: "#ff9b3d", MA: "#2fd39a", WR: "#ff5fa2" };

  // wire id -> [stage, points]
  const WIRES = {
    pc_im: ["IF", "80,330 112,330"],
    pc_add: ["IF", "56,300 56,250"],
    add_pc: ["IF", "82,230 96,230 96,206 20,206 20,330 30,330"],
    im_ifrr: ["IF", "222,330 246,330"],
    ifrr_rf: ["RR", "264,330 300,330"],
    ifrr_rf2: ["RR", "282,330 282,372 300,372"],
    ifrr_cu: ["RR", "282,330 282,152 300,152"],
    ifrr_hdu: ["RR", "273,330 273,96 300,96"],
    ifrr_se: ["RR", "282,372 282,470 330,470"],
    rf_a: ["RR", "430,316 466,316"],
    rf_b: ["RR", "430,392 466,392"],
    se_rrex: ["RR", "410,470 466,470"],
    cu_rrex: ["RR", "410,152 466,152"],
    rrex_ma: ["EX", "484,316 530,316"],
    rrex_mb: ["EX", "484,392 530,392"],
    rrex_imm: ["EX", "484,470 520,470 520,420 530,420"],
    ma_alu: ["EX", "556,320 600,320"],
    mb_alu: ["EX", "556,400 600,400"],
    alu_exma: ["EX", "690,355 736,355"],
    rrex_store: ["EX", "510,392 510,520 736,520"],
    exma_dm: ["MA", "754,355 790,355"],
    exma_dmdata: ["MA", "754,520 770,520 770,400 790,400"],
    exma_pass: ["MA", "754,355 770,355 770,290 930,290 930,345 950,345"],
    dm_mawr: ["MA", "910,380 950,380"],
    mawr_wb: ["WR", "968,345 1010,345 M968,380 1010,380"],
    wb_rf: ["WR", "1036,362 1060,362 1060,590 288,590 288,416 300,416"],
    branch_pc: ["EX", "645,262 645,200 120,200 120,280 80,280"],
    jump_pc: ["RR", "255,130 140,130 140,272 80,272"],
    hdu_pc: ["RR", "300,86 55,86 55,300"],
    hdu_ifrr: ["RR", "300,104 255,104 255,120"],
    fu_ma: ["EX", "600,546 543,546 543,372"],
    fu_mb: ["EX", "620,546 620,560 543,560 543,452"],
  };
  // forwarding wires: from EX/MA (ALU result) and from MA/WR (write-back value) to the ALU input muxes
  const FWD = {
    exma_A: "754,345 762,345 762,250 520,250 520,300 530,300",
    exma_B: "762,250 762,250 762,262 516,262 516,380 530,380",
    mawr_A: "1048,362 1048,238 512,238 512,308 530,308",
    mawr_B: "1048,238 1048,238 1048,232 506,232 506,388 530,388",
    wr_rr: "1036,362 1060,362 1060,590 288,590 288,416 300,416",
  };

  function poly(points, cls, id) {
    if (points.includes("M")) {
      const parts = points.split("M");
      return parts.map((p, i) => `<polyline id="${id}${i ? "_" + i : ""}" class="${cls}" points="${p.trim()}"/>`).join("");
    }
    return `<polyline id="${id}" class="${cls}" points="${points}"/>`;
  }
  function box(id, x, y, w, h, label, sub) {
    return `<g id="${id}"><rect class="dp-box" x="${x}" y="${y}" width="${w}" height="${h}" rx="7"/>` +
      `<text class="dp-label" x="${x + w / 2}" y="${y + h / 2 + (sub ? -3 : 4)}">${label}</text>` +
      (sub ? `<text class="dp-small" x="${x + w / 2}" y="${y + h / 2 + 12}">${sub}</text>` : "") + "</g>";
  }
  function latch(id, x, name) {
    return `<rect id="${id}" class="dp-latch" x="${x}" y="120" width="18" height="430" rx="3"/>` +
      `<text class="dp-small" x="${x + 9}" y="114">${name}</text>`;
  }
  function mux(id, x, y, h, label) {
    return `<g id="${id}"><path class="dp-box" d="M${x},${y} L${x + 26},${y + 10} L${x + 26},${y + h - 10} L${x},${y + h} Z"/>` +
      `<text class="dp-small" x="${x + 13}" y="${y + h / 2 + 4}">${label}</text></g>`;
  }

  function skeleton() {
    let s = `<svg class="datapath" viewBox="0 0 1100 610" xmlns="${NS}">`;
    s += `<defs><marker id="dpah" markerWidth="7" markerHeight="7" refX="5" refY="3.5" orient="auto"><path d="M0,0 L7,3.5 L0,7 z" fill="#74679a"/></marker></defs>`;
    // stage regions
    const regions = [["IF", 10, 236], ["RR", 264, 466], ["EX", 484, 736], ["MA", 754, 950], ["WR", 968, 1095]];
    for (const [st, x1, x2] of regions) {
      s += `<rect id="reg_${st}" x="${x1}" y="4" width="${x2 - x1}" height="600" rx="8" fill="${COLORS[st]}" opacity="0.035"/>`;
      s += `<text class="dp-stage-title" id="title_${st}" x="${(x1 + x2) / 2}" y="24" fill="${COLORS[st]}">${st}</text>`;
      s += `<text class="dp-instr" id="instr_${st}" x="${(x1 + x2) / 2}" y="44"></text>`;
      s += `<text class="dp-small" id="val_${st}" x="${(x1 + x2) / 2}" y="62"></text>`;
    }
    for (const [id, [, pts]] of Object.entries(WIRES)) s += poly(pts, "dp-wire", "w_" + id);
    for (const [id, pts] of Object.entries(FWD)) s += `<polyline id="f_${id}" class="dp-wire" points="${pts}" style="display:none"/>`;
    s += box("c_pc", 30, 300, 50, 60, "PC");
    s += box("c_add", 30, 210, 52, 40, "+4");
    s += box("c_im", 112, 280, 110, 100, "Instruction", "Memory");
    s += latch("l_ifrr", 246, "IF/RR");
    s += box("c_hdu", 300, 74, 160, 44, "Hazard Detection", "Unit");
    s += box("c_cu", 300, 132, 110, 44, "Control Unit");
    s += box("c_rf", 300, 296, 130, 136, "Register File", "32 × 32-bit");
    s += box("c_se", 330, 452, 80, 36, "Sign-extend");
    s += latch("l_rrex", 466, "RR/EX");
    s += mux("c_ma", 530, 290, 90, "A");
    s += mux("c_mb", 530, 370, 90, "B");
    s += `<g id="c_alu"><path class="dp-box" d="M600,270 L690,305 L690,405 L600,440 L600,372 L615,355 L600,338 Z"/><text class="dp-label" x="652" y="360">ALU</text></g>`;
    s += box("c_fu", 560, 526, 150, 40, "Forwarding Unit");
    s += latch("l_exma", 736, "EX/MA");
    s += box("c_dm", 790, 320, 120, 110, "Data Memory");
    s += latch("l_mawr", 950, "MA/WR");
    s += mux("c_wb", 1010, 320, 84, "WB");
    s += `<text id="sig_fwd" class="dp-small" x="635" y="512"></text>`;
    s += `<text id="sig_hdu" class="dp-badge" x="380" y="70" text-anchor="middle"></text>`;
    s += `<text id="sig_ex" class="dp-badge" x="610" y="470" text-anchor="middle"></text>`;
    s += `<text id="lbl_rf" class="dp-small" x="448" y="300"></text>`;
    s += `<text id="lbl_alu" class="dp-small" x="713" y="345"></text>`;
    s += `<text id="lbl_dm" class="dp-small" x="850" y="446"></text>`;
    s += `<text id="lbl_wb" class="dp-small" x="700" y="604"></text>`;
    s += "</svg>";
    return s;
  }

  let mounted = null;
  function ensure(mount) {
    if (mounted !== mount || !mount.querySelector("svg.datapath")) {
      mount.innerHTML = '<div class="dp-wrap">' + skeleton() + "</div>";
      mounted = mount;
    }
    return mount.querySelector("svg.datapath");
  }

  function setWire(svg, id, color, on, dashed) {
    svg.querySelectorAll(`[id^="w_${id}"]`).forEach((w) => {
      w.style.stroke = on ? color : "";
      w.classList.toggle("on", !!on);
      w.style.strokeDasharray = dashed ? "4 4" : "";
    });
  }
  function setBox(svg, id, color) {
    const g = svg.querySelector("#" + id);
    if (!g) return;
    const shape = g.querySelector("rect,path");
    shape.style.stroke = color || "";
    shape.style.fill = color ? color + "26" : "";
  }

  function update(mount, res, cycle) {
    const svg = ensure(mount);
    const rec = res && cycle >= 1 ? res.cycles[cycle - 1] : null;
    // reset
    svg.querySelectorAll(".dp-wire").forEach((w) => { w.style.stroke = ""; w.classList.remove("on", "fwd"); w.style.strokeDasharray = ""; });
    svg.querySelectorAll("[id^=f_]").forEach((w) => (w.style.display = "none"));
    svg.querySelectorAll(".dp-box").forEach((b) => { b.style.stroke = ""; b.style.fill = ""; });
    svg.querySelectorAll(".dp-latch").forEach((l) => l.classList.remove("held"));
    ["sig_fwd", "sig_hdu", "sig_ex", "lbl_rf", "lbl_alu", "lbl_dm", "lbl_wb"].forEach((id) => (svg.querySelector("#" + id).textContent = ""));
    for (const st of Object.keys(COLORS)) {
      svg.querySelector("#instr_" + st).textContent = "";
      svg.querySelector("#val_" + st).textContent = "";
      svg.querySelector("#reg_" + st).setAttribute("opacity", "0.035");
    }
    if (!rec) return explain(null, cycle);

    const stageUse = {
      IF: { wires: ["pc_im", "pc_add", "add_pc", "im_ifrr"], boxes: ["c_pc", "c_add", "c_im"] },
      RR: { wires: ["ifrr_rf", "ifrr_rf2", "ifrr_cu", "ifrr_hdu", "ifrr_se", "rf_a", "rf_b", "se_rrex", "cu_rrex"], boxes: ["c_rf", "c_cu", "c_hdu", "c_se"] },
      EX: { wires: ["rrex_ma", "rrex_mb", "rrex_imm", "ma_alu", "mb_alu", "alu_exma", "rrex_store"], boxes: ["c_ma", "c_mb", "c_alu"] },
      MA: { wires: ["exma_dm", "exma_dmdata", "exma_pass", "dm_mawr"], boxes: ["c_dm"] },
      WR: { wires: ["mawr_wb", "wb_rf"], boxes: ["c_wb", "c_rf"] },
    };
    for (const st of Object.keys(COLORS)) {
      const v = rec.stages[st];
      const color = COLORS[st];
      const tIn = svg.querySelector("#instr_" + st);
      tIn.textContent = v.dyn != null ? `I${v.idx + 1}: ${v.text}` : v.state === "bubble" ? "bubble" : v.state === "held" ? "(held)" : "—";
      tIn.style.fill = v.state === "stall" ? "var(--bad)" : v.state === "flushed" ? "var(--dim)" : v.dyn != null ? "var(--text)" : "var(--dim)";
      if (v.state === "active" || v.state === "stall") {
        svg.querySelector("#reg_" + st).setAttribute("opacity", "0.09");
        let wires = stageUse[st].wires.slice();
        const instr = v.idx != null ? res.program[v.idx] : null;
        if (st === "MA" && instr) {
          if (instr.isLoad) wires = ["exma_dm", "dm_mawr"];
          else if (instr.isStore) wires = ["exma_dm", "exma_dmdata"];
          else wires = ["exma_pass"];
        }
        if (st === "EX" && instr && !instr.isStore) wires = wires.filter((w) => w !== "rrex_store");
        if (st === "WR" && instr && instr.dest == null) wires = ["mawr_wb"];
        if (st === "RR" && v.state === "stall") wires = ["ifrr_hdu", "ifrr_rf", "ifrr_cu"];
        wires.forEach((w) => setWire(svg, w, color, true));
        stageUse[st].boxes.forEach((b) => setBox(svg, b, color));
        if (st === "MA" && instr && !instr.isLoad && !instr.isStore) setBox(svg, "c_dm", null);
      } else if (v.state === "bubble") {
        stageUse[st].wires.forEach((w) => setWire(svg, w, "#5a4d70", true, true));
      }
    }
    // register read values
    if (rec.regReads.length) svg.querySelector("#lbl_rf").textContent = rec.regReads.map((r) => `${Pipeline.regName(r.reg)}=${r.value}`).join("  ");
    if (rec.alu && rec.alu.op) {
      svg.querySelector("#lbl_alu").textContent = `= ${rec.alu.result}`;
      svg.querySelector("#val_EX").textContent = `A=${rec.alu.a} B=${rec.alu.b} → ${rec.alu.result}`;
    }
    if (rec.mem && rec.mem.type) {
      svg.querySelector("#lbl_dm").textContent = `${rec.mem.type === "load" ? "read" : "write"} [${rec.mem.addr}] ${rec.mem.type === "load" ? "=" : "←"} ${rec.mem.value}`;
      svg.querySelector("#val_MA").textContent = `Mem[${rec.mem.addr}]`;
    }
    const wrEv = rec.events.find((e) => e.type === "regwrite");
    if (wrEv) {
      svg.querySelector("#lbl_wb").textContent = `write-back ${Pipeline.regName(wrEv.reg)} ← ${wrEv.value}`;
      svg.querySelector("#val_WR").textContent = `${Pipeline.regName(wrEv.reg)} ← ${wrEv.value}`;
    }
    if (rec.regReads.length) svg.querySelector("#val_RR").textContent = rec.regReads.map((r) => `${Pipeline.regName(r.reg)}=${r.value}`).join(" ");
    svg.querySelector("#val_IF").textContent = rec.stages.IF.dyn != null ? `PC=0x${rec.pc.toString(16).padStart(4, "0")}` : "";

    // forwarding
    const fws = rec.events.filter((e) => e.type === "forward");
    for (const f of fws) {
      let id;
      if (f.to === "RR") id = "wr_rr";
      else id = (f.from === "EX/MA" ? "exma_" : "mawr_") + (f.operand === "rs" ? "A" : "B");
      const w = svg.querySelector("#f_" + id);
      w.style.display = "";
      w.classList.add("fwd");
      setBox(svg, "c_fu", "#3fd6e0");
      if (f.to === "EX") setWire(svg, f.operand === "rs" ? "fu_ma" : "fu_mb", "#3fd6e0", true);
    }
    if (res.config.forwarding) {
      svg.querySelector("#sig_fwd").textContent = `ForwardA = ${rec.forwardA}   ForwardB = ${rec.forwardB}`;
    } else {
      svg.querySelector("#sig_fwd").textContent = "forwarding disabled in this mode";
    }
    // stall
    if (rec.stall) {
      svg.querySelector("#l_ifrr").classList.add("held");
      setBox(svg, "c_pc", "#ff4d6d");
      setBox(svg, "c_hdu", "#ff4d6d");
      setWire(svg, "hdu_pc", "#ff4d6d", true);
      setWire(svg, "hdu_ifrr", "#ff4d6d", true);
      const h = svg.querySelector("#sig_hdu");
      h.textContent = "STALL · PCWrite=0 · IF/RR.Write=0";
      h.style.fill = "#ff5c7a";
      const ex = svg.querySelector("#sig_ex");
      ex.textContent = "bubble inserted into RR/EX next cycle";
      ex.style.fill = "#ffcf5c";
    }
    // control flow
    const br = rec.events.find((e) => e.type === "branch" && e.taken);
    const jp = rec.events.find((e) => e.type === "jump");
    if (br) setWire(svg, "branch_pc", "#c9a8ff", true, true);
    if (jp) setWire(svg, "jump_pc", "#c9a8ff", true, true);
    if (br || jp) {
      const h = svg.querySelector("#sig_hdu");
      h.textContent = br ? "BRANCH TAKEN · flush RR and IF" : "JUMP · flush IF";
      h.style.fill = "#c9a8ff";
    }
    explain(rec, cycle, res);
  }

  function explain(rec, cycle, res) {
    const el = document.getElementById("dpExplain");
    if (!el) return;
    if (!rec) {
      el.innerHTML = "<h3>Datapath</h3><p class='hint'>Select a cycle (≥ 1) to see which components and wires each stage uses.</p>";
      return;
    }
    const items = ["IF", "RR", "EX", "MA", "WR"].map((s) => {
      const v = rec.stages[s];
      return `<li><b style="color:${COLORS[s]}">${s}</b> — ${v.dyn != null ? `<span class="mono">I${v.idx + 1} ${esc(v.text)}</span>: ` : ""}${esc(v.desc)}</li>`;
    });
    el.innerHTML = `<h3>Cycle ${cycle} on the datapath${res.config.forwarding ? " (forwarding ON)" : " (forwarding OFF)"}</h3><ul>${items.join("")}</ul>`;
  }

  window.Datapath = { update };
})();
