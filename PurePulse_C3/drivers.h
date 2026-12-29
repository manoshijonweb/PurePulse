// Talks to the three parts on the two I2C wires.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "light.h"

struct Chip {
  uint8_t address;
  bool ok = false;
  explicit Chip(uint8_t a) : address(a) {}
  bool put(uint8_t reg, uint8_t v) { Wire.beginTransmission(address); Wire.write(reg); Wire.write(v); return Wire.endTransmission() == 0; }
  bool get(uint8_t reg, uint8_t* data, size_t n) {
    Wire.beginTransmission(address); Wire.write(reg);
    if(Wire.endTransmission(false) != 0 || Wire.requestFrom(address, n) != n) return false;
    for(size_t i = 0; i < n; i++) data[i] = Wire.read();
    return true;
  }
  int get(uint8_t reg) { uint8_t v; return get(reg, &v, 1) ? v : -1; }
};

struct Max30102 : Chip {
  Max30102() : Chip(0x57) {}
  uint8_t red = Lamp::REST, ir = Lamp::REST;       // LED currents now, 0.2 mA a step

  bool begin() {
    ok = false;
    if(get(0xFF) != 0x15) return false;            // part number
    put(0x09, 0x40); delay(5);                     // reset
    red = ir = Lamp::REST;
    ok = put(0x08, 0x50)                           // average 4 readings, keep going when full
      && put(0x0A, 0x2F)                           // 400 readings a second, 18 bits, so 100 a second come out
      && put(0x0C, red) && put(0x0D, ir)
      && put(0x04, 0) && put(0x05, 0) && put(0x06, 0)
      && put(0x09, 0x03);                          // red and infrared
    return ok;
  }

  // New pairs since the last time, or -1 if the sensor does not answer
  int read(uint32_t* reds, uint32_t* irs, int most) {
    uint8_t p[3];
    if(!get(0x04, p, 3)) { ok = false; return -1; }
    int n = (p[0] - p[2]) & 31;
    if(n == 0 && p[1]) n = 32;
    n = min(n, most);
    for(int done = 0; done < n; ) {
      uint8_t b[96]; int k = min(n - done, 16);
      if(!get(0x07, b, k * 6)) { ok = false; return -1; }
      for(int i = 0; i < k; i++, done++) {
        const uint8_t* q = b + i * 6;
        reds[done] = ((uint32_t)q[0] << 16 | q[1] << 8 | q[2]) & 0x3FFFF;
        irs[done]  = ((uint32_t)q[3] << 16 | q[4] << 8 | q[5]) & 0x3FFFF;
      }
    }
    return n;
  }

  // light.h decides how bright, this only tells the sensor. Call it in every round: what did not arrive is sent again
  void shine(uint8_t r, uint8_t i) {
    if(r != red && put(0x0C, r)) red = r;
    if(i != ir && put(0x0D, i)) ir = i;
  }
};

struct Mpu6050 : Chip {
  Mpu6050() : Chip(0x68) {}
  bool begin() {
    address = 0x68; ok = false;
    if(get(0x75) < 0) { address = 0x69; if(get(0x75) < 0) return false; }       // 0x69 when AD0 is connected to 3.3V
    put(0x6B, 0x80); delay(50);                    // reset
    buffered = true; fullAt = millis(); wrong = 0;
    return ok = put(0x6B, 0x00) && put(0x6C, 0x07) // wake up. The turning sensor stays off: falls are noticed as well without it, and it needs 3 mA
      && put(0x1A, 0x02)                           // smooth above 94 Hz
      && put(0x19, 9)                              // 100 readings a second
      && put(0x1B, 0x08)                           // up to 500 degrees a second
      && put(0x1C, 0x10)                           // up to 8 g
      && put(0x23, 0x78) && put(0x6A, 0x44);       // the sensor keeps the last 0.8 s itself, so no reading is lost when the chip is busy
  }
  // v: x, y, z in g, then turning around x, y, z in degrees a second. Gives how many, or -1 if the sensor does not answer.
  int read(float (*v)[6], int most) {
    uint8_t b[96]; uint32_t now = millis();
    if(!buffered) return now - fullAt < 9 ? 0 : (fullAt = now, direct(v[0]) ? 1 : -1);
    if(!get(0x72, b, 2)) { ok = false; return -1; }
    int bytes = b[0] << 8 | b[1], n = min(bytes / 12, min(most, 8));
    if(bytes > 1000) { put(0x6A, 0x44); return 0; }          // ran over
    if(!n) { if(now - fullAt > 300) buffered = false; return 0; }                // a copy of the chip without this memory: read it directly
    fullAt = now;
    if(!get(0x74, b, n * 12)) { put(0x6A, 0x44); return 0; }
    for(int i = 0; i < n; i++) unpack(b + i * 12, b + i * 12 + 6, v[i]);
    if(now - checkedAt > 1000 && bytes < 24) {     // after a disturbed transfer x could be taken for y: compare with a direct reading
      float d[6]; checkedAt = now;
      bool far = false; if(direct(d)) for(int i = 0; i < 6; i++) far |= fabsf(d[i] - v[n - 1][i]) > (i < 3 ? 0.4f : 60);
      wrong = far ? wrong + 1 : 0;
      if(wrong >= 3) { wrong = 0; put(0x6A, 0x44); }
    }
    return n;
  }
private:
  bool buffered = true; int wrong = 0; uint32_t fullAt = 0, checkedAt = 0;
  static void unpack(const uint8_t* a, const uint8_t* g, float* v) { for(int i = 0; i < 3; i++) { v[i] = (int16_t)(a[i * 2] << 8 | a[i * 2 + 1]) / 4096.0f; v[i + 3] = (int16_t)(g[i * 2] << 8 | g[i * 2 + 1]) / 65.5f; } }
  bool direct(float* v) { uint8_t b[14]; if(!get(0x3B, b, 14)) { ok = false; return false; } unpack(b, b + 8, v); return true; }
};

struct Oled : Chip {
  Oled() : Chip(0x3C) {}
  bool begin() {
    static const uint8_t START[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x00, 0xA1, 0xC8, 0xDA, 0x12, 0x81, 0x7F, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF};
    for(uint8_t a : {0x3C, 0x3D}) { address = a; if(command(START, sizeof(START))) { bright = -1; for(uint8_t& s : shown) s = 0xA5; all = 8; return ok = lit = true; } }
    return ok = false;
  }
  // Sends one of the 8 strips of the picture that changed, so the sensors never have to wait long
  void show(const uint8_t* bits, uint8_t light, bool on) {
    static const uint8_t ON[] = {0x8D, 0x14, 0xAF}, OFF[] = {0xAE, 0x8D, 0x10};                    // with the pump that makes its 8 V
    if(on != lit) { if(command(on ? ON : OFF, 3)) lit = on; else ok = false; return; }
    if(!on) return;
    if(light != bright) { const uint8_t c[] = {0x81, light}; if(command(c, 2)) bright = light; else ok = false; return; }
    for(int k = 0; k < 8; k++) {
      strip = (strip + 1) % 8;
      const uint8_t* s = bits + strip * 128;
      if(!all && !memcmp(s, shown + strip * 128, 128)) continue;
      if(all) all--;
      memcpy(shown + strip * 128, s, 128);
      const uint8_t where[] = {0x21, 0, 127, 0x22, (uint8_t)strip, (uint8_t)strip};
      if(!command(where, sizeof(where))) { ok = false; return; }
      for(int i = 0; i < 128; i += 64) { Wire.beginTransmission(address); Wire.write(0x40); Wire.write(s + i, 64); if(Wire.endTransmission()) { ok = false; return; } }
      return;
    }
  }
private:
  uint8_t shown[1024]; int strip = 0, all = 0, bright = -1; bool lit = true;
  bool command(const uint8_t* c, size_t n) { Wire.beginTransmission(address); Wire.write((uint8_t)0); Wire.write(c, n); return Wire.endTransmission() == 0; }
};
