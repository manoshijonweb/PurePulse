// The watch on this PC: its real code and the real page, with made-up sensors, WiFi and internet.
//   node tests/sim.js        then open http://localhost:8080
// set(key, number): hr, spo2, finger, shake, fall (1 falls, 0 gets up and walks), light, motion, screen, battery, button (1 held, 0 let go), internet 0/1,
// tap i (person i taps their name in the message), join 1 (somebody opens the Telegram link), restart 1. The WiFi is called Home, its password sunflower24
const http = require("http"), path = require("path"), fs = require("fs"), os = require("os"), { spawn, execFileSync } = require("child_process");
const { build } = require("../tools/build_page.js");
const root = path.join(__dirname, "..");

function compile(out = path.join(os.tmpdir(), "purepulse_sim.exe")) {
  const json = [process.env.ARDUINOJSON, ...["OneDrive/Documents", "Documents", ""].map(d => path.join(os.homedir(), d, "Arduino/libraries/ArduinoJson/src"))].find(p => p && fs.existsSync(p));
  if (!json) throw new Error("ArduinoJson not found. Install it in the Arduino IDE, or set ARDUINOJSON to its src folder.");
  execFileSync("clang++", ["-std=c++17", "-O2", "-D_CRT_SECURE_NO_WARNINGS", "-I", json, path.join(root, "tests/sim.cpp"), "-o", out], { stdio: "inherit" });
  return out;
}

async function start(exe, port = 0, realtime = true) {
  const proc = spawn(exe), waiting = []; let buf = Buffer.alloc(0), silent = false, paused = false;
  proc.stdout.on("data", d => {
    buf = Buffer.concat([buf, d]);
    for (;;) { const e = buf.indexOf(10); if (e < 0) return; const [code, type, n] = buf.toString("latin1", 0, e).split(" "); if (buf.length < e + 1 + +n) return; waiting.shift()({ code: +code, type, body: buf.subarray(e + 1, e + 1 + +n) }); buf = buf.subarray(e + 1 + +n); }
  });
  const say = (line, body) => new Promise(done => { waiting.push(done); proc.stdin.write(line + "\n"); if (body && body.length) proc.stdin.write(body); });
  const page = build();
  const server = http.createServer(async (req, res) => {
    if (silent) { req.destroy(); return; }
    const [p, q] = req.url.split("?");
    if (p === "/") { res.writeHead(200, { "Content-Type": "text/html; charset=utf-8", "Content-Encoding": "gzip", "Content-Security-Policy": page.rules }); return res.end(page.packed); }
    const parts = []; for await (const c of req) parts.push(c); const body = Buffer.concat(parts);
    if (req.method === "POST" && !req.headers["x-purepulse"]) { res.writeHead(403); return res.end("{}"); }
    const r = await say(`${req.method} ${p} ${q || "-"} ${body.length}`, body); res.writeHead(r.code, { "Content-Type": r.type, "Cache-Control": "no-store" }); res.end(r.body);
  });
  await new Promise(r => server.listen(port, "127.0.0.1", r));
  let last = Date.now(); const timer = realtime && setInterval(() => { const n = Math.floor((Date.now() - last) / 10) * 10; last += n; if (!paused) say("RUN " + n); }, 50);
  return { url: `http://127.0.0.1:${server.address().port}/`, run: s => say("RUN " + Math.round(s * 1000)), set: (k, v) => say(`SET ${k} ${v}`), silence: v => { silent = v; if (v) server.closeAllConnections(); }, freeze: v => { paused = v; },
    pushes: async () => JSON.parse((await say("PUSHES")).body),
    api: async (p, body) => { const b = Buffer.from(body ? JSON.stringify(body) : ""), [path, query] = p.split("?"); const r = await say(`${body ? "POST" : "GET"} ${path} ${query || "-"} ${b.length}`, b); return { ...r, json: r.type === "application/json" ? JSON.parse(r.body) : null }; },
    stop: () => { clearInterval(timer); server.close(); server.closeAllConnections(); proc.stdin.end(); } };
}
module.exports = { compile, start };
if (require.main === module) start(compile(), +process.argv[2] || 8080).then(s => console.log("PurePulse simulator: " + s.url + "   (Ctrl+C to stop)"));
