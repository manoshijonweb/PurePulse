// Packs web/ into one compressed page inside the sketch: PurePulse_C3/web_page.h
// Run after every change in web/:   node tools/build_page.js
const fs = require("fs"), path = require("path"), crypto = require("crypto"), vm = require("vm"), pack = require("./pack.js");
const root = path.join(__dirname, ".."), read = f => fs.readFileSync(path.join(root, "web", f), "utf8").replace(/\r\n/g, "\n");

// Shrinking takes out comments, line starts and the spaces beside signs, nothing else: names and words stay.
// Text in quotes, templates and patterns is copied as it is. The result must still be a valid script, and the page test runs on it.
const COMMENT = "\\/\\*(?:(?!\\*\\/)[\\s\\S])*\\*\\/", SIGN = /[(){}[\]=<>!&|?:;,*%^~]/;
function shrinkScript(s) {
  let out = "", i = 0; const depth = [];                         // depth: open brackets of each ${ } we are in
  const quoted = q => { let j = i + 1; while (s[j] !== q) j += s[j] === "\\" ? 2 : 1; out += s.slice(i, j + 1); i = j + 1; };
  const template = () => { let j = i; for (;; j++) { if (s[j] === "\\") j++; else if (s[j] === "`") { depth.pop(); break; } else if (s[j] === "$" && s[j + 1] === "{") { j++; depth.push(0); break; } } out += s.slice(i, j + 1).replace(/\n[ \t]+/g, "\n"); i = j + 1; };
  while (i < s.length) {
    const c = s[i], before = out[out.length - 1] || "\n";
    if (c === "/" && s[i + 1] === "/") { while (i < s.length && s[i] !== "\n") i++; }
    else if (c === "/" && s[i + 1] === "*") i = s.indexOf("*/", i) + 2;
    else if (c === "/" && /[(,=:[!&|?{};\n]/.test(before)) { let j = i + 1, set = false; for (; set || s[j] !== "/"; j++) { if (s[j] === "\\") j++; else if (s[j] === "[") set = true; else if (s[j] === "]") set = false; } out += s.slice(i, j + 1); i = j + 1; }
    else if (c === '"' || c === "'") quoted(c);
    else if (c === "`") { out += c; i++; depth.push("t"); template(); }
    else if (depth.length && c === "{") { depth[depth.length - 1]++; out += c; i++; }
    else if (depth.length && c === "}") { out += c; i++; if (depth[depth.length - 1] === 0) { depth.pop(); template(); } else depth[depth.length - 1]--; }
    else if (/\s/.test(c)) { let j = i, line = false; for (; j < s.length && /\s/.test(s[j]); j++) line = line || s[j] === "\n"; if (line) { if (!/[\n;{(,=?:&|[]/.test(before)) out += "\n"; } else if (!SIGN.test(before) && !(j < s.length && SIGN.test(s[j]))) out += " "; i = j; }
    else { out += c; i++; }
  }
  out = out.replace(/ +\n/g, "\n"); new vm.Script(out); return out;
}
const shrinkStyle = s => s.replace(new RegExp(COMMENT, "g"), "").replace(/\s+/g, " ").replace(/ ?([{};,]) ?/g, "$1").replace(/: /g, ":").replace(/;}/g, "}").trim();
const shrinkPage = s => s.replace(/<!--[\s\S]*?-->/g, "").replace(/^[ \t]+/gm, "").replace(/\n{2,}/g, "\n");

let last;                                                        // the same page is packed only once
function build() {
  let html = shrinkPage(read("index.html")); const scripts = [];
  html = html.replace(/<script src="([^"]+)"><\/script>\n/g, (_, f) => { scripts.push(read(f)); return ""; });
  const code = shrinkScript(scripts.join("\n")); if (/<\/script|<!--/i.test(code)) throw new Error("a script contains </script or <!--");
  html = html.replace('<link rel="stylesheet" href="app.css">', () => `<style>${shrinkStyle(read("app.css"))}</style>`)
    .replace('href="logo.svg"', () => `href="data:image/svg+xml,${read("logo.svg").trim().replace(/\n/g, "").replace(/"/g, "'").replace(/[#%<>]/g, encodeURIComponent)}"`)
    .replace("</body>", () => `<script>${code}</script>\n</body>`);
  // The browser runs this one script and nothing else, even if odd text got into the page
  const rules = `default-src 'none'; script-src 'sha256-${crypto.createHash("sha256").update(code).digest("base64")}'; style-src 'unsafe-inline'; img-src data:; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'`;
  if (last && last.html === html) return last;
  const packed = pack(Buffer.from(html)), tag = `"${crypto.createHash("sha256").update(html).digest("hex").slice(0, 12)}"`;
  return last = { html, rules, packed, tag };
}
module.exports = { build };

if (require.main === module) {
  const { html, rules, packed, tag } = build(), lines = [], sketch = path.join(root, "PurePulse_C3");
  for (let i = 0; i < packed.length; i += 32) lines.push([...packed.subarray(i, i + 32)].join(","));
  if (fs.existsSync(sketch)) fs.writeFileSync(path.join(sketch, "web_page.h"), `// Made by tools/build_page.js from the files in web/. Do not edit.\n#pragma once\n#include <stdint.h>\nstatic const char PAGE_TAG[] = ${JSON.stringify(tag)};\nstatic const char PAGE_RULES[] = ${JSON.stringify(rules)};\nstatic const uint8_t PAGE[] = {\n${lines.join(",\n")}\n};\n`);
  console.log(`${fs.existsSync(sketch) ? "web_page.h" : "page (no PurePulse_C3 folder here, nothing written)"}: ${(html.length / 1024).toFixed(1)} KB, compressed to ${(packed.length / 1024).toFixed(1)} KB`);
}
