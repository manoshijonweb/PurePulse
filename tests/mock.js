// A pretend watch that follows CONTRACT.md with made-up data. It has the same exports as sim.js, so the real simulator can take its place.
//   node tests/mock.js        then open http://localhost:8080
// set(key, number): hr, spo2, finger, shake, fall (1 lies down, 0 gets up), light, motion, screen, battery, button (1 held, 0 let go) as in sim.js, and
// internet 0/1, tap i (person i taps their name in the message), join 1 (someone opens the Telegram link), restart 1
const http = require("http"), { build } = require("../tools/build_page.js");
const NETS = [{ ssid: "Home", rssi: -52, open: false, pass: "sunflower24" }, { ssid: "Al Noor 2G", rssi: -71, open: false, pass: "x" }, { ssid: "Cafe <b>", rssi: -80, open: true, pass: "" }, { ssid: "Home", rssi: -88, open: false, pass: "" }];
const LIMITS = [["spo2_floor", s => s.spo2 < 88], ["hr_high_floor", s => s.hr > 140], ["hr_low_floor", s => s.hr < 40], ["spo2_low", s => s.spo2 < 92], ["hr_high", s => s.hr > 110], ["hr_low", s => s.hr < 45]];

function watch() {
  const s = { hr: 72, spo2: 97, finger: 1, shake: 0, fall: 0, light: 1, motion: 1, screen: 1, battery: 80, button: 0, internet: 1 };
  const m = { wearer: "Mum", phone: "", people: [], silent: true, daily: true, wifi: "", tg: { state: 0, bot: "", code: "r9tn", chats: [] } }, rev = { log: 1, history: 1, settings: 1 };
  let boot = 4711, ms = 0, dark = 0, offset = 0, zone = null, on = 0, well = 0, worry = 0, normal = 0, a = null, last = null, id = 16, log = [], slots = [], held = 0, sos = false, fell = 0, wasFall = 0, join = null, why = "", linked = false, scan = 0, test = 0, testAt = 0, demo = "", demoAt = 0, knock = null, buzz = 0;
  const now = () => offset + Math.floor(ms / 1000), clock = () => offset > 0, net = () => !m.wifi ? 0 : !linked ? 1 : s.internet ? 3 : 2;
  const eff = () => !demo ? s : { ...s, light: 1, motion: 1, finger: demo === "off" ? 0 : 1, shake: demo === "moving" ? 1 : 0, spo2: demo === "low" ? 90 : 97, hr: 72, fall: demo === "fall" && ms - demoAt > 1500 ? 1 : 0 };
  const note = (kind, more) => { log.push({ t: now(), kind, how: "", who: "", told: 0, sent: 0, end: 0, hr: 0, spo2: 0, ...more }); log = log.slice(-60); rev.log++; };
  function begin(kind, seconds, by = "", t = now()) {
    const e = eff(); a = { id: ++id, kind, t, told: 0, sent: 0, hr: /hr/.test(kind) ? e.hr : 0, spo2: /spo2/.test(kind) ? e.spo2 : 0, by, until: ms + seconds * 1000 };
    note(kind, { t, how: "open", hr: a.hr, spo2: a.spo2 }); a.row = log[log.length - 1]; if (!seconds) tell(); normal = 0;
  }
  function tell() { a.told = now(); a.toldMs = ms; a.row.told = Math.max(1, a.told - a.t); rev.log++; }
  function finish(how, who = "") { Object.assign(a.row, { how, who, end: Math.max(1, now() - a.t) }); last = { id: a.id, kind: a.kind, t: a.t, end: now(), how, who, told: a.told > 0 }; a = null; worry = 0; rev.log++; }
  function step() {
    ms += 100; const e = eff(); if (!e.light) dark += 100;      // the pulse picture stands still without the light sensor
    if (e.finger && e.light) on += 100; else on = 0;
    well = e.shake ? 0 : Math.min(on, well + 100); const sure = on >= 10000 && well >= 3000;
    if (e.fall && !wasFall && e.motion) { fell = ms; knock = { t: now(), hit: 3.1, angle: 84, drop: true, turn: false, still: true, fall: true }; }
    if (fell && ms - fell > 1500) { if (!a) begin("fall", 8.5, "", now() - 1); fell = 0; }
    if (!e.fall && wasFall && a && a.kind === "fall" && !a.told) finish("up"); wasFall = e.fall;
    if (e.button && !held) { if (a && !a.told) { finish("pressed"); sos = true; } else if (a) { finish("wearer"); sos = true; } } held = e.button ? held + 100 : 0; if (!held) sos = false;
    if (held >= 2000 && !sos) { sos = true; begin("sos", 0); }
    const bad = sure && LIMITS.find(x => x[1](e));
    if (!a && bad) { worry += 100; if (/floor/.test(bad[0])) begin(bad[0], 0); else if (worry >= 30000) begin(bad[0], 15); } else if (!bad) worry = 0;
    if (a && !/fall|sos/.test(a.kind) && !bad) { normal += 100; if (!a.told) finish("up"); else if (normal >= 60000) finish("recovered"); } else normal = 0;
    if (a && !a.told && ms >= a.until) tell();
    if (a && a.told && !a.sent && net() === 3 && !demo && ms - a.toldMs >= 1000) { a.sent = now(); a.row.sent = Math.max(1, a.sent - a.t); rev.log++; }
    if (last && now() - last.end > 900) last = null;
    if (join && ms >= join.at) { const n = NETS.find(x => x.ssid === join.ssid); linked = !!n && n.pass === join.pass; why = !n ? "missing" : linked ? "" : "password"; join = null; }
    if (test === 1 && ms >= testAt) test = net() === 3 ? 2 : 3;
    if (m.tg.at && ms >= m.tg.at) { m.tg = { ...m.tg, at: 0, ...(/^\d+:[\w-]{20,}$/.test(m.tg.token) && !s.refuse ? { state: 2, bot: "OurMumBot" } : { state: 3 }) }; rev.settings++; }
    if (ms % 600000 === 0) { slots.push([now(), sure ? e.hr : 0, sure ? e.spo2 : 0]); rev.history++; }
    if (demo === "sos" && ms - demoAt === 1000) begin("sos", 0);
  }
  function live(w) {
    const e = eff(), sure = on >= 10000 && well >= 3000, pos = Math.floor((ms - dark) / 40), from = Math.max(w > pos ? 0 : w, pos - 250), beat = 1500 / (e.hr || 60), points = [];
    for (let i = from; i < pos; i++) { const p = i % beat / beat; points.push(e.finger && e.light ? Math.round((p < .12 ? p / .12 * 90 : p < .4 ? 90 - (p - .12) / .28 * 120 : p < .55 ? -30 + (p - .4) / .15 * 25 : -5 - (p - .55) * 40) * (e.shake ? Math.sin(i) : 1)) : 0); }
    const reason = a ? a.kind : !e.light ? "no_sensor" : !e.finger ? "no_finger" : on < 10000 ? "measuring" : !sure ? "moving" : worry ? LIMITS.find(x => x[1](e))[0] : "ok";
    const state = a ? a.told ? "ALERT" : "POSSIBLE_CONCERN" : reason === "ok" ? "OK" : !e.light ? "UNKNOWN" : worry ? "POSSIBLE_CONCERN" : "CANT_MEASURE", ok = m.people.filter(p => p.ok).length + m.tg.chats.length;
    return { boot, now: now(), clock: clock(), zone, demo, name: m.wearer, state, reason, since: now() - 60, finger: !!e.finger && !!e.light, progress: Math.min(100, Math.floor(on / 100)), hr: on >= 4000 ? e.hr : 0, spo2: on >= 6000 ? e.spo2 : 0, sure, sqi: sure ? 82 : 20,
      ask: a && !a.told ? Math.ceil((a.until - ms) / 1000) : 0, ...(a ? { alert: { id: a.id, kind: a.kind, t: a.t, told: a.told, sent: a.sent, hr: a.hr, spo2: a.spo2, by: a.by } } : {}), ...(last ? { last } : {}), net: net(), why, address: linked ? "192.168.1.23" : "", ready: ok, test,
      light: !!e.light, motion: !!e.motion, screen: !!e.screen, battery: e.battery, ...(knock ? { knock } : {}), revLog: rev.log + (demo ? 1000 : 0), revHistory: rev.history + (demo ? 1000 : 0), revSettings: rev.settings, wave: pos, points };
  }
  // A week of made-up readings and events, only shown while the demo runs
  const week = () => Array.from({ length: 1008 }, (_, i) => { const t = now() - (1007 - i) * 600, h = (t / 3600 + 4) % 24, quiet = h > 1 && h < 6; return i % 144 > 50 && i % 144 < 59 ? [t, 0, 0] : [t, Math.round(68 + 9 * Math.sin((h - 9) / 24 * 6.28) + 4 * Math.sin(i * 1.7) + (quiet ? -5 : 0)), 96.5 + Math.sin(i / 9) + (i % 97 === 0 ? -3 : 0)]; });
  const story = () => { const t = now(), row = (ago, kind, more) => ({ t: t - ago, kind, how: "", who: "", told: 0, sent: 0, end: 0, hr: 0, spo2: 0, ...more }); return [row(150000, "phone_ok", { who: "Sara" }), row(95000, "fall", { how: "pressed", end: 6 }), row(88000, "spo2_low", { how: "recovered", told: 45, sent: 46, end: 400, spo2: 89 }), row(9000, "boot"), row(5400, "fall", { how: "answered", who: "Sara", told: 10, sent: 11, end: 50 }), ...log.filter(x => x.t > offset)]; };
  const fail = (code, error) => ({ code, type: "application/json", body: Buffer.from(JSON.stringify({ error })) }), yes = x => ({ code: 200, type: "application/json", body: Buffer.from(JSON.stringify(x === undefined ? { ok: true } : x)) });

  function handle(method, path, query, raw) {
    if (method === "GET") {
      if (path === "/api/live") return yes(live(+new URLSearchParams(query).get("w") || 0));
      if (path === "/api/settings") return yes({ wearer: m.wearer, phone: m.phone, people: m.people, silent: m.silent, daily: m.daily, topic: "pp-k7mq-4xwd-r9tn", wifi: m.wifi, wifiName: "PurePulse-AB12", telegram: { state: m.tg.state, bot: m.tg.bot, code: m.tg.code, chats: m.tg.chats } });
      if (path === "/api/log") return yes(demo ? story() : log.map(({ ...x }) => x));
      if (path === "/api/history") { const list = demo ? week() : slots.slice(-1008), b = Buffer.alloc(list.length * 12); list.forEach(([t, hr, o], i) => { b.writeUInt32LE(t, i * 12); b[i * 12 + 4] = hr; b[i * 12 + 5] = hr && hr - 5; b[i * 12 + 6] = hr && hr + 7; b[i * 12 + 7] = o * 2; b[i * 12 + 8] = o && o * 2 - 2; b[i * 12 + 9] = hr ? 80 : 0; }); return { code: 200, type: "application/octet-stream", body: b }; }
      if (path === "/api/scan") { if (!scan) scan = ms + 1500; if (ms < scan) return yes({ busy: true, list: [] }); scan = 0; return yes({ busy: false, list: NETS.map(({ pass, ...x }) => x) }); }
      return fail(404, "not found");
    }
    let b; try { b = JSON.parse(raw.toString() || "{}"); } catch { return fail(400, "that was not readable"); }
    if (path === "/api/time") { const was = now(); offset = b.t - Math.floor(ms / 1000); zone = b.zone; const by = now() - was; if (by > 1e6) for (const x of [...log, a, last, knock]) if (x) { x.t += by; if (x === last) x.end += by; if (x === a && x.told) { x.told += by; if (x.sent) x.sent += by; } } rev.log++; return yes(); }
    if (path === "/api/settings") {
      if (b.people && b.people.length > 6) return fail(400, "at most 6 people"); if (b.wearer !== undefined && b.wearer.length > 20) return fail(400, "the name is too long"); if (b.phone && !/^\+?[\d ()-]{5,20}$/.test(b.phone)) return fail(400, "a phone number has only digits");
      if (b.phone) b.phone = b.phone.replace(/[^\d+]/g, ""); if (b.people) b.people = b.people.map(p => ({ name: p.name, ok: (m.people.find(x => x.name === p.name) || {}).ok || 0 })); for (const k of ["wearer", "phone", "people", "silent", "daily"]) if (b[k] !== undefined) m[k] = b[k]; rev.settings++; return yes();
    }
    if (path === "/api/wifi") { if (b.pass && b.pass.length < 8) return fail(400, "a WiFi password has 8 to 63 letters"); m.wifi = b.ssid; linked = false; why = ""; join = b.ssid ? { ...b, at: ms + 3000 } : null; rev.settings++; return yes(); }
    if (path === "/api/telegram") { if (b.token && !/^\w{5,}:.{20,}$/.test(b.token)) return fail(400, "that does not look like a bot token"); m.tg = b.token ? { ...m.tg, state: 1, token: b.token, at: ms + 1500 } : { state: 0, bot: "", code: "r9tn", chats: [] }; rev.settings++; return yes(); }
    if (path === "/api/test") { if (demo) return fail(409, "not while the demo runs"); if (net() !== 3) return fail(409, "the watch has no internet yet"); test = 1; testAt = ms + 1000; return yes(); }
    if (path === "/api/answer") { if (!a || b.id && b.id !== a.id) return fail(409, "that alert is already closed"); finish("answered", b.who); return yes(); }
    if (path === "/api/sos") { if (!a || !a.told) { if (a) finish("pressed"); begin("sos", 0, b.who || ""); } return yes(); }
    if (path === "/api/buzz") { buzz++; return yes(); }
    if (path === "/api/demo") { if (a) finish("recovered"); last = null; demo = b.play === "stop" ? "" : b.play; demoAt = ms - ms % 100; on = Math.max(on, 10000); return yes(); }
    if (path === "/api/press") { if (!demo) return fail(403, "only in the demo"); if (a) finish(a.told ? "wearer" : "pressed"); if (demo === "fall") demo = "normal"; return yes(); }
    if (path === "/api/clear") { Object.assign(m, { wearer: "Mum", phone: "", people: [] }); log = []; slots = []; last = a = null; rev.settings++; rev.log++; rev.history++; return yes(); }
    return fail(404, "not found");
  }
  function set(k, v) {
    if (k === "tap") { const p = m.people[v]; if (a && a.told) finish("answered", p.name); else { p.ok = now(); note("phone_ok", { who: p.name }); rev.settings++; } }
    else if (k === "join") { m.tg.chats.push("Rosa"); rev.settings++; } else if (k === "restart") { offset += Math.floor(ms / 1000); ms = dark = 0; boot++; rev.log = rev.settings = rev.history = 1; note("boot"); } else s[k] = v;
  }
  return { step, handle, set, buzzes: () => buzz };
}

const compile = () => "mock";
async function start(_, port = 0, realtime = true) {
  const w = watch(); let silent = false, paused = false, last = Date.now(); const run = async s => { for (let i = Math.round(s * 10); i > 0; i--) w.step(); }, page = build();
  const server = http.createServer(async (req, res) => {
    if (silent) return req.destroy();
    const [p, q] = req.url.split("?"), parts = []; for await (const c of req) parts.push(c);
    if (p === "/") { res.writeHead(200, { "Content-Type": "text/html; charset=utf-8", "Content-Encoding": "gzip", "Content-Security-Policy": page.rules }); return res.end(page.packed); }
    if (req.method === "POST" && !req.headers["x-purepulse"]) { res.writeHead(403); return res.end("{}"); }
    const r = w.handle(req.method, p, q || "", Buffer.concat(parts)); res.writeHead(r.code, { "Content-Type": r.type, "Cache-Control": "no-store" }); res.end(r.body);
  });
  await new Promise(r => server.listen(port, "127.0.0.1", r));
  const timer = realtime && setInterval(() => { const n = Math.floor((Date.now() - last) / 100); last += n * 100; if (!paused) for (let i = 0; i < n; i++) w.step(); }, 50);
  return { url: `http://127.0.0.1:${server.address().port}/`, run, set: async (k, v) => w.set(k, +v), silence: v => { silent = v; if (v) server.closeAllConnections(); }, freeze: v => { paused = v; },
    api: async (p, body) => { const r = w.handle(body ? "POST" : "GET", ...p.split("?").concat("").slice(0, 2), Buffer.from(body ? JSON.stringify(body) : "")); return { ...r, json: /json/.test(r.type) ? JSON.parse(r.body) : null }; },
    stop: () => { clearInterval(timer); server.close(); server.closeAllConnections(); } };
}
module.exports = { compile, start };
if (require.main === module) start(compile(), +process.argv[2] || 8080).then(s => console.log("Pretend watch: " + s.url + "   (Ctrl+C to stop)"));
