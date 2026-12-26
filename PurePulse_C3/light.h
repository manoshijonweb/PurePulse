// How bright the two LEDs of the MAX30102 shine. A brighter LED gives more light in
// proportion, so one look at a new finger is enough to calculate the right current.
// No Arduino code in here, so it can be tested on a PC.
#pragma once
#include <stdint.h>

struct Lamp {
  static const int REST = 0x24, LEAST = 0x04, MOST = 0x7F;       // LED current, 0.2 mA a step. REST: waiting for a finger
  static constexpr float GOAL = 150000, FULL = 262143;           // the sensor counts to FULL
  uint8_t red = REST, ir = REST;                                 // what the LEDs should have now

  void rest() { red = ir = REST; bright = dark = 0; }

  // Right after the finger has landed. True if the brightness must change
  bool landed(float r, float i) { return good(r) && good(i) ? false : set(r, i); }

  // Later, for every pair: only when the light is about to run out of the range
  bool watch(float r, float i) {
    float hi = r > i ? r : i, lo = r > i ? i : r;
    bright = hi > 0.90f * FULL ? bright + 1 : 0;
    dark = lo < 0.15f * FULL && (r < i ? red : ir) < MOST ? dark + 1 : 0;
    return bright >= 5 || dark >= 100 ? set(r, i) : false;       // 0.05 s and 1 s
  }

private:
  uint8_t bright = 0, dark = 0;
  static bool good(float v) { return v > 0.27f * FULL && v < 0.80f * FULL; }
  static uint8_t want(float v, int now) {
    if(v > 0.97f * FULL) v = 1.6f * FULL;                        // cut off at the top: nobody knows how much it is
    float c = now * GOAL / (v < 1000 ? 1000 : v) + 0.5f;
    return c < LEAST ? LEAST : c > MOST ? MOST : (uint8_t)c;
  }
  bool set(float r, float i) {
    uint8_t a = red, b = ir;
    red = want(r, red); ir = want(i, ir); bright = dark = 0;
    return a != red || b != ir;
  }
};
