// Tests of pulse, oxygen and LED brightness with made-up fingers. No board needed.
// Run with: clang++ -std=c++17 -O2 tests/test_pulse.cpp -o test_pulse && ./test_pulse
#include <cstdio>
#include "../PurePulse_C3/ppg.h"
#include "../PurePulse_C3/synth.h"

static int failed = 0, passed = 0;
#define CHECK(ok, ...) do { if(ok) passed++; else { failed++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while(0)

// A finger on the sensor: it lands, the light settles slowly, and the LEDs shine as light.h wants
struct Finger {
  Ppg ppg; Synth s;
  float pulse = 1.5f, gives = 1, tug = 0;                  // percent of the light; how much light comes back; movement that the movement sensor does not see
  bool  on = true, alive = true;
  int   red = Lamp::REST, ir = Lamp::REST, changes = 0, n = 0, landedAt = 0;
  float first = -1, clearHr = -1, clearSp = -1, wrong = 0, drift = 0, truth = 0;     // seconds since landing; share of clear numbers that are wrong
  int   clear = 0, low = 0, lowest = 0, back = 0; bool falls = false;

  void land() { on = true; landedAt = n; first = clearHr = clearSp = -1; }
  void run(float seconds, float moving = 0) {
    for(int i = 0; i < seconds * 100; i++) {
      n++; s.finger = true; s.next();
      float t = (n - landedAt) * 0.01f, landing = !on ? 0 : t < 0.1f ? t * 10 : 1, settle = 1 + 0.10f * expf(-t / 0.3f) - 0.03f * expf(-t / 1.5f);
      drift = 0.97f * drift + 0.03f * s.noise();
      float pull = tug * 0.05f * drift, k = alive ? pulse / 1.5f : 0;
      float a = 1 + (s.red / 95000 - 1) * k + pull + 0.0002f * s.noise(), b = 1 + (s.ir / 120000 - 1) * k + pull + 0.0002f * s.noise();
      auto light = [&](float v, int current) { return fminf(262143, floorf((500 + v * gives * landing * settle) * current / 36)); };
      ppg.push(light(95000 * a, red), light(120000 * b, ir));
      if(red != ppg.lamp.red || ir != ppg.lamp.ir) { red = ppg.lamp.red; ir = ppg.lamp.ir; changes++; }
      if(n % 25 == 0) look(moving, t);
    }
  }
  void look(float moving, float t) {
    int was = ppg.now.progress; ppg.analyze(moving);
    const PpgReading& r = ppg.now;
    if(was > r.progress && r.finger && on && t > 0.5f) falls = true;
    if(r.hr > 0 && first < 0) first = t;
    if(r.hrOk && clearHr < 0) clearHr = t;
    if(r.spo2Ok && clearSp < 0) clearSp = t;
    float real = truth > 0 ? truth : s.hr;
    if(r.hrOk) { clear++; wrong += !alive || fabsf(r.hr - real) > fmaxf(8, 0.1f * real) || (r.spo2Ok && fabsf(r.spo2 - s.spo2) > 4); }
    low = r.spo2Ok && r.spo2 < 88 && s.spo2 > 91 ? low + 1 : 0; if(low > lowest) lowest = low;
  }
};

void speed() {
  float sumFirst = 0, sumHr = 0, sumSp = 0, lateFirst = 0, lateSp = 0, worstHr = 0, worstSp = 0; int n = 0;
  for(int hr = 42; hr <= 150; hr += 9) for(float sp : {82.0f, 90.0f, 97.0f}) for(float pulse : {0.6f, 2.0f}) {
    Finger f; f.s.hr = hr; f.s.spo2 = sp; f.pulse = pulse; f.on = false; f.run(2 + n % 7 * 0.13f); f.land(); f.run(15);
    CHECK(f.first > 0 && f.clearHr > 0 && f.clearSp > 0, "hr %d spo2 %.0f pulse %.1f: no clear number", hr, sp, pulse);
    CHECK(!f.wrong && !f.falls && f.ppg.now.progress == 100, "hr %d spo2 %.0f pulse %.1f: wrong %.0f, progress %d", hr, sp, pulse, f.wrong, f.ppg.now.progress);
    n++; sumFirst += f.first; sumHr += f.clearHr; sumSp += f.clearSp; lateFirst = fmaxf(lateFirst, f.first); lateSp = fmaxf(lateSp, f.clearSp);
    worstHr = fmaxf(worstHr, fabsf(f.ppg.now.hr - hr)); worstSp = fmaxf(worstSp, fabsf(f.ppg.now.spo2 - sp));
  }
  printf("  after landing: first number %.1f s (latest %.1f), clear pulse %.1f s, clear oxygen %.1f s (latest %.1f); errors up to %.1f bpm, %.1f%%\n", sumFirst / n, lateFirst, sumHr / n, sumSp / n, lateSp, worstHr, worstSp);
  CHECK(sumFirst / n < 3 && lateFirst < 5, "the first number is late"); CHECK(sumSp / n < 4.6f && lateSp < 8, "the clear number is late"); CHECK(worstHr < 3 && worstSp < 1.5f, "not exact");
}

void light() {
  for(float gives : {0.12f, 0.3f, 0.8f, 1.5f, 3.0f, 7.0f}) {                  // dark skin or a loose finger ... very bright: the sensor is cut off at the start
    Finger f; f.gives = gives; f.on = false; f.run(1); CHECK(f.red == Lamp::REST && !f.ppg.now.finger, "a finger without a finger"); f.land(); f.run(8);
    CHECK(f.ppg.level > 40000 && f.ppg.level < 220000, "light %.0f at %.2f", f.ppg.level, gives); CHECK(f.changes <= 2, "%d changes at %.2f", f.changes, gives);
    CHECK(f.clearSp > 0 && f.clearSp < 6 && !f.wrong, "light %.2f: clear after %.1f s, wrong %.0f", gives, f.clearSp, f.wrong);
  }
  Finger f; f.run(8); f.changes = 0;                                          // pressing harder, then lighter: the signal must survive the new brightness
  for(int i = 0; i < 40; i++) { f.gives *= 1.02f; f.run(0.1f); } for(int i = 0; i < 80; i++) { f.gives *= 0.965f; f.run(0.1f); }
  CHECK(f.changes > 0 && f.changes <= 4 && !f.wrong, "pressing: %d changes, wrong %.0f", f.changes, f.wrong); f.run(4); CHECK(f.ppg.now.spo2Ok, "not clear after pressing");
  Lamp l; CHECK(!l.landed(95000, 120000), "good light was changed"); CHECK(l.landed(20000, 262143) && l.red == 127 && l.ir < 20, "red %d infrared %d", l.red, l.ir);
}

void trouble() {
  { Finger f; f.pulse = 0.25f; f.run(12); CHECK(f.first > 0 && f.first < 5 && f.clearHr > 0 && !f.wrong, "cold finger: first %.1f, clear %.1f, wrong %.0f", f.first, f.clearHr, f.wrong); }
  { Finger f; f.on = false; f.run(20); CHECK(f.first < 0 && f.ppg.now.sqi == 0 && f.ppg.now.progress == 0, "a pulse without a finger"); }
  { Finger f; f.alive = false; f.run(120); CHECK(!f.clear, "something lifeless was trusted %d times", f.clear); CHECK(f.ppg.now.hr == 0, "it even has a pulse"); }
  { Finger f; f.run(10); for(float gone : {0.1f, 0.3f, 1.0f, 2.5f}) {        // the finger lifts for a moment
      f.on = false; f.run(gone); f.land(); f.run(8); CHECK(f.clearSp >= 0 && f.clearSp < 5, "clear %.1f s after a gap of %.1f s", f.clearSp, gone); CHECK(!f.wrong, "wrong after a gap of %.1f s", gone); } }
  { Finger f; f.run(10); f.s.shake = 1; f.run(1, 1); int before = f.clear; f.run(9, 1); CHECK(f.clear == before, "trusted while moving"); f.s.shake = 0; f.land(); f.run(6); CHECK(f.clearSp > 0 && f.clearSp < 5 && !f.wrong, "clear %.1f s after moving", f.clearSp); }
  int clear = 0, wrong = 0, lowest = 0;                                       // the cable is pulled and nobody notices: no false low oxygen
  for(int i = 1; i <= 40; i++) { Finger f; f.s.hr = 50 + i * 2; f.run(i * 0.07f); f.run(8); f.tug = i * 0.05f; f.run(20); clear += f.clear; wrong += (int)f.wrong; if(f.lowest > lowest) lowest = f.lowest; }
  CHECK(wrong * 50 < clear && lowest < 8, "pulling: %d of %d clear numbers are wrong, %d low ones in a row", wrong, clear, lowest);
  { Finger f; float sum[600] = {}; int at = 0; f.s.hr = 80;                   // an irregular heart: the mean of the last 6 s counts
    for(int i = 0; i < 100; i++) { if(i % 2 == 0) f.s.hr = 80 * (1 + 0.35f * f.s.noise()); for(int j = 0; j < 30; j++) sum[at++ % 600] = f.s.hr; float a = 0; for(float v : sum) a += v; f.truth = a / std::min(at, 600); f.run(0.3f); }
    CHECK(f.clearHr > 0 && f.clearHr < 15 && f.wrong <= 0.1f * f.clear, "irregular heart: clear after %.1f s, wrong %.0f of %d", f.clearHr, f.wrong, f.clear); }
  { Finger f; f.run(10); uint32_t from = f.ppg.wavePos; f.run(4); int lo = 0, hi = 0; for(uint32_t p = from; p < f.ppg.wavePos; p++) { lo = std::min(lo, f.ppg.waveAt(p)); hi = std::max(hi, f.ppg.waveAt(p)); }
    CHECK(f.ppg.wavePos - from == 100 && hi > 60 && hi <= 100 && lo >= -100, "picture: %d points from %d to %d", (int)(f.ppg.wavePos - from), lo, hi); f.ppg.restart(); CHECK(!f.ppg.now.finger && !f.ppg.now.hr && f.ppg.lamp.ir == Lamp::REST, "restart"); }
}

int main() {
  printf("speed\n"); speed(); printf("light\n"); light(); printf("trouble\n"); trouble();
  printf("%d passed, %d failed\n", passed, failed);
  return failed != 0;
}
