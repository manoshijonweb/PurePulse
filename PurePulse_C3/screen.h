// Draws the pictures for the display, which stands upright: 64 dots wide, 128 high.
// Made for old eyes: one thing at a time, as big as it fits.
// No Arduino code in here, so the PC tests can look at every picture.
#pragma once
#include <stdio.h>
#include <string.h>
#include "core.h"
#include "font.h"

struct Screen {
  static const int W = 64, H = 128;
  uint8_t  bits[1024];                             // as the display wants it: 8 rows of 128 columns, 8 dots in each byte
  uint32_t code[29] = {};                          // the square code for the watch's own WiFi, empty = not made
  int      outside = 0;                            // dots that did not fit. The tests want 0.

  void draw(const Core& c, uint32_t ms) {
    memset(bits, 0, sizeof(bits)); outside = 0;
    const Alert& a = c.guard.alert;
    uint32_t ended = a.ended ? c.up - a.ended : 9999;
    bool rest = ms - c.touched > 30000;            // back to the first view after a while
    int  view = rest ? 0 : c.view % 3;

    if(a.asking())                                      question(c, ms);
    else if(c.holding())                                holding(c.holding());
    else if(a.open)                                     calling(c, ms);
    else if(c.updating)                                 updating(ms);
    else if(a.how == H_ANSWERED && ended < 900 && !view) coming(a.who);
    else if((a.how == H_PRESSED || a.how == H_WEARER || a.how == H_UP) && ended < 4) fine();
    else if(ms < 2000)                                  hello(ms);
    else if(!c.online && !c.demo && (view == 2 || (!view && !c.ppg.now.finger && !c.records.clock.known))) setup(c);      // no home WiFi yet: the code, but the time goes first once it is known
    else if(view == 2)                                  about(c);
    else if((c.ppg.now.finger != (view == 1)) || !c.records.clock.known) c.ppg.now.finger ? readings(c, ms) : finger(c, ms);
    else                                                clock(c, ms);

    if(c.demo) { box(0, 119, W, 9, false); center(SMALL, "demo", 119); }
  }

  // How bright the display should be, 0 to 255. Bright when needed, dark at night, and it saves the battery.
  static uint8_t light(const Core& c, uint32_t ms) {
    if(c.guard.alert.open) return 255;
    uint32_t idle = ms - c.touched;
    if(idle < 30000) return 200;
    if(!c.records.clock.known || !c.mail.zoneKnown) return 40;
    int hour = (c.records.clock.at(c.up) + c.mail.zone * 60) % 86400 / 3600;
    return hour >= 22 || hour < 7 ? 1 : 40;
  }

  static uint32_t local(const Core& c) { return c.records.clock.at(c.up) + c.mail.zone * 60; }      // the time where the wearer is

  bool dot(int x, int y) const { int i; uint8_t m; where(x, y, i, m); return bits[i] & m; }

private:
  // ---------------- PICTURES ----------------
  void question(const Core& c, uint32_t ms) {
    int left = c.guard.askSeconds(), most = c.guard.alert.kind == R_FALL ? Limit::FALL_SECONDS : Limit::ASK_SECONDS;
    center(MEDIUM, "Are you", 3); center(SHOUT, "OK?", 20);
    char s[8]; snprintf(s, sizeof(s), "%d", left); center(GIANT, s, 49);
    int w = 60 * std::min(left, most) / most; box(2, 95, w, 4);
    arrow(2 + (ms / 250 % 2) * 3, 114); text(SMALL, "Press", 27, 104); text(SMALL, "if OK", 27, 118);
    if(ms / 500 % 2) invert();
  }

  void updating(uint32_t ms) { center(MEDIUM, "New", 20); center(MEDIUM, "program", 38); for(int i = 0; i < 3; i++) box(14 + i * 14, 66, 8, 8, (int)(ms / 400 % 4) > i); center(SMALL, "Do not", 92); center(SMALL, "turn off", 106); }

  void holding(int percent) {
    center(MEDIUM, "Calling", 6); center(MEDIUM, "for help", 24);
    center(SHOUT, "SOS", 50);
    frame(2, 80, 60, 14); box(5, 83, 54 * percent / 100, 8);
    center(SMALL, "Keep", 102); center(SMALL, "holding", 116);
  }

  void calling(const Core& c, uint32_t ms) {
    bool sent = c.sentAt > 0, lost = !sent && (c.demo || c.online < 3 || c.full || c.up - c.guard.alert.told > 20);
    phone(32, 28, lost ? 0 : sent ? 3 : ms / 300 % 4);
    if(lost && !c.demo) { stroke(11, 7, 53, 49, 4.6f, false); stroke(11, 7, 53, 49, 2.0f); }      // crossed out: nobody heard it
    const char* said[2] = {sent ? c.ready() ? "Family" : "Alarm" : lost && !c.demo ? "Nobody" : "Calling", sent ? c.ready() ? "knows" : "sent" : lost && !c.demo ? "reached" : "family"};
    center(MEDIUM, said[0], 58); center(MEDIUM, said[1], 75);
    box(0, 96, W, 32);
    if(lost && !c.demo) { center(SMALL, "Call out", 100, false); center(SMALL, "for help!", 114, false); }
    else { arrow(3 + (ms / 400 % 2) * 3, 111, false); text(SMALL, "Press", 28, 100, false); text(SMALL, "if OK", 28, 114, false); }
  }

  void coming(const char* who) {
    std::string name = plain(who);
    tick(32, 24, 1.0f);
    if(width(MEDIUM, name.c_str()) <= W) center(MEDIUM, name.c_str(), 56); else center(SMALL, cut(name).c_str(), 58);
    center(MEDIUM, "is on", 80); center(MEDIUM, "the way", 98);
  }

  void fine() { tick(32, 48, 1.3f); center(MEDIUM, "Good!", 88); }

  void hello(uint32_t ms) {
    heart(32, 40, ms / 350 % 2 ? 2.0f : 1.7f);
    center(MEDIUM, "Pure", 80); center(MEDIUM, "Pulse", 97);
  }

  void setup(const Core& c) {
    box(0, 0, W, W);
    if(code[0]) { for(int y = 0; y < 58; y++) for(int x = 0; x < 58; x++) if(code[y / 2] >> (x / 2) & 1) set(3 + x, 3 + y, false); }
    else { center(MEDIUM, "WiFi", 14, false); center(SMALL, c.wifiName.substr(c.wifiName.rfind('-') + 1).c_str(), 36, false); }
    center(MEDIUM, c.phones ? "On your" : "Scan", 69); center(SMALL, c.phones ? "phone now" : "or type", 86);
    const std::string& p = c.net.apPass; size_t h = (p.size() + 1) / 2;
    if(!c.phones) { center(MEDIUM, p.substr(0, h).c_str(), 100); center(MEDIUM, p.substr(h).c_str(), 115); }
    else center(SMALL, "192.168.4.1", 106);
  }

  void readings(const Core& c, uint32_t ms) {
    const PpgReading& r = c.ppg.now; char s[8];
    int d = smallTime(c) ? 9 : 0;                   // everything moves down a little for the time
    dots(DROP, 9, 4, 2 + d); text(SMALL, "Oxygen", 17, 4 + d);
    if(r.spo2 > 0) { snprintf(s, sizeof(s), "%d", (int)(r.spo2 + 0.5f)); bool full = s[2]; int x = number(s, (W - width(LARGE, s) - (full ? 0 : 14)) / 2, 18 + d, r.spo2Ok); if(!full) text(MEDIUM, "%", x, 32 + d); }
    else wait(r, 18 + d);
    d = d ? 2 : 0; box(8, 51 + 2 * d, 48, 1);
    bool beat = r.hr > 0 && (ms % (uint32_t)(60000 / r.hr)) < 180;
    heart(9, 62 + d, beat ? 0.95f : 0.75f); text(SMALL, "Pulse", 20, 57 + d);
    if(r.hr > 0) { snprintf(s, sizeof(s), "%d", (int)(r.hr + 0.5f)); number(s, (W - width(LARGE, s)) / 2, 71 + d, r.hrOk); }
    else if(r.spo2 > 0) wait(r, 71 + d);
    // The pulse itself, from right to left
    int last = 0; uint32_t to = c.ppg.wavePos;
    for(int x = 0; x < W; x++) {
      int v = to > (uint32_t)W ? c.ppg.waveAt(to - W + x) : 0, y = 114 - std::max(-100, std::min(100, v)) * 12 / 100;
      if(!x) last = y;
      for(int k = std::min(y, last); k <= std::max(y, last) + 1; k++) set(x, k);
      last = y;
    }
  }
  void wait(const PpgReading& r, int y) {          // the first number takes a few seconds
    if(r.still < 0.5f) { center(SMALL, "Hold still", y + 8); return; }
    center(SMALL, r.progress < 100 ? "Measuring" : "Press lightly", y + 2);
    frame(6, y + 17, 52, 8); box(8, y + 19, 48 * r.progress / 100, 4);
  }

  void finger(const Core& c, uint32_t ms) {
    int d = smallTime(c) ? 5 : 0, y = d + (ms / 600 % 2 ? 0 : 4);      // a finger on the sensor
    for(int i = 0; i < 9; i++) box(23 + (i > 6) + (i > 7) * 2, 8 + y + i, 1, 1, false);
    pill(24, 10 + y, 16, 40); box(29, 14 + y, 6, 9, false);
    box(14, 57 + d, 36, 3); box(27, 53 + d, 10, 3);
    if(!c.hasPpg && !c.demo) { center(SMALL, "Sensor", 74); center(SMALL, "not found", 88); }
    else { center(MEDIUM, "Finger", 72); center(MEDIUM, "on the", 89); center(MEDIUM, "sensor", 106); }
  }

  // The time in one line at the top of the other views. False if nobody has told the watch the time
  bool smallTime(const Core& c) {
    if(!c.records.clock.known) return false;
    char s[8]; snprintf(s, sizeof(s), "%02d:%02d", (int)(local(c) % 86400 / 3600), (int)(local(c) % 3600 / 60)); center(MEDIUM, s, 0); return true;
  }

  void clock(const Core& c, uint32_t ms) {
    uint32_t t = local(c); char s[12];
    snprintf(s, sizeof(s), "%02d", (int)(t % 86400 / 3600)); center(GIANT, s, 19);
    snprintf(s, sizeof(s), "%02d", (int)(t % 3600 / 60));    center(GIANT, s, 66);
    // Words when no phone would ring. The bell alone means all is well. A battery takes turns with the words
    const char* wrong = c.demo ? "" : c.online == 1 || !c.online ? "No WiFi" : c.online == 2 ? "No internet" : c.full ? "Can't call" : !c.ready() ? "No phones" : "";
    bool words = *wrong && (c.battery < 0 || ms / 3000 % 2); if(words) center(SMALL, wrong, 1); else if(!*wrong) dots(BELL, 13, 2, 1);
    if(c.battery >= 0 && !words) { frame(44, 2, 16, 9); box(60, 5, 2, 3); if(c.battery >= 20 || ms / 500 % 2) box(46, 4, 12 * c.battery / 100 + 1, 5); }
    const PpgReading& r = c.ppg.now;
    if(r.hr > 0 && r.hrOk) {
      snprintf(s, sizeof(s), "%d", (int)(r.hr + 0.5f)); int x = (W - 16 - width(MEDIUM, s)) / 2;
      heart(x + 6, 120, 0.8f); text(MEDIUM, s, x + 16, 114);
    } else {
      static const char* const DAYS[] = {"Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed"};
      int day; { int z = t / 86400 + 719468, e = z % 146097, y = (e - e / 1460 + e / 36524 - e / 146096) / 365, d = e - (365 * y + y / 4 - y / 100), m = (5 * d + 2) / 153; day = d - (153 * m + 2) / 5 + 1; }
      snprintf(s, sizeof(s), "%s %d", DAYS[t / 86400 % 7], day); center(MEDIUM, s, 114);
    }
  }

  void about(const Core& c) {
    char s[16];
    center(SMALL, "WiFi", 2); center(MEDIUM, c.online == 3 ? "OK" : c.online == 2 ? "no net" : "not on", 15);
    box(8, 36, 48, 1);
    center(SMALL, "In an alarm", 42); int n = c.full ? 0 : c.ready(); if(n) snprintf(s, sizeof(s), "%d ring%s", n, n == 1 ? "s" : ""); center(MEDIUM, n ? s : "nobody", 55); center(SMALL, n ? "" : "rings", 70);
    box(8, 85, 48, 1);
    std::string a = c.address.empty() ? "192.168.4.1" : c.address; size_t cutAt = a.find('.', a.find('.') + 1) + 1;
    center(SMALL, "Open", 91); center(SMALL, a.substr(0, cutAt).c_str(), 104); center(SMALL, a.substr(cutAt).c_str(), 117);
  }

  // ---------------- SHAPES ----------------
  void heart(int cx, int cy, float k) {            // about 17 dots wide at k = 1
    for(int y = -12 * k - 1; y <= 12 * k + 1; y++) for(int x = -12 * k - 1; x <= 12 * k + 1; x++) {
      float a = fabsf(x / (8.0f * k)), b = -y / (7.4f * k) + 0.05f, q = a * a + b * b - 0.72f;
      if(q * q * q - a * a * b * b * b * 0.9f <= 0) set(cx + x, cy + y);
    }
  }
  void stroke(float x0, float y0, float x1, float y1, float r, bool on = true) {
    int n = fabsf(x1 - x0) + fabsf(y1 - y0) + 1;
    for(int i = 0; i <= n; i++) { float px = x0 + (x1 - x0) * i / n, py = y0 + (y1 - y0) * i / n; for(int y = floorf(py - r); y <= py + r; y++) for(int x = floorf(px - r); x <= px + r; x++) if((x - px) * (x - px) + (y - py) * (y - py) <= r * r) set(x, y, on); }
  }
  void tick(int cx, int cy, float k) {             // a big tick in a circle
    for(int y = -22 * k; y <= 22 * k; y++) for(int x = -22 * k; x <= 22 * k; x++) if(x * x + y * y <= 484 * k * k) set(cx + x, cy + y);
    stroke(cx - 10 * k, cy + 1 * k, cx - 3 * k, cy + 9 * k, 2.6f * k, false); stroke(cx - 3 * k, cy + 9 * k, cx + 11 * k, cy - 8 * k, 2.6f * k, false);
  }
  void phone(int cx, int cy, int waves) {
    pill(cx - 11, cy - 21, 22, 42, 4); box(cx - 8, cy - 15, 16, 26, false); box(cx - 2, cy + 14, 4, 3, false);
    for(int i = 1; i <= std::min(waves, 2); i++) for(int y = -6 * i; y <= 6 * i; y++) for(int s = -1; s <= 1; s += 2) { int x = cx + s * (12 + 5 * i - y * y / (7 * i)); set(x, cy - 2 + y); set(x - s, cy - 2 + y); }
  }
  void arrow(int x, int cy, bool on = true) { for(int i = 0; i < 9; i++) box(x + i, cy - i, 1, 2 * i + 1, on); box(x + 9, cy - 3, 9, 7, on); }      // to the red button
  void pill(int x, int y, int w, int h, int r = 7) { for(int j = 0; j < h; j++) for(int i = 0; i < w; i++) { int dx = std::max(std::max(r - i, i - (w - 1 - r)), 0), dy = std::max(std::max(r - j, j - (h - 1 - r)), 0); if(dx * dx + dy * dy <= r * r + 1) set(x + i, y + j); } }
  void box(int x, int y, int w, int h, bool on = true) { for(int j = 0; j < h; j++) for(int i = 0; i < w; i++) set(x + i, y + j, on); }
  void frame(int x, int y, int w, int h) { box(x, y, w, 1); box(x, y + h - 1, w, 1); box(x, y, 1, h); box(x + w - 1, y, 1, h); }
  void invert() { for(uint8_t& b : bits) b = ~b; }
  void dots(const char* p, int w, int x, int y) { for(int i = 0; p[i]; i++) if(p[i] == '#') set(x + i % w, y + i / w); }

  static constexpr const char* DROP = "    #    " "    #    " "   ###   " "  #####  " " ####### " " ####### " "#########" " ####### " "  #####  ";
  static constexpr const char* BELL = "      #      " "    #####    " "   #######   " "  #########  " "  #########  " "  #########  " "  #########  " " ########### " "#############" "             " "     ###     ";

  // ---------------- LETTERS ----------------
  static const Glyph* glyph(const Font& f, char ch) {
    if(f.letters) { const char* p = strchr(f.letters, ch); return p && ch ? &f.glyphs[p - f.letters] : nullptr; }
    return &f.glyphs[(ch < 32 || ch > 126 ? '?' : ch) - 32];
  }
  static int width(const Font& f, const char* s) { int w = 0; for(; *s; s++) if(const Glyph* g = glyph(f, *s)) w += g->step; return w; }
  int text(const Font& f, const char* s, int x, int y, bool on = true, bool pale = false) {
    for(; *s; s++) {
      const Glyph* g = glyph(f, *s); if(!g) continue;
      const uint8_t* b = f.bits + g->at;
      for(int i = 0; i < g->w * g->h; i++) if(b[i / 8] >> (i % 8) & 1) { int px = x + g->left + i / g->h, py = y + g->top + i % g->h; if(!pale || (px + py) % 2) set(px, py, on); }
      x += g->step;
    }
    return x;
  }
  void center(const Font& f, const char* s, int y, bool on = true) { text(f, s, (W - width(f, s) + 1) / 2, y, on); }
  int  number(const char* s, int x, int y, bool sure) { return text(LARGE, s, x, y, true, !sure); }        // a first estimate looks pale

  // The display only knows English letters. Names in another alphabet become "Family".
  static std::string plain(const char* name) {
    static const char* const LATIN = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    std::string s;
    for(const uint8_t* p = (const uint8_t*)name; *p; p++) { if(*p < 128) s += *p; else if(*p == 0xC3 && p[1] >= 0x80) s += LATIN[*++p - 0x80]; else return "Family"; }
    return s;
  }
  static std::string cut(std::string s) { while(s.size() && width(SMALL, s.c_str()) > W) s.pop_back(); return s; }

  // From the upright picture to the display's own columns and rows
  static void where(int x, int y, int& i, uint8_t& m) { int px = SCREEN_TURN == 3 ? y : 127 - y, py = SCREEN_TURN == 3 ? 63 - x : x; i = py / 8 * 128 + px; m = 1 << (py & 7); }
  void set(int x, int y, bool on = true) { if(x < 0 || x >= W || y < 0 || y >= H) { outside++; return; } int i; uint8_t m; where(x, y, i, m); if(on) bits[i] |= m; else bits[i] &= ~m; }
};
