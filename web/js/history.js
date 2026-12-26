/* Heart rate and oxygen over a day or a week, and the list of what happened. */
(function () {
  const { $, put, watch: W } = PP, KINDS = [["hr", "Heart rate", "", "beats a minute"], ["spo2", "Oxygen", "%", ""]];
  let days = 1, drawn = "";

  /* The 10 minute slots put together: 30 minutes in the day, 2 hours in the week */
  function points(key, from, step) {
    const by = {};
    for (const s of W.slots) if (s.t >= from && s[key]) (by[Math.floor((s.t - from) / step)] ||= []).push(s);
    return Object.keys(by).map(b => { const a = by[b]; return { t: from + (+b + .5) * step, v: a.reduce((sum, s) => sum + s[key], 0) / a.length, lo: Math.min(...a.map(s => s[key + "Min"] || s[key])), hi: Math.max(...a.map(s => s[key + "Max"] || s[key])) }; }).sort((a, b) => a.t - b.t);
  }

  function chart([key, name, unit, words]) {
    const host = $("c-" + key), now = W.live.now, from = now - days * 86400, step = days > 1 ? 7200 : 1800, p = points(key, from, step), w = host.clientWidth, h = 150, left = 42, right = w - 12, top = 14, low = h - 32;
    if (!p.length) { PP.say($("n-" + key), "No readings in this time."); return put(host, ""); }
    const min = Math.min(...p.map(q => q.lo)), max = Math.max(...p.map(q => q.hi)), mid = p.map(q => q.v).sort((a, b) => a - b), part = x => Math.round(mid[Math.floor(x * (mid.length - 1))]);
    const jump = [2, 5, 10, 20, 50].find(j => (max - min) / j <= 3) || 100, y0 = Math.floor(min / jump) * jump, y1 = Math.max(y0 + jump, Math.ceil(max / jump) * jump);
    const X = t => (left + (t - from) / (days * 86400) * (right - left)).toFixed(1), Y = v => (low - (v - y0) / (y1 - y0) * (low - top)).toFixed(1);
    PP.say($("n-" + key), `Mostly ${part(.1)} to ${part(.9)}${unit}${words && " " + words}. Lowest ${Math.round(min)}${unit}${key === "hr" ? `, highest ${max}` : ""}.`);
    let grid = "", runs = [], last = 0;
    for (let v = y0; v <= y1; v += jump) grid += `<path d="M${left} ${Y(v)}H${right}"/><text x="${left - 8}" y="${+Y(v) + 5}" text-anchor="end">${v}</text>`;
    for (let t = new Date(from * 1000).setHours(days > 1 ? 12 : 0, 0, 0, 0) / 1000; t < now; t += days > 1 ? 86400 : 21600) if (t > from + days * 2400) grid += `<text x="${X(t)}" y="${h - 6}" text-anchor="middle">${new Date(t * 1000)[days > 1 ? "toLocaleDateString" : "toLocaleTimeString"]([], days > 1 ? { weekday: "short" } : { hour: "numeric" })}</text>`;
    for (const q of p) { if (q.t - last > step * 1.5) runs.push([]); runs[runs.length - 1].push(q); last = q.t; }          // no line where nothing was measured
    put(host, `<svg class="${key}" width="${w}" height="${h}" role="img" aria-label="${name} over ${days > 1 ? "7 days" : "24 hours"}"><g class="grid">${grid}</g>${runs.map(r => `<path class="band" d="M${r.map(q => X(q.t) + " " + Y(q.hi)).join("L")}L${r.slice().reverse().map(q => X(q.t) + " " + Y(q.lo)).join("L")}Z"/><path class="line" d="M${r.map(q => X(q.t) + " " + Y(q.v)).join("L")}h.1"/>`).join("")}</svg>`);
  }

  const day = t => { const d = new Date(t * 1000).toDateString(), back = n => new Date(Date.now() - n * 864e5).toDateString(); return t < 1e9 ? "Time not known" : d === back(0) ? "Today" : d === back(1) ? "Yesterday" : new Date(t * 1000).toLocaleDateString([], { weekday: "long", day: "numeric", month: "long" }); };

  PP.pages.history = {
    title: "History",
    mount(main) {
      W.past = true; drawn = "";
      main.innerHTML = `<div class="pick2" role="group" aria-label="How far back">${[[1, "24 hours"], [7, "7 days"]].map(([n, t]) => `<button class="btn" data-days="${n}">${t}</button>`).join("")}</div>
        <div class="charts">${KINDS.map(([k, name]) => `<section class="card"><h2>${name}</h2><p class="hint" id="n-${k}"></p><div id="c-${k}"></div></section>`).join("")}</div><section class="card"><h2>What happened</h2><div class="log" id="log"></div></section>`;
      main.querySelector(".pick2").onclick = e => { const n = e.target.dataset.days; if (n) { days = +n; PP.draw(); } };
    },
    unmount() { W.past = false; },
    update(d) {
      document.querySelectorAll("[data-days]").forEach(b => b.setAttribute("aria-pressed", +b.dataset.days === days));
      const key = [days, W.live && W.live.revHistory, (W.slots[W.slots.length - 1] || {}).t, $("c-hr").clientWidth].join();
      if (W.live && key !== drawn) { drawn = key; KINDS.forEach(chart); }
      let last; put($("log"), W.log.slice().reverse().map(e => { const n = day(e.t), first = n !== last; last = n; return (first ? `<h3>${n}</h3>` : "") + PP.events([e], d.name || "Mum"); }).join("") || "<p>Nothing has happened yet.</p>");
    },
  };
})();
