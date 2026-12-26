// Makes the same kind of file as gzip, only about 5% smaller: it tries many ways to write the page as copies of
// earlier text and keeps the cheapest. The normal unpacker checks the result; if anything is off, plain gzip is used.
const zlib = require("zlib");
const table = (n, base, extra) => Array.from({ length: n }, () => { const e = extra(), b = base; base += 1 << e; return [b, e]; });
let k = 0; const LENS = table(28, 3, () => { const e = k < 8 ? 0 : (k >> 2) - 1; k++; return e; }).concat([[258, 0]]);
k = 0; const DISTS = table(30, 1, () => { const e = k < 4 ? 0 : (k >> 1) - 1; k++; return e; });
const code = (list, v) => { let i = list.length - 1; while (list[i][0] > v) i--; return i; };
const lenCode = Array.from({ length: 259 }, (_, l) => l < 3 ? 0 : code(LENS, l)), distCode = new Uint8Array(32769).map((_, d) => d ? code(DISTS, d) : 0);

/* Code lengths of a Huffman tree, no longer than max */
function lengths(freq, max) {
  for (let f = freq.map(x => x); ; f = f.map(x => x && (x >> 1) + 1)) {
    const out = freq.map(() => 0); let heap = f.map((w, i) => ({ w, i })).filter(x => x.w);
    if (heap.length < 2) { heap.forEach(x => { out[x.i] = 1; }); return out; }
    while (heap.length > 1) { heap.sort((a, b) => a.w - b.w); const [a, b] = heap.splice(0, 2); heap.push({ w: a.w + b.w, a, b }); }
    (function walk(n, d) { if (n.a) { walk(n.a, d + 1); walk(n.b, d + 1); } else out[n.i] = d; })(heap[0], 0);
    if (Math.max(...out) <= max) return out;
  }
}
function codes(len) { const out = []; let c = 0; for (let b = 1; b < 16; b++) { len.forEach((l, i) => { if (l === b) { let r = 0; for (let j = 0; j < b; j++) r |= (c >> j & 1) << (b - 1 - j); out[i] = r; c++; } }); c <<= 1; } return out; }
const count = steps => { const l = Array(286).fill(0), d = Array(30).fill(0); l[256] = 1; for (const [len, x] of steps) if (x) { l[257 + lenCode[len]]++; d[distCode[x]]++; } else l[len]++; return [l, d]; };
const price = f => { const sum = f.reduce((a, b) => a + b, 0) || 1; return f.map(x => Math.log2(sum / (x || .4))); };
const weight = ([l, d]) => { const p = price(l), q = price(d); return l.reduce((s, x, i) => s + x * (p[i] + (i > 256 ? LENS[i - 257][1] : 0)), 0) + d.reduce((s, x, i) => s + x * (q[i] + DISTS[i][1]), 0); };

module.exports = function pack(data) {
  const plain = [5, 6, 7, 8, 9].map(memLevel => zlib.gzipSync(data, { level: 9, memLevel })).sort((a, b) => a.length - b.length)[0], n = data.length;
  try {
    // For every place: the nearest earlier text for each length of copy
    const seen = new Map(), near = Array.from({ length: n }, (_, i) => {
      const found = [], key = data[i] | data[i + 1] << 8 | data[i + 2] << 16, before = seen.get(key) || []; if (!before.length) seen.set(key, before);
      for (let j = before.length - 1, best = 2; j >= 0 && i - before[j] <= 32768 && best < 258; j--) { let l = 0; while (l < 258 && i + l < n && data[before[j] + l] === data[i + l]) l++; if (l > best) { found.push([l, i - before[j]]); best = l; } }
      before.push(i); return found;
    });
    function cheapest(a, b, [pl, pd]) {                          // the cheapest way through one block for these prices
      const cost = new Float64Array(b - a + 1).fill(Infinity), how = []; cost[0] = 0;
      for (let i = a; i < b; i++) {
        const c = cost[i - a], put = (l, x, w) => { if (w < cost[i - a + l]) { cost[i - a + l] = w; how[i - a + l] = [l, x]; } }; put(1, 0, c + pl[data[i]]); let l = 3;
        for (const [m, x] of near[i]) { const w = c + pd[distCode[x]] + DISTS[distCode[x]][1]; for (; l <= m && i + l <= b; l++) put(l, x, w + pl[257 + lenCode[l]] + LENS[lenCode[l]][1]); }
      }
      const steps = []; for (let i = b - a; i > 0; i -= steps[steps.length - 1][2]) { const [l, x] = how[i]; steps.push(x ? [l, x, l] : [data[a + i - 1], 0, 1]); } return steps.reverse();
    }
    const refine = (a, b, prices, times) => { let best, low = Infinity; for (let r = 0; r < times; r++) { const steps = cheapest(a, b, prices), f = count(steps), w = weight(f); if (w < low) { low = w; best = steps; } prices = f.map(price); } return best; };
    // Where the kind of text changes (style, languages, script) a new block with its own codes is worth its header
    const all = refine(0, n, [Array(286).fill(7), Array(30).fill(5)], 4), GRID = 512, parts = []; let at = 0;
    for (const s of all) { (parts[Math.floor(at / GRID)] ||= []).push(s); at += s[2]; }
    const cells = Array.from({ length: Math.ceil(n / GRID) }, (_, i) => count(parts[i] || [])), low = [0], from = [0];
    for (let j = 1; j <= cells.length; j++) { const sum = [Array(286).fill(0), Array(30).fill(0)]; low[j] = Infinity; for (let i = j - 1; i >= 0; i--) { cells[i].forEach((c, t) => c.forEach((x, s) => { sum[t][s] += x; })); const w = low[i] + weight(sum) + 620; if (w < low[j]) { low[j] = w; from[j] = i; } } }
    const cuts = [n]; for (let j = from[cells.length]; j > 0; j = from[j]) cuts.unshift(j * GRID); cuts.unshift(0);

    const out = []; let acc = 0, bits = 0; const write = (v, len) => { for (let i = 0; i < len; i++) { acc |= (v >> i & 1) << bits; if (++bits === 8) { out.push(acc); acc = bits = 0; } } };
    for (let c = 1; c < cuts.length; c++) {
      const steps = refine(cuts[c - 1], cuts[c], count(all).map(price), 15), [fl, fd] = count(steps), ll = lengths(fl, 15), dl = lengths(fd, 15); if (!Math.max(...dl)) dl[0] = 1;
      const trim = (a, min) => { let m = a.length; while (m > min && !a[m - 1]) m--; return a.slice(0, m); }, L = trim(ll, 257), D = trim(dl, 1), both = [...L, ...D], runs = [];
      for (let i = 0; i < both.length;) {
        const v = both[i]; let r = 1; while (both[i + r] === v) r++; i += r;
        if (v) { runs.push([v, 0, 0]); r--; while (r > 2) { const t = Math.min(6, r); runs.push([16, t - 3, 2]); r -= t; } } else while (r > 2) { const t = Math.min(138, r); runs.push(t < 11 ? [17, t - 3, 3] : [18, t - 11, 7]); r -= t; }
        while (r-- > 0) runs.push([v, 0, 0]);
      }
      const fc = Array(19).fill(0); runs.forEach(x => fc[x[0]]++); const cl = lengths(fc, 7), cc = codes(cl), order = trim([16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15].map(i => cl[i]), 4);
      write(c === cuts.length - 1 ? 1 : 0, 1); write(2, 2); write(L.length - 257, 5); write(D.length - 1, 5); write(order.length - 4, 4); order.forEach(x => write(x, 3)); runs.forEach(([s, v, e]) => { write(cc[s], cl[s]); write(v, e); });
      const lc = codes(ll), dc = codes(dl);
      for (const [l, x] of steps) if (!x) write(lc[l], ll[l]); else { const a = lenCode[l], b = distCode[x]; write(lc[257 + a], ll[257 + a]); write(l - LENS[a][0], LENS[a][1]); write(dc[b], dl[b]); write(x - DISTS[b][0], DISTS[b][1]); }
      write(lc[256], ll[256]);
    }
    if (bits) out.push(acc);
    const tight = Buffer.concat([plain.subarray(0, 10), Buffer.from(out), plain.subarray(-8)]);          // same start and check sum as plain gzip
    if (tight.length < plain.length && zlib.gunzipSync(tight).equals(data)) return tight;
  } catch (e) { /* plain gzip is always right */ }
  return plain;
};
