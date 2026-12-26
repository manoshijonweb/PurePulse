/* Small tools, the words for what happens, and the line to the watch. */
(function () {
  const $ = PP.$ = id => document.getElementById(id);
  const esc = PP.esc = s => String(s == null ? "" : s).replace(/[&<>"']/g, c => `&#${c.charCodeAt(0)};`);
  // Both only touch the page when something changed, so a button under a finger stays the same button
  PP.put = (el, html) => { if (el && el._html !== html) { el._html = html; el.innerHTML = html; } };
  PP.say = (el, text) => { if (el && el.textContent !== text) el.textContent = text; };

  /* ---------- what this phone remembers ---------- */
  const phone = PP.phone = { me: "", self: false, lang: "en", helper: false, sound: true };
  try { const old = JSON.parse(localStorage.getItem("purepulse")) || {}; for (const k in phone) if (typeof old[k] === typeof phone[k]) phone[k] = old[k]; } catch (e) { /* first visit or a private window */ }
  if (!PP.T[phone.lang]) phone.lang = "en";
  PP.keep = patch => { Object.assign(phone, patch); try { localStorage.setItem("purepulse", JSON.stringify(phone)); } catch (e) { /* private window */ } };

  /* ---------- words ---------- */
  const many = PP.many = (n, word) => `${n} ${word}${n === 1 ? "" : "s"}`;
  const lasts = PP.lasts = s => s < 60 ? many(Math.max(1, Math.round(s)), "second") : s < 3600 ? many(Math.round(s / 60), "minute") : many(Math.round(s / 3600), "hour");
  const time = PP.time = t => new Date(t * 1000).toLocaleTimeString([], { hour: "numeric", minute: "2-digit" }).replace(/\s/, "\u00a0");
  const at = PP.at = t => t > 1e9 ? " at " + time(t) : "";       // before the watch knows the time it counts from its start
  PP.list = a => a.length < 2 ? a.join("") : a.slice(0, -1).join(", ") + " and " + a[a.length - 1];
  const WHAT = { fall: "a fall", sos: "a call for help", spo2_low: "low oxygen", usual_spo2: "low oxygen", spo2_floor: "very low oxygen", hr_high: "a fast heart rate", hr_high_floor: "a very fast heart rate", hr_low: "a slow heart rate", hr_low_floor: "a very slow heart rate", usual_hr: "an unusual heart rate" };
  PP.headline = (kind, n) => kind === "fall" ? n + " may have fallen" : kind === "sos" ? n + " needs help" : WHAT[kind] ? `${n} has ${WHAT[kind]}` : "Please check on " + n;
  PP.thing = kind => { const w = (WHAT[kind] || "alert").replace(/^an? /, ""); return w[0].toUpperCase() + w.slice(1); };
  PP.reading = (kind, x) => /spo2/.test(kind) && x.spo2 ? `Oxygen ${Math.round(x.spo2)}%` : /hr/.test(kind) && x.hr ? `Heart rate ${Math.round(x.hr)}` : "";

  /* One line of the list of what happened: [first part, the rest, weight] */
  PP.event = (e, n) => {
    const when = at(e.t) || ", time not known";
    if (!WHAT[e.kind]) return [{ boot: `The watch started${when}.`, finger_off: `Finger taken off the sensor${when}.`, low_battery: `Low battery${when}. Please charge the watch.`, phone_ok: `${e.who}'s phone rang in a test${when}.` }[e.kind] || `${e.kind}${when}.`, "", "quiet"];
    // An alarm that was raised at once may count as 0 seconds, so the kind and the ending decide too
    const value = PP.reading(e.kind, e), told = e.told > 0 || e.sent > 0 || /answered|wearer/.test(e.how) || /sos|floor/.test(e.kind), by = `${n} answered "I'm OK".`;
    const end = { open: told ? "Nobody has answered yet." : "The watch is asking.", pressed: by, up: `${n} got up.`, answered: `${e.who || "Someone"} answered after ${lasts(e.end - e.told)}.`,
      wearer: `The family was told, then ${by}`, recovered: `Normal again after ${lasts(e.end)}.`, restart: "The watch restarted before anyone answered." }[e.how] || "";
    return [`${e.kind === "fall" && !told ? "Possible fall" : PP.thing(e.kind)}${when}.`, (value ? value + ". " : "") + (told && !e.sent && e.how !== "open" && !(W.live || {}).demo ? "No message left the watch. " : "") + end, told ? "told" : "asked"];
  };
  PP.events = (list, n) => list.map(e => { const [a, b, c] = PP.event(e, n); return `<p class="${c}"><b>${esc(a)}</b> ${esc(b)}</p>`; }).join("");

  /* ---------- the line to the watch ---------- */
  const W = PP.watch = { live: null, settings: null, log: [], slots: [], wave: [], pos: 0, past: false, news() {} };
  let boot = 0, have = {}, heard = 0, moved = 0, woke = Date.now(), told = 0, asked = 0, busy = false, again = false;

  async function ask(path, options, as = "json") {
    const stop = new AbortController(), timer = setTimeout(() => stop.abort(), 6000);
    try {
      const r = await fetch(path, { ...options, signal: stop.signal, cache: "no-store" });
      if (!r.ok) throw { said: (await r.json().catch(() => ({}))).error || "the watch refused" };
      return await r[as]();
    } finally { clearTimeout(timer); }
  }
  W.get = ask;
  /* Gives back "" when the watch said yes, otherwise its reason, word for word */
  W.post = async (path, body = {}) => {
    try { await ask(path, { method: "POST", headers: { "Content-Type": "application/json", "X-PurePulse": "1" }, body: JSON.stringify(body) }, "text"); poll(); return ""; }
    catch (e) { return e.said || "the watch did not answer"; }
  };

  async function lists(d) {
    const zone = -new Date().getTimezoneOffset(), t = Date.now(), log = d.revLog + "/" + d.clock;
    // Every visit sets the clock, which may be a little wrong without internet. Two phones set to different zones must not argue all day, so a zone is sent once a minute at most
    if ((!told || !d.clock || d.zone !== undefined && d.zone !== zone) && t - told > (d.clock ? 60000 : 5000)) { told = t; await W.post("/api/time", { t: Math.round(t / 1000), zone }); }
    if (d.revSettings !== have.settings) { W.settings = await ask("/api/settings"); have.settings = d.revSettings; }
    if (log !== have.log) { W.log = await ask("/api/log"); have.log = log; }
    if (W.past && d.revHistory !== have.history) {
      const v = new DataView(await ask("/api/history", {}, "arrayBuffer")), out = [];
      for (let i = 0; i + 12 <= v.byteLength; i += 12) out.push({ t: v.getUint32(i, true), hr: v.getUint8(i + 4), hrMin: v.getUint8(i + 5), hrMax: v.getUint8(i + 6), spo2: v.getUint8(i + 7) / 2, spo2Min: v.getUint8(i + 8) / 2 });
      W.slots = out; have.history = d.revHistory;
    }
  }

  async function poll() {
    if (busy) { again = true; return; }
    busy = true; asked = Date.now();
    try {
      const d = await ask("/api/live?w=" + W.pos), t = Date.now();
      if (d.boot !== boot) { boot = d.boot; have = {}; W.wave = []; moved = t; }
      if (d.now !== (W.live || {}).now) moved = t;              // an answer is not enough: the watch's own clock must go on too
      W.wave = W.wave.concat(d.points || []).slice(-300); W.pos = d.wave; W.live = d; heard = t;
      if (d.alert && d.alert.told) d.state = "ALERT";            // an open alert always comes first
      W.news(); await lists(d);
    } catch (e) { /* silence shows by itself after a while */ }
    busy = false; W.news();
    if (again) { again = false; poll(); }
  }
  W.poll = poll;
  W.age = () => heard ? (Date.now() - heard) / 1000 : 0;

  /* What the page may claim right now. Old news is not news. */
  W.now = () => {
    const t = Date.now(), d = W.live, stuck = heard - moved > 5000, none = { state: "UNKNOWN", reason: "", name: d ? d.name : "" };
    if (d && !stuck && t - heard <= 10000) return d;
    if (!stuck && t - woke < (d ? 3000 : 10000)) return none;    // the page was just opened
    return { ...none, reason: "lost", heard: Math.min(heard, moved) / 1000, alert: d && d.alert };
  };
  W.start = () => {
    poll(); setInterval(() => { if (Date.now() - asked > (document.hidden ? 5000 : 480)) poll(); }, 500);
    document.addEventListener("visibilitychange", () => { if (!document.hidden) { woke = Date.now(); poll(); } });
  };
})();
