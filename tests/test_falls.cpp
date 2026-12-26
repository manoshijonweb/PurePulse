// Tests of the fall detector with made-up movements of an arm. Needs no recordings and no board.
//   clang++ -std=c++17 -O2 test_falls.cpp -o test_falls.exe && ./test_falls.exe
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <chrono>
#if __has_include("../PurePulse_C3/motion.h")
#include "../PurePulse_C3/motion.h"
#else
#include "motion.h"
#endif

static int failed = 0, passed = 0;
#define CHECK(ok, ...) do { if(ok) passed++; else { failed++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while(0)

struct V { float x, y, z; };
static V operator*(V a, float f) { return {a.x * f, a.y * f, a.z * f}; }
static V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static const V HANGS = {-1, 0, 0}, FLAT = {0, 0, 1}, SIDE = {0, 1, 0};      // which way is up for the watch: arm hanging, on a table, on its edge

// A watch on an arm. The sensor can be mounted in any direction, and its gyro shows 22 degrees/s at rest like the real one.
struct Arm {
  Motion m; V now = HANGS; int asked = 0, up = 0, since = 0, ms = 0, askedAt = 0; bool buzzing = false; int turned = 0; uint32_t seed = 1;
  float noise() { seed = seed * 1664525u + 1013904223u; return (int32_t)seed / 2147483648.0f; }
  void raw(V a, float turn = 0, bool motor = false) {
    V b = turned == 1 ? V{a.y, -a.z, -a.x} : turned == 2 ? V{0.6f * a.x + 0.8f * a.z, a.y, -0.8f * a.x + 0.6f * a.z} : a;
    m.push(std::max(-8.0f, std::min(8.0f, b.x)), std::max(-8.0f, std::min(8.0f, b.y)), std::max(-8.0f, std::min(8.0f, b.z)), 22 + turn + noise(), -3 + noise(), 5 + noise(), motor);
    news(); ms += 10; if(ms % 1000 == 0) { m.second(); news(); }
  }
  void news() { FallNews n = m.news(); if(n == FALL_SUSPECTED) { asked++; askedAt = ms; since = m.sinceHit(); } if(n == FALL_GOT_UP) up++; }
  void put(V a, float turn = 0) {                  // with sensor noise, and with the motor shaking while it asks (3 x 0.3 s every 5 s)
    bool on = buzzing && asked && (ms - askedAt) % 5000 < 1300 && (ms - askedAt) % 500 < 300; float q = on ? 1.5f * noise() : 0;
    raw(a + V{0.006f * noise() + q, 0.006f * noise() - q, 0.006f * noise() + 0.7f * q}, turn, on);
  }
  void rest(float s, V a) { for(int i = 0; i < s * 100; i++) { now = now * 0.9f + a * 0.1f; put(now); } }
  void bump(float g, int samples, V dir) { for(int i = 0; i < samples; i++) put(dir * g); }
  void walk(float s, float step = 0.56f) { for(int i = 0; i < s * 100; i++) { float t = i * 0.01f, k = 6.2832f / step; put(V{-0.97f - 0.18f * sinf(k * t), 0.2f * sinf(k * t / 2), 0.15f}, 60 * cosf(k * t / 2)); } now = HANGS; }
  // Losing balance for half a second, the landing, some bouncing, then the arm lies in a new position
  void fall(float g = 3.4f, V end = FLAT, float restless = 0) {
    V from = now;
    for(int i = 0; i < 50; i++) { float p = i / 50.0f; put((from * (1 - p) + end * p) * (0.95f - 0.45f * p) + V{0.2f * noise(), 0.2f * noise(), 0}, 150 + 100 * p); }
    bump(g, 9, end + V{0.1f, 0.1f, 0});
    for(int i = 0; i < 60; i++) { float d = 1 - i / 60.0f; put(end * (1 + 0.5f * d * sinf(i * 0.6f)) + V{0.3f * d * noise(), 0.3f * d * noise(), 0}); }
    now = end; if(restless) struggle(5, end, restless);
  }
  // Turning and pulling on the floor without getting up: the arm moves a lot, but without steps and not hanging down
  void struggle(float s, V base, float much) { float a = 0, b = 0; for(int i = 0; i < s * 100; i++) { a += 0.04f * (much * 2 * noise() - a * 0.3f); b += 0.03f * (much * 2 * noise() - b * 0.3f); put(base + V{a, b, 0.5f * a}); } }
};

static void noticed() {
  for(int turned = 0; turned < 3; turned++) {      // whatever way round the sensor is glued in
    Arm a; a.turned = turned; a.rest(5, HANGS); a.walk(8); a.fall(); int hit = a.ms - 600 - 45; a.rest(4, FLAT);
    CHECK(a.asked == 1, "a hard fall, sensor turned %d: asked %d times, hit %.1f need %.1f", turned, a.asked, a.m.last.hit, a.m.last.need);
    CHECK(a.askedAt - hit > 1500 && a.askedAt - hit < 2300, "asked %d ms after the impact", a.askedAt - hit); CHECK(abs(a.since * 10 - (a.askedAt - hit)) < 120, "sinceHit %d, true %d ms", a.since * 10, a.askedAt - hit);
    CHECK(a.m.last.fall && a.m.last.still && a.m.last.angle > 60 && a.m.last.turn, "last knock: still %d angle %.0f turn %d", a.m.last.still, a.m.last.angle, a.m.last.turn);
  }
  { Arm a; a.rest(20, FLAT); a.now = SIDE; a.fall(3.0f, HANGS); a.rest(4, HANGS); CHECK(a.asked == 1, "a fall out of a chair"); }
  { Arm a; a.rest(5, HANGS); a.fall(4.5f, FLAT, 0.35f); CHECK(a.asked == 1, "a fall, then struggling: hit %.1f need %.1f moves %.2f", a.m.last.hit, a.m.last.need, a.m.last.moves); }
  { // a slump: a softer bump, moving on for a moment, then lying still. Only the second look sees it
    Arm a; a.rest(10, SIDE); a.fall(2.25f, FLAT); a.struggle(1.2f, FLAT, 0.35f); CHECK(!a.asked, "too early"); a.now = FLAT; a.rest(6, FLAT);
    CHECK(a.asked == 1 && a.since > 600 && a.since < 750, "a slump was missed: %d, since %d, hit %.2f need %.2f", a.asked, a.since, a.m.last.hit, a.m.last.need); }
  { Arm a; a.rest(5, HANGS); a.fall(2.4f, FLAT); a.rest(0.1f, FLAT); a.fall(3.4f, SIDE); a.rest(8, SIDE); CHECK(a.asked == 1, "falling in two steps, as on stairs: %d questions", a.asked); }
  { Arm a; a.rest(5, HANGS); a.fall(); a.rest(4, FLAT); a.m.cancelFall(); a.rest(20, HANGS); a.fall(); a.rest(4, FLAT); CHECK(a.asked == 2, "the second fall was missed"); }
  for(float light : {0.25f, 0.1f}) {               // fainting: nearly in free fall, then lying there without a move. This must not pass for a dropped watch
    Arm a; a.rest(10, HANGS); for(int i = 0; i < (light > 0.2f ? 40 : 15); i++) a.put(V{-light, 0, 0}); a.bump(3.5f, 9, FLAT); a.now = FLAT; a.rest(4, FLAT);
    CHECK(a.asked == 1, "fainting with %.2f g on the way down was missed: hit %.1f need %.1f", light, a.m.last.hit, a.m.last.need); }
}

static void quiet() {
  auto none = [](Arm& a, const char* what) { CHECK(!a.asked, "%s looks like a fall: hit %.1f need %.1f angle %.0f busy %.2f moves %.3f", what, a.m.last.hit, a.m.last.need, a.m.last.angle, a.m.last.busy, a.m.last.moves); };
  { Arm a; a.rest(30, HANGS); a.rest(30, FLAT); a.rest(30, SIDE); none(a, "resting"); }
  { Arm a; for(int i = 0; i < 10; i++) { a.walk(12); a.rest(3, FLAT); } none(a, "walking and sitting down"); }
  { Arm a; for(int i = 0; i < 6000; i++) { float t = i * 0.01f; a.put(V{0.9f + 0.6f * sinf(t * 11), 1.2f * sinf(t * 9), 0.3f}); } none(a, "waving"); }
  { Arm a; a.rest(5, SIDE); for(int i = 0; i < 60; i++) { a.bump(3, 8, SIDE); a.rest(0.25f, SIDE); } a.rest(10, FLAT); none(a, "clapping hard, then the hands in the lap"); }
  { Arm a; for(int i = 0; i < 5; i++) { a.rest(10, FLAT); a.bump(5, 2, FLAT); a.bump(2, 3, FLAT); a.rest(10, FLAT); } none(a, "hitting the table with the hand"); }
  { Arm a; for(int i = 0; i < 5; i++) { a.walk(5); a.rest(1, SIDE); a.bump(1.8f, 12, SIDE); a.rest(20, SIDE); } none(a, "sitting down hard"); }
  { Arm a; a.rest(10, HANGS); a.rest(2, SIDE); a.bump(1.4f, 20, SIDE); a.rest(60, FLAT); none(a, "lying down in bed"); }
  { Arm a; for(int i = 0; i < 40; i++) { a.bump(4, 9, HANGS); a.rest(0.28f, HANGS); } a.rest(1, HANGS); CHECK(a.asked <= 1, "running: %d questions", a.asked); }
  for(int air = 28; air <= 38; air += 10) {        // the watch itself falls from the bed or the table: weightless, a hard knock, bouncing, then like a stone
    Arm a; a.rest(20, FLAT); for(int i = 0; i < air; i++) a.put(V{0.05f, 0.08f, 0.06f}); a.bump(8, 9, SIDE); for(int i = 0; i < 12; i++) a.put(V{0, 0.1f, 0}); a.bump(4, 5, HANGS); a.now = HANGS; a.rest(15, HANGS); none(a, "a dropped watch"); }
  { Arm a; a.rest(10, HANGS); a.struggle(4, SIDE, 0.5f); a.rest(1, FLAT); a.bump(2.5f, 2, FLAT); a.rest(60, FLAT); none(a, "taking the watch off and putting it down"); }
}

static void gettingUp() {
  for(int motor = 0; motor < 2; motor++) {         // also while the motor shakes the sensor
    Arm a; a.buzzing = motor; a.rest(5, HANGS); a.walk(20); a.fall(); a.rest(3, FLAT); CHECK(a.asked == 1 && !a.up, "asked %d up %d", a.asked, a.up); a.walk(12); CHECK(a.up == 1, "walking again did not end the question, motor %d", motor);
    Arm b; b.buzzing = motor; b.rest(5, HANGS); b.walk(20); b.fall(); b.rest(30, FLAT); CHECK(b.asked == 1 && !b.up, "lying still counted as getting up, motor %d", motor);
    Arm c; c.buzzing = motor; c.rest(5, HANGS); c.walk(20); c.fall(4.5f); c.struggle(60, FLAT, 0.4f); CHECK(c.asked == 1 && !c.up, "struggling counted as getting up, motor %d", motor);
    Arm e; e.buzzing = motor; e.rest(5, HANGS); e.walk(20); e.fall(); e.rest(3, FLAT); e.struggle(60, HANGS, 0.35f); CHECK(e.asked == 1 && !e.up, "sitting on the floor with the arm hanging counted as getting up, motor %d", motor);
    Arm d; d.buzzing = motor; d.rest(5, HANGS); d.walk(20); d.fall(); for(int i = 0; i < 6000; i++) d.put(FLAT * (1 + 0.3f * sinf(i * 0.11f)) + V{0, 0.4f * sinf(i * 0.055f), 0}); CHECK(d.asked == 1 && !d.up, "a steady knocking on the floor counted as getting up, motor %d", motor);
  }
  for(float hz = 3.6f; hz <= 9; hz += 0.125f) { Arm a; a.walk(20); a.fall(); a.rest(3, FLAT); for(int i = 0; i < 3000; i++) a.put(HANGS * (1 + 0.2f * sinf(i * 0.062832f * hz))); CHECK(a.asked == 1 && !a.up, "a tremor of %.1f a second counted as walking", hz); }
  { Arm a; a.rest(5, HANGS); a.fall(); a.rest(3, FLAT); a.walk(20); CHECK(a.asked == 1 && !a.up, "got up, but it never learned how this wearer walks"); }
}

static void sensor() {
  { Arm a; a.rest(3, HANGS); CHECK(a.m.present, "present"); a.m.second(); a.m.second(); CHECK(!a.m.present, "unplugged, but present"); a.rest(2, HANGS); CHECK(a.m.present, "not back after plugging in"); }
  { Arm a; a.rest(3, HANGS); for(int i = 0; i < 300; i++) a.raw({0, 0, 0}); CHECK(!a.m.present, "only zeros count as a sensor"); a.rest(20, FLAT); CHECK(!a.asked && a.m.present, "a moment of zeros"); }
  { Arm a; a.rest(3, HANGS); for(int i = 0; i < 300; i++) a.raw({-1 / 4096.0f, -1 / 4096.0f, -1 / 4096.0f}); CHECK(!a.m.present, "a dead wire counts as a sensor"); }
  { Arm a; for(int i = 0; i < 12000; i++) { if(i % 40 == 7) a.raw({8, -8, 8}); else if(i % 90 == 11) a.raw({0, 0, 0}); else a.put(i < 6000 ? HANGS : FLAT); } CHECK(!a.asked, "single wrong readings look like a fall"); }
  { Arm a; a.rest(5, HANGS); a.raw({NAN, 0, 0}); a.rest(5, HANGS); a.fall(); a.rest(3, FLAT); CHECK(a.asked == 1, "one broken reading made it blind"); }
  { // the motor right next to the sensor: it shakes for 0.3 s and needs a moment to stop, just when the arm turns
    Arm a; a.rest(5, HANGS); for(int i = 0; i < 6000; i++) { int k = i % 500; bool on = k < 30; float q = on ? 3 + a.noise() : k < 55 ? 4 * (1 - (k - 30) / 25.0f) : 0; a.raw((i / 500 % 2 == (k < 55) ? HANGS : FLAT) + V{q, q, -q}, 0, on); } CHECK(!a.asked, "the motor looks like a fall: %d questions, hit %.1f", a.asked, a.m.last.hit); }
  { // the zero error of the gyro is learned: at rest nothing turns, a quick turn is seen
    Arm a; a.rest(10, HANGS); a.fall(3.4f); a.rest(3, FLAT); CHECK(a.m.last.turn, "fast turn not seen"); Arm b; b.rest(10, HANGS); for(int i = 0; i < 9; i++) b.put(HANGS * 2.4f, 190); b.rest(3, HANGS); CHECK(b.m.last.count == 1 && !b.m.last.turn && !b.asked, "zero error counted as a turn"); }
}

static void rest() {
  { Arm a; a.rest(5, HANGS); a.fall(); a.rest(0.5f, FLAT); CHECK(a.m.checking() && !a.asked, "not being checked"); a.m.cancelFall(); a.rest(10, FLAT); CHECK(!a.asked && !a.m.checking(), "a press during the check did not stop it"); }
  { Arm a; a.rest(5, HANGS); CHECK(a.m.moving() < 0.05f && a.m.tilt() < 5, "at rest: moving %.2f tilt %.0f", a.m.moving(), a.m.tilt()); a.rest(1.2f, FLAT); a.rest(0.8f, FLAT); for(int i = 0; i < 300; i++) a.put(V{sinf(i * 0.2f), 0.5f, 1}); CHECK(a.m.moving() > 0.9f, "shaking: moving %.2f", a.m.moving()); }
  { // questions that turned out to be nothing make it a little less sensitive, but a clear fall is always noticed
    Arm a; a.rest(5, HANGS); float first = 0; for(int i = 0; i < 8; i++) { a.now = HANGS; a.rest(4, HANGS); a.fall(3.4f); a.rest(4, FLAT); if(!i) first = a.m.last.need; a.m.cancelFall(); } CHECK(a.asked == 8, "8 clear falls, %d noticed", a.asked);
    CHECK(a.m.last.need > 1.15f * first && a.m.last.need < 1.35f * first, "need went from %.2f to %.2f g", first, a.m.last.need);
    Arm b; b.rest(5, HANGS); for(int i = 0; i < 4; i++) { b.now = HANGS; b.rest(4, HANGS); b.fall(3.4f); b.rest(4, FLAT); b.m.cancelFall(false); } CHECK(fabsf(b.m.last.need - first) < 0.15f, "real falls made it less sensitive: %.2f, %.2f g", first, b.m.last.need); }
  { Arm a; a.rest(5, HANGS); a.fall(); a.m.reset(); a.rest(10, FLAT); CHECK(!a.asked && a.m.last.count == 0, "reset"); }
  CHECK(sizeof(Motion) < 3000, "too much memory: %zu bytes", sizeof(Motion));
  Arm a; auto t = std::chrono::steady_clock::now(); a.walk(3600); double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); CHECK(!a.asked, "an hour of walking");
  printf("  memory %zu bytes, an hour of readings takes %.0f ms on this PC\n", sizeof(Motion), s * 1000);
}

int main() { noticed(); quiet(); gettingUp(); sensor(); rest(); printf("%d checks passed, %d failed\n", passed, failed); return failed > 0; }
