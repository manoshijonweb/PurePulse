// Made-up sensor signals, for demo mode and for the tests.
#pragma once
#include <math.h>
#include <stdint.h>

struct Synth {
  float hr = 72, spo2 = 97, shake = 0;             // shake: 0 = still, 1 = waving
  bool  finger = true;
  int   fall = 0;                                  // set to 1 to fall over
  float red = 0, ir = 0, x = 0, y = 0, z = 1, gx = 0;

  Synth() { for(int i = 0; i < 64; i++) { float p = i / 64.0f; shape[i] = bump(p, 0.22f, 0.085f) + 0.38f * bump(p, 0.52f, 0.11f); } }

  void tumble() { fall = n < 200 ? (int)n - 200 : 1; }             // first 2 s upright, or the watch cannot see that the arm turned

  // The next hundredth of a second
  void next() {
    n++;
    phase += hr / 6000.0f * (1 + 0.02f * sinf(n * 0.0157f));
    if(phase >= 1) phase -= 1;
    float at = phase * 64; int i = (int)at; float p = shape[i & 63] + (at - i) * (shape[(i + 1) & 63] - shape[i & 63]);
    float R = (30.354f + sqrtf(921.4f + 180.24f * (94.845f - (spo2 > 99.9f ? 99.9f : spo2)))) / 90.12f;
    float breath = 0.002f * sinf(n * 0.0157f), jolt = shake * 0.03f * (sinf(n * 0.171f) + sinf(n * 0.093f + 1) + noise());
    ir  = finger ? 120000 * (1 - 0.015f * p + breath + jolt + 0.0004f * noise()) : 900 + 50 * noise();
    red = finger ? 95000 * (1 - 0.015f * R * p + breath + jolt * 1.2f + 0.0004f * noise()) : 700 + 50 * noise();
    x = 0.01f * noise() + shake * 0.6f * sinf(n * 0.171f); y = 0.01f * noise() + shake * 0.4f * sinf(n * 0.093f); z = 1 + 0.01f * noise(); gx = 1 + noise() + shake * 120 * sinf(n * 0.171f);
    if(fall < 0) { if(!++fall) fall = 1; }
    else if(fall) {                                     // 0.35 s of falling, a hard landing, then lying on one side
      if(fall < 35)      { x *= 0.2f; y *= 0.2f; z = 0.5f; }
      else if(fall < 40) { z = 3.6f; }
      else               { x = 1 + 0.01f * noise(); z = 0.01f * noise(); }
      if(fall > 15 && fall < 40) gx = 260;
      if(fall < 60000) fall++;
    }
  }
  float noise() { seed = seed * 1664525u + 1013904223u; return (int32_t)seed / 2147483648.0f; }

private:
  float shape[64], phase = 0;
  uint32_t n = 0, seed = 7;
  static float bump(float p, float at, float w) { float d = (p - at) / w; return expf(-0.5f * d * d); }
};
