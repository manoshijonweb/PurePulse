// Pulse and oxygen from the MAX30102's red and infrared light, and how far the
// numbers can be trusted. No Arduino code in here, so it can be tested on a PC.
#pragma once
#include <math.h>
#include <stdint.h>
#include <algorithm>
#include "light.h"

struct PpgReading {
  bool  finger = false;
  bool  hrOk = false, spo2Ok = false;    // clear enough to use for alerts
  float hr = 0, spo2 = 0;                // 0 if there is none. Without Ok: a first or unclear estimate
  float sqi = 0;                         // 0 to 100, 60 and more = clear, 0 = still measuring
  float pi = 0;                          // size of the pulse, in percent of the light
  float strength = 0, rhythm = 0, contact = 0, still = 0;   // the parts of sqi, 0 to 1
  int   progress = 0;                    // percent of the way to the first number
};

struct Ppg {
  static const int EVERY = 250;          // call analyze this often, in ms
  static const int WIN = 300;            // looks at the last 6 s at most, 50 values a second
  static const int LAG_MIN = 15, LAG_MAX = 86;             // 200 to 35 BPM
  static const int WAVE = 256;           // trace for the page, 25 values a second
  static constexpr float FINGER = 9000;  // infrared level with a finger, at resting brightness. Without: about 600
  static constexpr float CLEAR = 60;     // sqi

  PpgReading now;
  uint32_t   wavePos = 0;
  float      level = 0;                  // infrared
  Lamp       lamp;                       // the brightness the LEDs should have

  // One pair from the sensor, 100 a second
  void push(float red, float ir) {
    float v[2] = {red, ir};
    if(jump) relight(v);
    level = v[1];
    bool on = level > FINGER * lamp.ir / Lamp::REST;
    if(on) away = 0; else if(touch && ++away > 30) lose();
    if(on && !touch) land(v);
    if(!touch) { if(++idle == 300) lamp.rest(); }          // a finger that comes back soon finds its brightness
    else collect(v, red, ir);
    if((++tick & 3) == 0) { wave[wavePos % WAVE] = touch && landed ? (int8_t)(100 * smooth / std::max({top, topBefore, size(smooth)})) : 0; wavePos++; }
  }

  // The sensor is gone
  void restart() { lose(); lamp.rest(); level = 0; trusted = 0; now = PpgReading(); }

  // Every quarter of a second. moving: 0 = still, 1 = a lot
  void analyze(float moving) {
    PpgReading r;
    r.finger = touch; r.still = 1 - unit(moving);
    if(trusted > 0) trusted--;
    if(!touch) { now = r; return; }

    static int16_t x[WIN], y[WIN];
    auto take = [&](int n) { for(int i = 0; i < n; i++) { uint32_t p = (total - n + i) % WIN; x[i] = sig[1][p]; y[i] = sig[0][p]; } };
    int n = filled; take(n);
    int from = calm(x, n);
    if(r.still < 0.5f) stirred = total; else from = std::max(from, n - (int)std::min<uint32_t>(n, total - stirred));
    n -= from;
    Find f;
    if(n >= 70) {
      f = find(x + from, y + from, n);
      int less = n < 150 ? n - 25 : n / 2;                 // the finger may still have been settling at the start
      if(!f.agree && !f.uneven && less >= 70) { take(less); Find g = find(x, y, less); if(g.agree || f.hr <= 0) f = g; }
    }
    judge(r, f);
    if(r.hr > 0) first = true;
    r.progress = first ? 100 : std::min(99, since * 100 / 230);
    now = r;
  }

  // The usual curve for this sensor. Not calibrated for this build.
  static float saturation(float R) {
    if(R < 0.337f) return 100;
    float s = -45.060f * R * R + 30.354f * R + 94.845f;
    return s > 100 ? 100 : s < 60 ? 60 : s;
  }

  int waveAt(uint32_t p) const { return wave[p % WAVE]; }

private:
  // The middle one of the last five, so one odd value does not show
  struct Middle {
    float v[5]; int n = 0, at = 0;
    void clear() { n = at = 0; }
    float add(float x) { v[at] = x; at = (at + 1) % 5; if(n < 5) n++; float s[5]; std::copy(v, v + n, s); std::sort(s, s + n); return n & 1 ? s[n / 2] : 0.5f * (s[n / 2] + s[n / 2 - 1]); }
  };
  // What one stretch of the signal says
  struct Find { bool agree = false, uneven = false; int n = 0; float hr = 0, match = 0, same = 0, rms = 0, contact = 0, spo2 = 0, off = 9; };

  int32_t  ring[2][16] = {}, fresh[2] = {}, stale[2] = {};           // red and infrared: the last 0.16 s and the sums of its two halves
  int16_t  sig[2][WIN];
  int8_t   wave[WAVE] = {};
  float    last[2] = {}, before[2] = {};
  uint32_t total = 0, stirred = 0, tick = 0;
  int      filled = 0, since = 0, at = 0, away = 0, idle = 0, jump = 0, steady = 0, leaps = 0;
  int      trusted = 0;                                    // counted down for 20 s after a clear number
  bool     touch = false, landed = false, first = false;
  int32_t  smooth = 0, top = 1, topBefore = 1, topFor = 0;
  float    lastHr = 0, lastSp = 0, hrBefore = 0;
  Middle   hrs, sats;

  static float   unit(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
  static int32_t size(int32_t v) { return v < 0 ? -v : v; }
  static int32_t within(int32_t v, int32_t most) { return v > most ? most : v < -most ? -most : v; }

  void land(const float* v) {
    touch = true; landed = first = false; since = idle = filled = away = at = steady = 0; stirred = total;
    for(int c = 0; c < 2; c++) { for(int32_t& q : ring[c]) q = (int32_t)v[c]; fresh[c] = stale[c] = 8 * (int32_t)v[c]; }
    smooth = topFor = 0; top = topBefore = 1;
  }
  void lose() { touch = landed = false; jump = idle = filled = steady = leaps = 0; hrs.clear(); sats.clear(); }

  // Keeps the change of the light within a twelfth of a second, in 0.001 % of the light. This takes away the resting
  // light and slow changes, and a new finger or brightness is forgotten after 0.16 s.
  void collect(const float* v, float red, float ir) {
    if(since < 60000) since++;
    int32_t d[2];
    for(int c = 0; c < 2; c++) {
      int32_t in = (int32_t)v[c], &mid = ring[c][(at + 8) & 15], &out = ring[c][at];
      fresh[c] += in - mid; stale[c] += mid - out; out = in; last[c] = v[c];
      int32_t sum = fresh[c] + stale[c];
      d[c] = sum > 0 ? within((int32_t)((int64_t)(fresh[c] - stale[c]) * 200000 / sum), 30000) : 0;
    }
    at = (at + 1) & 15;
    if(!landed) {                                          // wait until the finger has stopped moving
      if(since < 16 || (std::max(size(d[0]), size(d[1])) > 5000 && since < 60)) return;
      landed = true;
      if(lamp.landed(red, ir)) jump = 1;
    } else if(!jump && lamp.watch(red, ir)) jump = 1;
    if(tick & 1) return;

    for(int c = 0; c < 2; c++) sig[c][total % WIN] = (int16_t)d[c];
    total++; if(filled < WIN) filled++;
    smooth = smooth * 24 / 25 - d[1];                      // the picture adds the changes up again. Flipped: more blood, less light
    top = std::max(top, size(smooth));
    if(++topFor >= 80) { topFor = 0; topBefore = top; top = 200; }
    if(filled == 25) { smooth = topFor = 0; top = topBefore = 200; }                     // the landing itself would make the pulse look flat
  }

  // The LEDs get a new brightness: from some pair on, the light is a fixed number of times stronger. The pairs in
  // between are left out (old ones still in the sensor, up to two mixed), then what was collected is scaled.
  void relight(float* v) {
    if(jump == 1) { before[0] = last[0]; before[1] = last[1]; }
    bool seen = fabsf(v[0] - before[0]) > 0.08f * before[0] || fabsf(v[1] - before[1]) > 0.08f * before[1];
    if(jump < 100 && !seen) { if(++jump > 12) jump = 0; return; }
    jump = jump < 100 ? 100 : jump + 1;
    if(jump < 102) { v[0] = before[0]; v[1] = before[1]; return; }
    for(int c = 0; c < 2; c++) {
      float k = v[c] / (before[c] + 1); fresh[c] = stale[c] = 0;
      for(int i = 0; i < 16; i++) { int32_t& q = ring[c][(at + i) & 15]; q = (int32_t)(q * k); (i < 8 ? stale : fresh)[c] += q; }
    }
    jump = 0;
  }

  // Where the signal starts to be useful: after the last jolt, which is much bigger than any pulse
  static int calm(const int16_t* x, int n) {
    const int P = 12; int k = n / P; int16_t peak[WIN / P], s[WIN / P];
    if(k < 3) return 0;
    for(int j = 0; j < k; j++) { int m = 0; for(int i = n - (k - j) * P, e = i + P; i < e; i++) m = std::max(m, (int)size(x[i])); s[j] = peak[j] = m; }
    std::sort(s, s + k);
    for(int j = k - 1; j >= 0; j--) if(2 * peak[j] > 5 * s[k - 1 - k / 8]) return n - (k - j - 1) * P;
    return n % P;                                          // the few before the first piece were not looked at
  }

  // Takes away what is left of slow changes: the mean, a slope and a bend
  static void flatten(int16_t* x, int n) {
    int64_t a = 0, b = 0, c = 0; int32_t mid = (n * n - 1) / 3;                          // t runs from 1 - n to n - 1 in steps of 2
    for(int i = 0; i < n; i++) { int32_t t = 2 * i - n + 1; a += x[i]; b += x[i] * t; c += (int64_t)x[i] * (t * t - mid); }
    float tt = n * (n * (float)n - 1) / 3, A = (float)a / n, B = b / tt, C = c / (tt * 4 * (n * (float)n - 4) / 15), t = 1 - n;
    int64_t p = (int64_t)((A + B * t + C * (t * t - mid)) * 65536), d = (int64_t)((2 * B + 4 * C * (t + 1)) * 65536), e = (int64_t)(8 * C * 65536);
    for(int i = 0; i < n; i++) { x[i] = (int16_t)within(x[i] - (int32_t)(p >> 16), 32000); p += d; d += e; }
  }
  static int32_t shrink(int16_t* x, int n) {               // to at most 2000, so that sums of products fit in 32 bits
    int32_t most = 1; for(int i = 0; i < n; i++) most = std::max(most, size(x[i]));
    for(int i = 0; i < n; i++) x[i] = (int16_t)(x[i] * 2000 / most);
    return most;
  }

  // x: infrared, y: red. Both are changed
  static Find find(int16_t* x, int16_t* y, int n) {
    Find r; r.n = n;
    int32_t sum = 0, lo = 0, hi = 0;                       // how much the resting light wandered: the sensor shifting on the finger
    for(int i = 0; i < n; i++) { sum += x[i]; if(i % 25 == 24) { lo = std::min(lo, sum); hi = std::max(hi, sum); } }
    r.contact = unit(1 - (hi - lo) / 60000.0f);            // 0.15 of the light
    flatten(x, n); flatten(y, n);
    int32_t topX = shrink(x, n), topY = shrink(y, n);

    // Red against infrared, in pieces of half a second: how much they differ tells how far the result may be off
    const int P = 25; int k = n / P; float xx[WIN / P], xy[WIN / P], X = 1, XY = 0, Y = 1, v = 0;
    for(int j = 0; j < k; j++) {
      int32_t a = 0, b = 0, c = 0;
      for(int i = n - (k - j) * P, e = i + P; i < e; i++) { a += x[i] * x[i]; b += x[i] * y[i]; c += y[i] * y[i]; }
      xx[j] = a; xy[j] = b; X += a; XY += b; Y += c;
    }
    float R = XY / X, scale = (float)topY / topX;
    for(int j = 0; j < k; j++) { float e = xy[j] - R * xx[j]; v += e * e; }
    float sd = sqrtf(v * k / (k - 1)) / X * scale;
    r.same = XY / sqrtf(X * Y); r.rms = sqrtf(X / (k * P)) * topX / 2000;

    // Noise in the infrared makes the plain slope R too small, which would hide low oxygen. This one allows for the
    // same noise in both. How far the two are apart is part of the possible error
    Y *= scale * scale; XY *= scale; R *= scale;
    float t = Y - X, S = XY > 0 ? (t + sqrtf(t * t + 4 * XY * XY)) / (2 * XY) : 0;
    if(S > 0.2f && S < 1.8f && r.same > 0.7f) { r.spo2 = saturation(S); r.off = sd * std::max(10.0f, 90.12f * S - 30.354f) + fabsf(saturation(R) - r.spo2); }

    // Two ways to find the pulse. When they agree, it is hardly ever wrong, even in a short stretch. An irregular
    // heart has no steady rhythm: then every beat must look like the next, for longer
    int count = 0; float alike = 0, usual = 0, lag = rhythm(x, n, r.match), gap = beats(x, n, alike, usual, count);
    r.agree = lag > 0 && gap > 0 && (fabsf(gap - lag) < 0.1f * lag || (r.match >= 0.75f && fabsf(usual - lag) < 0.06f * lag));       // or one beat was missed
    r.uneven = !r.agree && r.match < 0.7f && alike >= 0.94f && count >= 5 && n >= 250;
    if(r.uneven) r.match = 0.7f;
    if(r.agree || (lag > 0 && r.match >= 0.6f && alike < 0.85f)) r.hr = 3000 / lag;
    else if(alike >= 0.85f && count >= 3) r.hr = 3000 / gap;
    if(r.same < 0.6f || r.hr > 220) r.hr = 0;              // both colours must show the same pulse
    return r;
  }

  // How far it can be trusted, also from what was found before
  void judge(PpgReading& r, const Find& f) {
    r.pi = f.rms * (f.hr > 0 ? 3000 / f.hr : 40) * 0.00009f;
    r.strength = unit((r.pi - 0.05f) / 0.3f); r.rhythm = unit((f.match - 0.3f) / 0.5f); r.contact = f.contact;
    r.sqi = std::min(CLEAR - 1, 100 * (0.25f * r.strength + 0.40f * r.rhythm + 0.15f * r.contact + 0.20f * r.still));
    // While moving, only a pulse that both ways agree on is shown
    steady = f.hr > 0 && (r.still >= 0.5f || f.agree) && fabsf(f.hr - hrBefore) < 0.08f * f.hr ? steady + 1 : 0; hrBefore = f.hr;
    if(!steady) {                                          // a short jolt does not wipe the number away
      hrs.clear(); sats.clear();
      if(trusted > 60) { r.hr = lastHr; r.spo2 = lastSp; } else if(since < 500) r.sqi = 0;
      return;
    }
    bool usual = trusted > 0 && fabsf(f.hr - lastHr) < 0.12f * f.hr;                     // the same as just before a jolt
    bool enough = f.uneven || (f.agree && ((f.match >= 0.7f && f.n >= 150) || (f.match >= 0.5f && (f.n >= 200 || (usual && f.n >= 100)))));
    bool sure = enough && r.still >= 0.5f && f.same > 0.8f && steady >= 2, sureSp = sure && f.off < 1;
    r.hr = hrs.add(f.hr);
    if(f.off < 1) r.spo2 = sats.add(f.spo2); else { sats.clear(); if(f.off < 4) r.spo2 = f.spo2; }          // shaky ones do not mix with the good ones

    // Blood and heart do not change that much in a moment: such a number must stay for 2 s before it counts
    bool leap = sure && trusted > 0 && (fabsf(r.hr - lastHr) > 0.2f * lastHr || (sureSp && lastSp > 0 && fabsf(r.spo2 - lastSp) > 5));
    leaps = leap ? leaps + 1 : 0;
    if(!sure || (leap && leaps < 8)) return;
    r.hrOk = true; r.spo2Ok = sureSp; r.sqi = std::max(CLEAR, 100 * (0.25f * r.strength + 0.40f * r.rhythm + 0.15f * r.contact + 0.20f * r.still));
    if(!trusted) lastSp = 0;
    trusted = 80; lastHr = r.hr; if(sureSp) lastSp = r.spo2;
  }

  // The beats one by one: the light falls quickly when the blood arrives. Returns the mean time between them.
  // alike: how much each looks like the next, 1 = the same. usual: the middle one of the times. m: how many beats
  static float beats(const int16_t* x, int n, float& alike, float& usual, int& m) {
    const int P = 25; int k = n / P, at[WIN / 14 + 2], time[WIN / 14 + 2]; int16_t deep[WIN / P]; m = 0;
    for(int j = 0; j < k; j++) { int v = 0; for(int i = n - (k - j) * P, e = i + P; i < e; i++) v = std::max(v, -x[i]); deep[j] = v; }
    std::sort(deep, deep + k);
    int limit = deep[k - 1 - k / 4] / 2;
    for(int i = 1; i + 1 < n; i++) {
      if(-x[i] < limit || x[i] > x[i - 1] || x[i] >= x[i + 1]) continue;
      if(m && i - at[m - 1] < 14) { if(x[i] < x[at[m - 1]]) at[m - 1] = i; } else at[m++] = i;
    }
    float ab = 0, aa = 1;
    for(int j = 1; j < m; j++) {
      time[j - 1] = at[j] - at[j - 1];
      if(at[j - 1] < 8 || at[j] + 10 >= n) continue;
      int32_t u = 0, w = 0; for(int i = -8; i <= 10; i++) { int32_t a = x[at[j - 1] + i], b = x[at[j] + i]; u += a * b; w += a * a + b * b; }
      ab += u; aa += w;
    }
    alike = 2 * ab / aa;
    if(m < 2) return 0;
    std::sort(time, time + m - 1); usual = 0.5f * (time[(m - 1) / 2] + time[(m - 2) / 2]);
    return (float)(at[m - 1] - at[0]) / (m - 1);
  }

  // How well the signal matches itself, shifted by lag: 1 = the same again. Done in whole numbers: this chip has no
  // hardware for the others, and while it calculates here it cannot watch for falls. 300 products of 2000 x 2000 fit in 32 bits.
  static float compare(const int16_t* x, const int32_t* power, int n, int lag) {
    int32_t ab = 0;
    for(int i = 0; i + lag < n; i++) ab += (int32_t)x[i] * x[i + lag];
    return 2.0f * ab / ((float)power[n - lag] + (float)(power[n] - power[lag]) + 1);
  }
  static float between(float a, float b, float c) { float d = a - 2 * b + c; return d < 0 ? 0.5f * (a - c) / d : 0; }

  // Time from beat to beat, in steps of 20 ms. At least two whole beats must be there. Smooths x
  static float rhythm(int16_t* x, int n, float& match) {
    static float c[LAG_MAX + 2]; static int32_t power[WIN + 1];
    int p2 = x[0], p1 = x[0];                              // a little smoother, so beats need not come exactly on time
    for(int i = 0; i < n; i++) { int z = x[i], n1 = i + 1 < n ? x[i + 1] : z, n2 = i + 2 < n ? x[i + 2] : n1; x[i] = (int16_t)((p2 + 2 * p1 + 3 * z + 2 * n1 + n2) / 9); p2 = p1; p1 = z; }
    power[0] = 0; for(int i = 0; i < n; i++) power[i + 1] = power[i] + (int32_t)x[i] * x[i];
    int most = std::min((int)LAG_MAX, n / 2);
    auto peak = [&](int L) { return c[L] >= c[L - 1] && c[L] > c[L + 1]; };
    for(int L = LAG_MIN; L <= most + 1; L++) c[L] = compare(x, power, n, L);
    match = 0; for(int L = LAG_MIN + 1; L <= most; L++) if(peak(L)) match = std::max(match, c[L]);
    if(match < 0.4f) return 0;
    int L = LAG_MIN + 1; while(!peak(L) || c[L] < 0.88f * match) L++;
    float lag = L + between(c[L - 1], c[L], c[L + 1]);
    // Several beats further on, the same error counts for less
    for(int k = 2; k <= 4 && k * lag + 3 < 0.67f * n; k++) {
      int mid = (int)(k * lag + 0.5f), at = 0; float v[7];
      for(int d = 0; d < 7; d++) { v[d] = compare(x, power, n, mid + d - 3); if(v[d] > v[at]) at = d; }
      if(at == 0 || at == 6 || v[at] < 0.6f * c[L]) break;
      lag = (mid + at - 3 + between(v[at - 1], v[at], v[at + 1])) / k;
    }
    return lag;
  }
};
