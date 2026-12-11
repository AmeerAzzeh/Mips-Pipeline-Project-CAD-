/* Performance comparison charts (Chart.js). Falls back to a note if the
   Chart.js CDN is unreachable; the metric table always works. */
(function () {
  "use strict";
  const instances = [];
  const MODE_COLORS = ["#7d7096", "#ff3b3b", "#b98cff", "#5fe3a1"];
  const v = (n) => getComputedStyle(document.body).getPropertyValue(n).trim();

  function destroy() {
    while (instances.length) instances.pop().destroy();
  }

  function bar(canvas, title, labels, data, fmt) {
    const chart = new window.Chart(canvas, {
      type: "bar",
      data: { labels, datasets: [{ label: title, data, backgroundColor: MODE_COLORS, borderRadius: 6, maxBarThickness: 56 }] },
      options: {
        responsive: true, maintainAspectRatio: false, animation: { duration: 450 },
        plugins: {
          legend: { display: false },
          title: { display: true, text: title, color: v("--head"), font: { size: 13, weight: "600" } },
          tooltip: { callbacks: { label: (c) => fmt(c.raw) } },
        },
        scales: {
          x: { ticks: { color: v("--muted"), font: { size: 11 } }, grid: { display: false } },
          y: { beginAtZero: true, ticks: { color: v("--muted") }, grid: { color: v("--line") } },
        },
      },
    });
    instances.push(chart);
  }

  function render(container, comparison) {
    destroy();
    if (!window.Chart) {
      container.innerHTML = '<p class="hint">Charts need Chart.js (loaded from the jsDelivr CDN). The metrics table above contains the same data.</p>';
      return;
    }
    const labels = comparison.map((c) => "M" + c.mode + " " + c.name.replace("No Hazard Prevention", "No prevention").replace("Reordering + Forwarding", "Reorder+Fwd"));
    const specs = [
      ["Total clock cycles", comparison.map((c) => c.cycles), (v) => v + " cycles"],
      ["Stall cycles", comparison.map((c) => c.stalls), (v) => v + " stalls"],
      ["CPI (cycles / instruction)", comparison.map((c) => c.cpi), (v) => v.toFixed(3)],
      ["Speedup vs Mode 1", comparison.map((c) => c.speedup), (v) => v.toFixed(3) + "×"],
    ];
    container.innerHTML = specs.map((_, i) => `<div class="chartbox"><canvas id="chart${i}"></canvas></div>`).join("");
    specs.forEach((s, i) => bar(container.querySelector("#chart" + i), s[0], labels, s[1], s[2]));
  }

  window.Charts = { render, destroy };
})();
