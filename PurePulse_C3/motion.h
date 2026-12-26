// How much the wearer moves, and possible falls, from the MPU6050 on the wrist.
// No Arduino code in here, so it can be tested on a PC.
//
// How a fall is noticed: the arm hits something hard, ends up in a new position and rests there. A bump must be harder
// to count if the arm did not turn, if there were similar bumps just before (clapping, running) or if the arm carries on.
// Each bump is judged 2 seconds after it, and once more after 7 seconds, for people who move a little and then lie still.
// The numbers in config.h come from recordings of real people. Only the acceleration counts: the turning speed (gyro)
// did not make the result better, it only adds a detail to the last knock.
#pragma once
#include <math.h>
#include <stdint.h>
#include "config.h"

enum FallNews { FALL_NONE, FALL_SUSPECTED, FALL_GOT_UP };

struct FallCheck {                                 // what the last hard knock looked like, for tuning
  uint32_t count = 0;                              // goes up with every knock
  float hit = 0, need = 0, angle = 0;              // g (smoothed), the g it takes to ask, and degrees between the arm before and after
  float busy = 0, moves = 0;                       // bumps before it compared with this one (1 = as hard), and movement after it in g
  bool  drop = false, turn = false, still = false, fall = false;   // light just before, fast turn, lying still after, asked
};

struct Motion {
  bool present = false;
  FallCheck last;

  // One reading, 100 a second: x, y, z in g and the turning speed in degrees a second.
  // shaking: the vibration motor is on. It shakes the sensor, so those readings do not count.
  void push(float x, float y, float z, float gx, float gy, float gz, bool shaking) {
    const float v[3] = {x, y, z}, w[3] = {gx, gy, gz};
    const float mag = x * x + y * y + z * z;
    const bool good = mag > 1e-6f && mag < 1000;   // nothing at all on three axes: a loose or sleeping sensor
    n++;
    if(good) { present = true; seen++; }
    if(shaking) mask = 25;                         // the motor needs a moment to stop
    else if(mask) mask--;
    if(good && !mask) {
      count++;
      float turn = 0; uint32_t pull = 0;
      for(int i = 0; i < 3; i++) {
        // How much it moves: the difference from the slowly changing direction of gravity
        slow[i] += 0.05f * (v[i] - slow[i]); float d = v[i] - slow[i]; sum += d * d;
        if(count == 1 || w[i] < low[i]) low[i] = w[i];
        if(count == 1 || w[i] > high[i]) high[i] = w[i];
        gsum[i] += w[i]; d = w[i] - zero[i]; turn += d * d;
        // The pull, smoothed over 80 ms: a landing body lasts that long, a knock with the hand does not.
        // In whole numbers (1/4096 g). The middle one of three readings drops single wrong ones.
        int a = (int)(fmaxf(-7.99f, fminf(7.99f, v[i])) * 4096), m = a > was[0][i] ? (was[1][i] > a ? a : was[1][i] > was[0][i] ? was[1][i] : was[0][i])
                                                      : (was[1][i] < a ? a : was[1][i] < was[0][i] ? was[1][i] : was[0][i]);
        was[0][i] = was[1][i]; was[1][i] = a;
        eight[i] += m - ring[n & 7][i]; ring[n & 7][i] = m; tenth[i] += m;
        a = eight[i] / 8; pull += (uint32_t)(a * a);
      }
      filled++;
      if(fresh < 10) fresh++; else if(pull > most) most = pull;
      // Ups and downs of the pull, to tell steps (up to 3 a second) from a trembling hand (4 and more)
      const int p = (int)(pull >> 12), avg = even >> 6; even += p - avg;
      if(above ? p < avg - avg / 16 : p > avg + avg / 16) { above = !above; ups += above; }
      if(turn > Fall::TURN_DPS * Fall::TURN_DPS) turnAt = n;
      if(mag < 0.25f) lightAt = n;                 // less than half a g
      if(mag > 0.04f) floating = 0; else if(++floating >= 20) thrownAt = n;   // less than 0.2 g
    } else { fresh = 0; floating = 0; }
    if(n % 10 == 0) note();
  }

  // Each news once, as soon as it is known. Ask after every push.
  FallNews news() { FallNews f = told; told = FALL_NONE; return f; }

  // Once a second
  void second() {
    float rms = count ? sqrtf(sum / count) : 0, now[3];
    present = seen > 0;                            // unplugged: nothing arrived for a second
    level = rms < 0.03f ? 0 : rms > 0.25f ? 1 : (rms - 0.03f) / 0.22f;
    if(mean(9, 0, now)) {
      tilted = angle(normal, now);
      if(rms < 0.05f) for(int i = 0; i < 3; i++) normal[i] += (normal[0] || normal[1] || normal[2] ? 0.5f : 1.0f) * (now[i] - normal[i]);
    }
    learnZero(rms);
    walked();
    ease = fmaxf(1, ease - (Fall::EASE - 1) / (3600 * Fall::EASE_HOURS));
    sum = gsum[0] = gsum[1] = gsum[2] = 0; count = seen = 0;
  }

  int  sinceHit() const { return (int)(n - hitAt); }        // hundredths of a second since the impact that made it ask
  // The question was answered or ended, or a button was pressed while a bump is still being judged. answered: nothing was wrong
  void cancelFall(bool answered = true) { if(asking && answered) learn(); asking = false; told = FALL_NONE; done = slot; }
  void reset() { *this = Motion(); }
  bool checking() const { if(!asking) for(int i = 0; i < LATE; i++) if(at(i).hit > Fall::BUMP_G * 4096 && slot - i > done) return true; return false; }
  float moving() const { return level; }
  float tilt() const { return tilted; }                     // degrees from the normal posture of the arm

private:
  // The last 12 seconds in tenths: the mean of the readings and the hardest smoothed pull, in 1/4096 g, and how often it went up.
  // hit 0 = not usable, the motor was on
  struct Tenth { int16_t v[3]; uint16_t hit, ups; } diary[128] = {};
  static const int SOON = 20, LATE = 68;                    // tenths after a bump
  uint32_t n = 0, slot = 0, done = 0, hitAt = 0, turnAt = 0, lightAt = 0, thrownAt = 0, most = 0;
  int   was[2][3] = {}, ring[8][3] = {}, eight[3] = {}, tenth[3] = {};
  float slow[3] = {0, 0, 1}, sum = 0, level = 0, tilted = 0, ease = 1;
  float zero[3] = {}, low[3] = {}, high[3] = {}, gsum[3] = {}, normal[3] = {}, walk[3] = {};
  int   count = 0, seen = 0, mask = 0, filled = 0, fresh = 0, floating = 0, walks = 0, steps = 0, even = 4096 << 6, ups = 0;
  bool  asking = false, above = false;
  FallNews told = FALL_NONE;

  const Tenth& at(int back) const { return diary[(slot - back) & 127]; }      // 0 = the tenth that just ended

  // The end of a tenth of a second
  void note() {
    Tenth t = at(0);
    if(filled >= 5) for(int i = 0; i < 3; i++) t.v[i] = (int16_t)(tenth[i] / filled);
    t.hit = filled >= 5 ? (uint16_t)sqrtf((float)most) : 0;
    t.ups = (uint16_t)ups;
    diary[++slot & 127] = t;
    tenth[0] = tenth[1] = tenth[2] = filled = ups = 0; most = 0;
    if(asking) return;
    FallCheck k;
    for(int look = 0; look < 2; look++) {
      const int back = look ? LATE : SOON;
      if(!weigh(back, look ? 25 : 8, k)) continue;
      if(k.need > 90) done = slot - back;                                     // the watch was dropped: do not judge this one again
      k.fall = k.hit > k.need;
      if(!k.fall && (look || k.hit < Fall::KNOCK_G)) continue;                // the page only shows real knocks
      k.count = last.count + 1; last = k;
      if(k.fall) { asking = true; walks = 0; told = FALL_SUSPECTED; hitAt = n - 10 * back - 8; return; }
    }
  }

  // The bump that was `back` tenths ago: false if there was none, or a harder one within a second (that one counts instead)
  bool weigh(int back, int settled, FallCheck& k) const {
    const uint16_t hit = at(back).hit;
    if(hit < Fall::BUMP_G * 4096 || slot - back <= done) return false;
    for(int i = 1; i <= 10; i++) if(at(back + i).hit >= hit || at(back - i).hit > hit) return false;
    k = FallCheck(); k.hit = hit / 4096.0f;
    float a[3], b[3]; uint16_t first = 0, second = 0;
    if(mean(back + 25, back + 11, a) && mean(back - settled, 0, b)) k.angle = angle(a, b);
    for(int i = 11; i <= 30; i++) { uint16_t h = at(back + i).hit; if(h > first) { second = first; first = h; } else if(h > second) second = h; }
    k.busy = (second / 4096.0f - 0.9f) / (k.hit - 0.9f);                      // the second hardest tenth: a single earlier bump is no series
    k.moves = movement(back - 10);
    k.still = k.moves < 0.05f;
    const uint32_t when = n - 10 * back - 8;                                  // the smoothing is 4 readings late
    k.drop = lightAt && when - lightAt + 20 < 120; k.turn = turnAt && when - turnAt + 100 < 200;
    // How much harder it must be: 0 = turned 60 degrees or more, a single bump, at rest. 1 = not turned, one of many, 0.3 g of movement.
    const float same = 1 - fminf(k.angle, 60) / 60, series = logf(fmaxf(k.busy, 0.3f) / 0.3f) / 1.204f, goesOn = logf(fmaxf(k.moves, 0.03f) / 0.03f) / 2.303f;
    k.need = Fall::NEED_G * powf(Fall::SAME_PLACE, same) * powf(Fall::SERIES, series) * powf(Fall::MOVES_ON, goesOn) * ease;
    // Weightless for 0.2 s, a bump, and then like a stone: the watch itself was dropped. In 675 recorded falls of people it never
    // lasted even 0.1 s. Keep this strict: somebody who faints may fall almost freely too, and then lies still.
    if(thrownAt && when - thrownAt + 20 < 120 && k.moves < 0.012f) k.need = 99;
    return true;
  }

  // Mean direction from `from` to `to` tenths ago
  bool mean(int from, int to, float* v) const {
    int k = 0; v[0] = v[1] = v[2] = 0;
    for(int i = to; i <= from; i++) if(at(i).hit) { k++; for(int c = 0; c < 3; c++) v[c] += at(i).v[c]; }
    for(int c = 0; c < 3; c++) v[c] /= 4096.0f * (k ? k : 1);
    return k >= 3;
  }
  // How much the arm moves from one tenth to the next, in g, over the last tenths
  float movement(int tenths) const {
    float s = 0; int k = 0;
    for(int i = 0; i < tenths; i++) if(at(i).hit && at(i + 1).hit) {
      float q = 0; for(int c = 0; c < 3; c++) { float d = (at(i).v[c] - at(i + 1).v[c]) / 4096.0f; q += d * d; }
      s += sqrtf(q); k++;
    }
    return k ? s / k : 0;
  }
  static float angle(const float* a, const float* b) {
    float m = sqrtf((a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) * (b[0] * b[0] + b[1] * b[1] + b[2] * b[2]));
    if(m < 0.01f) return 0;
    float c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / m;
    return acosf(c > 1 ? 1 : c < -1 ? -1 : c) * 57.2958f;
  }

  // Got up = walks again: the steady rhythm of steps, with the arm as it hangs when this wearer walks (learned on the way).
  // Waving, knocking for help and struggling on the floor do not have both. Needs 3.5 clear seconds out of the last 7:
  // the vibration motor makes some of them useless.
  void walked() {
    float m[70], avg = 0, var = 0, best = 0, arm[3]; int k = 0, lag = 0, span = 0, beats = 0;
    while(span < 70 && k < 40 && slot > (uint32_t)span) {
      const Tenth& t = at(span); m[span] = 0;
      if(t.hit) { k++; beats += t.ups; avg += m[span] = sqrtf((float)t.v[0] * t.v[0] + (float)t.v[1] * t.v[1] + (float)t.v[2] * t.v[2]) / 4096; }
      span++;
    }
    if(k < 35 || (asking && n - hitAt < 10u * span + 100)) return;           // only what came a second after the fall
    avg /= k; for(int i = 0; i < span; i++) if(m[i]) { m[i] -= avg; var += m[i] * m[i] / k; }
    if(var < 0.0016f || var > 0.25f || beats * 10 > 3.2f * k) return;        // too quiet, running, or trembling
    auto alike = [&](int l) { float s = 0; int c = 0; for(int i = l; i < span; i++) if(at(i).hit && at(i - l).hit) { s += m[i] * m[i - l]; c++; } return c > 12 ? s / c / var : 0; };
    for(int l = 4; l <= 12; l++) { float r = alike(l); if(r > best) { best = r; lag = l; } }
    if(lag >= 8) { int h = alike(lag / 2) > alike(lag / 2 + 1) ? lag / 2 : lag / 2 + 1; if(alike(h) > 0.4f) lag = h; }     // two steps look like one
    if(best < 0.5f || alike(lag / 2) > 0.1f || !mean(span - 1, 0, arm)) return;
    if(!asking) { float f = steps < 5 ? 0.3f : 0.05f; for(int i = 0; i < 3; i++) walk[i] += f * (arm[i] - walk[i]); if(steps < 100) steps++; }
    else if(steps >= 5 && angle(arm, walk) < 35 && ++walks >= 3) { asking = false; done = slot; learn(); told = FALL_GOT_UP; }
  }

  // It asked and nothing was wrong: a little less sensitive for some hours. This helps people who let their arm drop a lot.
  void learn() { ease = fminf(ease * Fall::EASE, Fall::EASE_MOST); }

  // The gyro reports a little turning when it lies still. Learned in any quiet second, so nobody has to hold still at the start.
  void learnZero(float rms) {
    if(count < 50 || rms > 0.03f) return;
    for(int i = 0; i < 3; i++) if(high[i] - low[i] > 4 || fabsf(gsum[i] / count) > 60) return;
    for(int i = 0; i < 3; i++) zero[i] = gsum[i] / count;
  }
};
