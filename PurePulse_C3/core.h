// Joins the pulse, the falls, the alerts and the records, and answers the
// page's requests. No Arduino code in here, so the PC tests run all of it.
#pragma once
#include <ArduinoJson.h>
#include <string>
#include <vector>
#include "courier.h"
#include "guard.h"
#include "motion.h"
#include "ppg.h"
#include "records.h"
#include "synth.h"

struct Reply { int code; const char* type; std::string body; bool history = false; };    // history: send the slots instead of the body
struct Spot  { std::string ssid; int rssi; bool open; };                                 // a WiFi network nearby

struct Core final : Guard::Listener {
  Ppg ppg; Motion motion; Guard guard; Records records; Synth synth;
  Mail mail; uint32_t mailRev = 1;                 // what the courier needs. The number goes up when it changed
  struct { std::string ssid, pass, apPass, bot; } net;                                   // never sent to a page
  uint32_t wifiRev = 1;                            // goes up when the home WiFi was changed

  // Told by the hardware side
  bool hasPpg = false, hasMotion = false, hasScreen = false;
  int  phones = 0, battery = -1;                   // phones on the watch's own WiFi. Battery in percent, -1 = not measured
  int  online = 0;                                 // 0 no home WiFi saved, 1 not connected, 2 no internet, 3 online
  std::string why, address, wifiName;              // why it cannot connect, the address on the home WiFi, the name of the own WiFi
  std::vector<Spot> spots; bool scanning = false; uint32_t scannedAt = 0;                // scanning: a page is waiting for a search
  uint32_t lastAsked = 0;                          // when a page last asked for news, in ms
  uint32_t joinAt = 0;                             // when Setup was last open, in ms

  uint32_t up = 1;                                 // seconds since start
  bool demo = false;
  std::string scenario;

  // For the display
  uint32_t touched = 0;                            // when the button was last used or something happened, in ms
  int  view = 0;                                   // changes with every short press
  uint32_t sentAt = 0;                             // seconds since start, 0 = no message about this alert has left yet

  void begin(Disk* d, uint32_t boot, uint32_t (*random)()) {
    disk = d; bootId = boot;
    guard.out = this;
    std::string s; JsonDocument j;
    if(read("settings", s) && !deserializeJson(j, s)) apply(j.as<JsonObjectConst>(), true);
    if(read("net", s) && !deserializeJson(j, s)) {
      net.ssid = j["ssid"] | ""; net.pass = j["pass"] | ""; net.apPass = j["ap"] | ""; net.bot = j["bot"] | "";
      mail.topic = j["topic"] | ""; mail.token = j["token"] | "";
      for(JsonObjectConst c : j["chats"].as<JsonArrayConst>()) mail.chats.push_back({c["id"] | 0LL, c["name"] | ""});
    }
    bool fresh = false;
    if(net.apPass.size() < 8) { net.apPass.clear(); for(int i = 0; i < 8; i++) net.apPass += '0' + random() % 10; fresh = true; }
    if(mail.topic.size() < 17) {                   // the family's secret address: 59 bits, no letters that look alike
      mail.topic = "pp"; for(int i = 0; i < 12; i++) { if(i % 4 == 0) mail.topic += '-'; mail.topic += "23456789abcdefghjkmnpqrstuvwxyz"[random() % 31]; }
      fresh = true;
    }
    if(fresh) saveNet();
    if(mail.token.size() && net.bot.size()) botState = 2;
    online = net.ssid.empty() ? 0 : 1;

    d->remove("events"); d->remove("notes");       // from earlier versions
    records.load(d);
    if(records.slotCount) mail.seen = records.slots[records.slotCount - 1].t + Records::SLOT_SECONDS;
    guard.alert.id = records.lastId();
    guard.tick(0, up);
    const Record* last = records.alert(records.lastId());
    if(last && last->how == H_OPEN) guard.resume(last->id, (Reason)last->kind, last->told > 0);
    else records.add(R_BOOT, up);
  }

  // ---------------- SENSORS ----------------
  void light(float red, float ir)          { if(!demo) ppg.push(red, ir); }
  void accel(float x, float y, float z, float gx = 0, float gy = 0, float gz = 0) { if(!demo) moved(x, y, z, gx, gy, gz); }
  void lightLost()                         { hasPpg = false; if(!demo) { ppg.level = 0; ppg.restart(); } }

  void setBattery(int percent) {
    battery = percent;
    if(percent >= 0 && percent < 20 && !lowTold) {
      lowTold = true; records.add(R_LOW_BATTERY, up);
      if(!demo) say(3, mail.wearer + "'s watch needs charging", "Its battery is at " + std::to_string(percent) + "%.");
    }
    if(percent > 30) lowTold = false;
  }

  // The red button. While the watch asks, any press is "I'm OK". Holding it calls for help.
  void button(bool down, uint32_t ms) {
    if(down != raw) { raw = down; return; }        // the same twice in a row, or it was only a contact bouncing
    if(down && !wasDown) {
      downAt = touched = ms; used = called = false;
      // Nobody can answer in 0.7 s: it was the fall itself that pressed the button
      if(guard.alert.asking()) { used = true; if(ms - askedAt > 700) press(); }
    }
    if(down && wasDown && !called && ms - downAt >= (uint32_t)Limit::SOS_HOLD_MS) { called = used = true; stopDemo(); guard.sos(""); }
    if(!down && wasDown && !used) press();
    wasDown = down;
  }
  // How far the button is on its way to a call for help, 0 to 100
  int holding() const { uint32_t d = nowMs - downAt; return !wasDown || called || d < 300 ? 0 : d >= (uint32_t)Limit::SOS_HOLD_MS ? 100 : d * 100 / Limit::SOS_HOLD_MS; }
  void press() { touched = nowMs; buzz(1, 80); if(!guard.press()) view++; }

  // Call often. Everything that takes its time happens in here.
  void step(uint32_t ms) {
    nowMs = ms;
    shaking = motor(ms);
    if(!started) { started = true; secondAt = sampleAt = lookAt = touched = ms; }
    if(demo) {
      if(ms - sampleAt > 1000) sampleAt = ms - 1000;
      while(ms - sampleAt >= 10) { sampleAt += 10; synth.next(); ppg.push(synth.red, synth.ir); moved(synth.x, synth.y, synth.z, synth.gx, 0, 0); }
    } else sampleAt = ms;
    if(ms - lookAt >= (uint32_t)Ppg::EVERY) { lookAt = ms; ppg.analyze(motion.moving()); }
    if(ms - secondAt > 10000) secondAt = ms - 1000;
    while(ms - secondAt >= 1000) { secondAt += 1000; up++; guard.tick(ms, up); second(); }
    guard.tick(ms, up);
  }

  // ---------------- MOTOR, LIGHT, BUZZER ----------------
  bool motor(uint32_t ms) const { uint32_t d = ms - buzzAt, cycle = buzzOn + 200; return buzzes && d < buzzes * cycle && d % cycle < buzzOn; }
  bool alarm() const { return guard.alert.open && guard.alert.told; }
  bool led(uint32_t ms) const { return guard.alert.asking() ? ms / 125 % 2 : alarm() ? ms % 1000 < 700 : holding() > 0 || motor(ms); }
  // Only if a buzzer was added: quick beeps while asking, then three long ones so that people nearby find the wearer
  bool buzzer(uint32_t ms) const { return guard.alert.asking() ? ms / 250 % 2 : alarm() ? ms % 4000 < 2400 && ms % 800 < 550 : motor(ms); }
  void buzz(int times, int onMs) { buzzes = times; buzzOn = onMs; buzzAt = nowMs; }

  // ---------------- FLASH ----------------
  // Writing stops the chip for a moment, so it is done from a quiet place, one thing at a time
  bool nextSave(Save& s) {
    if(saveSettings) { s = {"settings", settingText(true)}; saveSettings = false; return true; }
    if(saveNetNow)   { s = {"net", netText()}; saveNetNow = false; return true; }
    return records.next(s);
  }
  void flush() { Save s; while(nextSave(s)) if(s.append) disk->append(s.name, s.data.data(), s.data.size()); else disk->save(s.name, s.data.data(), s.data.size()); }

  // ---------------- FAMILY ----------------
  void alertStep(Guard::Step step) override {
    const Alert& a = guard.alert;
    Record* r = records.alert(a.id);
    if(!r) r = &records.add(a.kind, a.at, a.id);
    r->t = records.clock.at(a.at); r->kind = a.kind; r->how = a.how; r->hr = round(a.hr); r->spo2 = round(a.spo2);
    r->told = a.told ? after(a.told) : 0; r->end = a.ended ? after(a.ended) : 0;
    strncpy(r->who, a.who, sizeof(r->who) - 1);
    if(step != Guard::ENDED) { r->sent = 0; sentAt = 0; }
    records.changed();

    touched = nowMs;
    if(step == Guard::ASKED) { askedAt = buzzedAt = nowMs; used = true; buzz(3, 300); return; }       // used: a button that is down already is no answer
    motion.cancelFall(step == Guard::ENDED);       // an answered question makes the watch a little less sensitive for some hours
    if(step == Guard::TOLD) buzz(1, 900);
    if(step == Guard::ENDED) { if(a.how == H_ANSWERED) buzz(2, 250); if(demo) play("normal"); }
    if(a.told && !demo) { mail.alert.rev++; share(); }
  }

  // Something came back from the internet
  void take(const Found& f) {
    if(f.what == Found::SENT)             { if(guard.alert.told && f.id == guard.alert.id && !sentAt) { sentAt = up; if(Record* r = records.alert(f.id)) { r->sent = after(up); records.changed(); } } }
    else if(f.what == Found::GOING)       { if(!demo) guard.answer(f.id, shorten(f.who.c_str(), 23).c_str()); }
    else if(f.what == Found::TEST_SENT)   testState = 2;
    else if(f.what == Found::TEST_FAILED) testState = 3;
    else if(f.what == Found::BOT_OK)      { net.bot = f.who; botState = 2; joinAt = nowMs; settingRev++; saveNet(); }
    else if(f.what == Found::BOT_REFUSED) { botState = 3; settingRev++; }
    else if(f.what == Found::PHONE_OK)    proved(shorten(f.who.c_str(), 23));
    else if(f.what == Found::JOINED || f.what == Found::LEFT) {
      auto& c = mail.chats;
      for(size_t i = 0; i < c.size(); i++) if(c[i].id == f.chat) c.erase(c.begin() + i--);
      std::string name = shorten(f.who.c_str(), 23);
      if(f.what == Found::JOINED && c.size() < 8) { c.push_back({f.chat, name}); records.add(R_PHONE_OK, up, 0, name.c_str()); }
      settingRev++; mailRev++; saveNet();
    }
  }
  // How many people have shown that their phone rings
  int ready() const {
    int n = 0; for(auto& p : mail.people) n += p.ok > 0;
    for(auto& c : mail.chats) { bool counted = false; for(auto& p : mail.people) counted |= p.ok && same(p.name, c.name); n += !counted; }
    return n;
  }
  // Is it a good moment to connect ahead?
  bool soon() const { return !demo && (guard.alert.asking() || holding() > 10); }

  void setTime(uint32_t real) { bool first = !records.clock.known; records.setTime(up, real); if(first && guard.alert.told) share(); }

  // ---------------- REQUESTS ----------------
  Reply handle(const char* method, const char* path, const char* query, const char* body) {
    std::string p = path;
    lastAsked = nowMs;
    if(strcmp(method, "POST")) {
      if(p == "/api/live")     return live(number(query, "w", 0));
      if(p == "/api/log")      return logList();
      if(p == "/api/history")  return {200, "application/octet-stream", "", true};
      if(p == "/api/settings") { joinAt = nowMs; return {200, JSON, settingText(false)}; }
      if(p == "/api/scan")     return scanList();
      return fail(404, "not found");
    }
    JsonDocument in;
    if(*body && deserializeJson(in, body)) return fail(400, "not valid JSON");
    std::string who = shorten(in["who"] | "", 23);

    if(p == "/api/time") {
      uint32_t t = in["t"] | 0u; int zone = in["zone"] | 0;
      if(t < 1700000000u || zone < -840 || zone > 840) return fail(400, "that time is not possible");
      if(!mail.zoneKnown || zone != mail.zone) { mail.zone = zone; mail.zoneKnown = true; mailRev++; saveSettings = true; }
      setTime(t);
      return ok();
    }
    if(p == "/api/answer") {
      if(who.empty()) return fail(400, "who is going?");
      if(!guard.answer(in["id"] | 0u, who.c_str())) return fail(409, "that alert is over already");
      return ok();
    }
    if(p == "/api/sos")      { guard.sos(who.empty() ? "Someone" : who.c_str()); return ok(); }
    if(p == "/api/buzz")     { buzz(2, 300); return ok(); }
    if(p == "/api/settings") {
      const char* wrong = apply(in.as<JsonObjectConst>(), false);
      if(wrong) return fail(400, wrong);
      saveSettings = true; settingRev++; mailRev++;
      return ok();
    }
    if(p == "/api/test") {
      if(demo) return fail(409, "stop the demo first");
      if(online < 3) return fail(409, "the watch has no internet yet");
      if(testState == 1) return fail(409, "a test is on its way already");
      testState = 1; mail.test++; mailRev++;
      return ok();
    }
    if(p == "/api/demo") {
      std::string s = in["play"] | "";
      if(s == "stop") { stopDemo(); return ok(); }
      if(s != "normal" && s != "moving" && s != "off" && s != "low" && s != "fall" && s != "sos") return fail(400, "unknown situation");
      if(!demo) {
        if(guard.alert.open) return fail(409, "a real alert is open");
        if(!records.clock.known) return fail(409, "the watch does not know the time yet");
        startDemo();
      }
      play(s);
      return ok();
    }
    if(p == "/api/press") { if(!demo) return fail(409, "only in the demo"); press(); return ok(); }
    if(p == "/api/wifi") {
      std::string ssid = in["ssid"] | "", pass = in["pass"] | "";
      if(ssid.size() > 32 || pass.size() > 63 || (pass.size() && pass.size() < 8)) return fail(400, "a WiFi password has 8 to 63 letters");
      net.ssid = ssid; net.pass = pass; online = ssid.empty() ? 0 : 1; why = address = ""; wifiRev++; settingRev++; saveNet();
      return ok();
    }
    if(p == "/api/telegram") {
      std::string token = shorten(in["token"] | "", 100);
      size_t colon = token.find(':');
      if(token.size() && (colon == std::string::npos || colon < 5 || token.size() < 30 || !plain(token))) return fail(400, "that does not look like a bot token");
      if(token != mail.token) { mail.chats.clear(); net.bot.clear(); }
      mail.token = token; botState = token.empty() ? 0 : 1; mailRev++; settingRev++; saveNet();
      return ok();
    }
    if(p == "/api/clear") {
      if(demo) return fail(409, "stop the demo first");
      if(guard.alert.open) return fail(409, "an alert is open");
      for(const char* f : {"settings", "log", "history"}) disk->remove(f);
      Mail old = mail; mail = Mail(); mail.topic = old.topic; mail.zone = old.zone; mail.zoneKnown = old.zoneKnown; mail.test = old.test; mail.alert.rev = old.alert.rev; mail.note.rev = old.note.rev;
      net.bot = ""; botState = 0; records.clear(); guard.reset(); settingRev++; mailRev++; saveSettings = true; saveNet();
      return ok();
    }
    return fail(404, "not found");
  }

private:
  static constexpr const char* JSON = "application/json";
  Disk* disk = nullptr;
  uint32_t bootId = 0, nowMs = 0, secondAt = 0, sampleAt = 0, lookAt = 0, downAt = 0, buzzAt = 0, askedAt = 0, buzzedAt = 0, demoFor = 0, settingRev = 1, knocks = 0, knockAt = 0;
  uint32_t buzzes = 0, buzzOn = 0, offFor = 0, dailyFor = 0;
  bool started = false, raw = false, wasDown = false, used = false, called = false, shaking = false, lowTold = false, wasWorn = false, saveSettings = false, saveNetNow = false;
  int  testState = 0, botState = 0;                // test: 0 none, 1 on its way, 2 sent, 3 failed. bot: 0 none, 1 checking, 2 works, 3 refused

  void moved(float x, float y, float z, float gx, float gy, float gz) {
    motion.push(x, y, z, gx, gy, gz, shaking);
    FallNews n = motion.news();
    if(n == FALL_SUSPECTED) guard.fall(motion.sinceHit());
    if(n == FALL_GOT_UP)    guard.gotUp();
  }

  void second() {
    motion.second();
    if(motion.last.count != knocks) { knocks = motion.last.count; if(knocks) knockAt = up; }
    const PpgReading& r = ppg.now;
    Guard::Input in;
    if(r.hrOk)   in.hr = r.hr;
    if(r.spo2Ok) in.spo2 = r.spo2;
    in.usualHr = records.usualHr; in.usualSpo2 = records.usualSpo2;
    in.seesMotion = motion.present;
    in.trouble = !hasPpg && !demo ? R_NO_SENSOR : !r.finger ? R_NO_FINGER : r.sqi == 0 ? R_MEASURING : r.still < 0.5f ? R_MOVING
               : r.strength < 0.2f ? R_WEAK : r.contact < 0.4f ? R_SHIFTED : R_LOW_SQI;
    guard.second(in);
    records.second(up, in.hr, in.spo2, guard.state);

    if(guard.alert.asking() && nowMs - buzzedAt >= 5000) { buzzedAt = nowMs; buzz(3, 300); }       // keep asking the wearer

    if(r.finger) { offFor = 0; wasWorn = true; }
    else if(wasWorn && ++offFor == (uint32_t)Limit::OFF_SECONDS) { wasWorn = false; records.add(R_FINGER_OFF, up); }

    if(demo && (++demoFor > 1800 || nowMs - lastAsked > 20000)) stopDemo();       // a forgotten demo: the watch must look after somebody
    if(demo && scenario == "low" && synth.spo2 > 90) synth.spo2 -= 0.5f;
    daily();
  }

  // One quiet message in the evening of a day without alerts. It also shows that the way to the phones works.
  void daily() {
    if(demo || !records.clock.known || !mail.zoneKnown || !dailyOn) return;
    uint32_t now = records.clock.at(up), local = now + mail.zone * 60, day = local / 86400, sec = local % 86400;
    if(sec < 20 * 3600 || sec > 20 * 3600 + 600 || day == dailyFor) return;
    dailyFor = day;
    uint32_t midnight = now - sec;
    for(int i = 0; i < records.logCount; i++) if(records.log[i].t >= midnight && isAlert(records.log[i].kind) && records.log[i].told) return;
    int n = 0, clean = 0; for(int i = 0; i < records.slotCount; i++) if(records.slots[i].t >= midnight) { n++; clean += records.slots[i].clean; }
    if(n) say(2, "No alerts for " + mail.wearer + " today", "The watch was on for " + std::to_string((n + 3) / 6) + " hours, with clear readings " + std::to_string(clean / n) + "% of the time.");
  }

  // ---------------- DEMO ----------------
  void startDemo() {
    flush();
    records.keep = false; records.clear();
    demo = true; demoFor = 0; synth = Synth(); ppg = Ppg(); motion.reset(); guard.reset(); guard.tick(nowMs, up);
    uint32_t now = records.clock.at(up); int zone = mail.zone * 60;
    Synth dice;
    for(int i = Records::SLOTS; i > 0; i--) {
      Slot s = {}; s.t = now - i * Records::SLOT_SECONDS;
      int h = (s.t + zone) % 86400 / 3600; bool night = h >= 22 || h < 7;
      float hr = (night ? 58 : 73) + 4 * sinf(i * 0.05f) + 2 * dice.noise(), sp = (night ? 95.3f : 96.8f) + 0.5f * dice.noise();
      s.clean = (uint8_t)((night ? 90 : 62) + (night ? 7 : 25) * dice.noise());
      s.hr = (uint8_t)hr; s.hrMin = (uint8_t)(hr - 5); s.hrMax = (uint8_t)(hr + 7); s.spo2x2 = (uint8_t)(sp * 2); s.spo2Minx2 = (uint8_t)(sp * 2 - 3);
      s.state = s.clean < 45 ? ST_CANT : ST_OK;
      records.addSlot(s);
    }
    records.learnUsual();
    uint32_t day = now - (now + zone) % 86400;
    std::string who = mail.people.empty() ? "Sara" : mail.people[0].name;
    auto past = [&](uint32_t t, Reason kind, How how, uint32_t id, int told, int sent, int end, int hr, int sp, const char* w = "") {
      Record& r = records.add(kind, 0, id, w); r.t = t; r.how = how; r.told = told; r.sent = sent; r.end = end; r.hr = hr; r.spo2 = sp; };
    past(day - 4 * 86400 + 18 * 3600 + 1260, R_USUAL_HR, H_PRESSED, 1, 0, 0, 9, 103, 96);
    past(day - 2 * 86400 + 3 * 3600 + 780, R_SPO2_LOW, H_ANSWERED, 2, 15, 16, 74, 64, 90, who.c_str());
    past(day - 86400 + 16 * 3600 + 2400, R_FALL, H_UP, 3, 0, 0, 6, 0, 0);
    guard.alert.id = 3;
  }
  void play(const std::string& s) {
    scenario = s;
    synth.shake = s == "moving" ? 1 : 0; synth.finger = s != "off"; synth.spo2 = 97; synth.hr = 74; synth.fall = s == "fall" ? 1 : 0;
    if(s == "sos") guard.sos("");
  }
  void stopDemo() {
    if(!demo) return;
    demo = false; scenario = "";
    ppg = Ppg(); motion.reset(); guard.reset();
    records.keep = true; records.load(disk);
    guard.alert.id = records.lastId();
  }

  // ---------------- WORDS FOR THE FAMILY ----------------
  void share() {                                   // the newest alert, for the courier
    const Alert& a = guard.alert; auto& m = mail.alert;
    m.id = a.id; m.at = records.clock.at(a.at); m.told = records.clock.at(a.told); m.ended = a.ended ? records.clock.at(a.ended) : 0;
    m.kind = a.kind; m.how = a.how; m.hr = round(a.hr); m.spo2 = round(a.spo2); m.by = a.by; m.who = a.who;
    mailRev++;
  }
  void say(int priority, const std::string& title, const std::string& text) { mail.note.rev++; mail.note.priority = priority; mail.note.title = title; mail.note.text = text; mailRev++; }
  void proved(const std::string& name) {
    for(auto& p : mail.people) if(same(p.name, name)) p.ok = records.clock.at(up);
    records.add(R_PHONE_OK, up, 0, name.c_str());
    settingRev++; saveSettings = true;
  }
  uint16_t after(uint32_t t) const { uint32_t d = t - guard.alert.at; return d < 1 ? 1 : d > 65000 ? 65000 : d; }
  static uint8_t round(float v) { return v <= 0 ? 0 : v > 254 ? 255 : (uint8_t)(v + 0.5f); }

  // ---------------- ANSWERS ----------------
  static Reply fail(int code, const char* why) { JsonDocument d; d["error"] = why; return {code, JSON, text(d)}; }
  static Reply ok() { return {200, JSON, "{\"ok\":true}"}; }
  static std::string text(const JsonDocument& d) { std::string s; s.reserve(measureJson(d) + 1); serializeJson(d, s); return s; }
  static float one(float v) { return roundf(v * 10) / 10; }
  static uint32_t number(const char* query, const char* name, uint32_t other) {
    size_t n = strlen(name);
    for(const char* q = query; q && *q; q = strchr(q, '&') ? strchr(q, '&') + 1 : nullptr) if(!strncmp(q, name, n) && q[n] == '=') return strtoul(q + n + 1, nullptr, 10);
    return other;
  }

  Reply live(uint32_t from) {
    JsonDocument d;
    const PpgReading& r = ppg.now; const Alert& a = guard.alert; const Clock& c = records.clock;
    d["boot"] = bootId; d["now"] = c.at(up); d["clock"] = c.known;
    if(mail.zoneKnown) d["zone"] = mail.zone; else d["zone"] = nullptr;
    d["demo"] = scenario; d["name"] = mail.wearer;
    d["state"] = STATE_NAMES[guard.state]; d["reason"] = REASON_NAMES[guard.reason]; d["since"] = c.at(guard.since);
    d["finger"] = r.finger; d["progress"] = r.progress; d["hr"] = one(r.hr); d["spo2"] = one(r.spo2); d["sure"] = r.hrOk && (r.spo2Ok || r.spo2 == 0); d["sqi"] = (int)r.sqi;
    d["ask"] = guard.askSeconds();
    if(a.open) {
      JsonObject o = d["alert"].to<JsonObject>();
      o["id"] = a.id; o["kind"] = REASON_NAMES[a.kind]; o["t"] = c.at(a.at); o["told"] = a.told ? c.at(a.told) : 0; o["sent"] = sentAt ? c.at(sentAt) : 0;
      o["hr"] = round(a.hr); o["spo2"] = round(a.spo2); o["by"] = a.by;
    } else if(a.ended && up - a.ended < 900) {
      JsonObject o = d["last"].to<JsonObject>();
      o["id"] = a.id; o["kind"] = REASON_NAMES[a.kind]; o["t"] = c.at(a.at); o["end"] = c.at(a.ended); o["how"] = HOW_NAMES[a.how]; o["who"] = a.who; o["told"] = a.told > 0;
    }
    d["net"] = online; d["why"] = why; d["address"] = address; d["ready"] = ready(); d["test"] = testState;
    d["light"] = hasPpg || demo; d["motion"] = hasMotion || demo; d["screen"] = hasScreen;
    if(battery >= 0) d["battery"] = battery;
    if(motion.last.count) {
      const FallCheck& f = motion.last; JsonObject o = d["knock"].to<JsonObject>();
      o["t"] = c.at(knockAt); o["hit"] = one(f.hit); o["angle"] = (int)(f.angle + 0.5f); o["drop"] = f.drop; o["still"] = f.still; o["fall"] = f.fall;
    }
    d["revLog"] = records.logRev; d["revHistory"] = records.slotRev; d["revSettings"] = settingRev;
    uint32_t to = ppg.wavePos;
    if(from > to || to - from > 100) from = to > 100 ? to - 100 : 0;
    d["wave"] = to;
    JsonArray w = d["points"].to<JsonArray>();
    for(uint32_t p = from; p < to; p++) w.add(ppg.waveAt(p));
    return {200, JSON, text(d)};
  }

  Reply logList() {                                // one line at a time, so it needs little memory
    std::string s = "[";
    for(int i = 0; i < records.logCount; i++) {
      const Record& r = records.log[i]; JsonDocument d;
      d["t"] = r.t; d["kind"] = REASON_NAMES[r.kind]; d["who"] = r.who;
      if(isAlert(r.kind)) { d["how"] = HOW_NAMES[r.how]; d["told"] = r.told; d["sent"] = r.sent; d["end"] = r.end; d["hr"] = r.hr; d["spo2"] = r.spo2; }
      if(i) s += ',';
      s += text(d);
    }
    return {200, JSON, s + "]"};
  }

  Reply scanList() {
    if(!scanning && (!scannedAt || nowMs - scannedAt > 15000)) scanning = true;
    JsonDocument d; d["busy"] = scanning;
    JsonArray a = d["list"].to<JsonArray>();
    for(auto& s : spots) { JsonObject o = a.add<JsonObject>(); o["ssid"] = s.ssid; o["rssi"] = s.rssi; o["open"] = s.open; }
    return {200, JSON, text(d)};
  }

  // ---------------- SETTINGS ----------------
  bool dailyOn = true;

  std::string settingText(bool file) {
    JsonDocument d;
    d["wearer"] = mail.wearer; d["phone"] = mail.phone; d["silent"] = mail.silent; d["daily"] = dailyOn;
    JsonArray a = d["people"].to<JsonArray>();
    for(auto& p : mail.people) { JsonObject o = a.add<JsonObject>(); o["name"] = p.name; o["ok"] = p.ok; }
    if(file) { if(mail.zoneKnown) d["zone"] = mail.zone; return text(d); }
    d["topic"] = mail.topic; d["wifi"] = net.ssid; d["wifiName"] = wifiName;
    d["telegram"]["state"] = botState; d["telegram"]["bot"] = net.bot; d["telegram"]["code"] = mail.topic.substr(mail.topic.rfind('-') + 1);
    JsonArray c = d["telegram"]["chats"].to<JsonArray>(); for(auto& x : mail.chats) c.add(x.name);
    return text(d);
  }
  std::string netText() {
    JsonDocument n; n["ssid"] = net.ssid; n["pass"] = net.pass; n["ap"] = net.apPass; n["topic"] = mail.topic; n["token"] = mail.token; n["bot"] = net.bot;
    JsonArray a = n["chats"].to<JsonArray>(); for(auto& c : mail.chats) { JsonObject o = a.add<JsonObject>(); o["id"] = c.id; o["name"] = c.name; }
    return text(n);
  }
  void saveNet() { saveNetNow = true; }

  // Takes over what is present and valid. Gives back what is wrong, or null.
  const char* apply(JsonObjectConst in, bool file) {
    std::vector<Person> list;
    JsonArrayConst people = in["people"].is<JsonArrayConst>() ? in["people"] : file ? in["contacts"] : in["people"];      // "contacts": from an earlier version
    if(people.size() > (file ? 8u : 6u)) return "at most 6 people";
    for(JsonObjectConst c : people) {
      Person p; p.name = shorten(c["name"] | "", 23); if(file) p.ok = c["ok"] | 0u;
      if(p.name.empty()) return "a person needs a name";
      for(auto& o : list) if(same(o.name, p.name)) return "two people have the same name";
      for(auto& o : mail.people) if(same(o.name, p.name)) p.ok = o.ok;
      list.push_back(p);
    }
    std::string wearer = shorten(in["wearer"] | mail.wearer.c_str(), 24), phone;
    for(const char* c = in["phone"] | mail.phone.c_str(); *c; c++) if(isdigit((uint8_t)*c) || (*c == '+' && phone.empty())) phone += *c; else if(!strchr(" -()./", *c)) return "a phone number has only digits";
    if(wearer.empty()) return "the name is empty";
    if(phone.size() && (phone.size() < 3 || phone.size() > 16)) return "that phone number is too short or too long";
    if(people) { if(list.size() > 6) list.resize(6); mail.people = list; }
    mail.wearer = wearer; mail.phone = phone;
    mail.silent = in["silent"] | mail.silent; dailyOn = in["daily"] | dailyOn;
    if(file && in["zone"].is<int>()) { mail.zone = in["zone"]; mail.zoneKnown = true; }
    return nullptr;
  }

  static bool plain(const std::string& s) { for(char c : s) if(!isalnum((uint8_t)c) && !strchr(":_-", c)) return false; return true; }
  static bool same(const std::string& a, const std::string& b) { if(a.size() != b.size()) return false; for(size_t i = 0; i < a.size(); i++) if(tolower((uint8_t)a[i]) != tolower((uint8_t)b[i])) return false; return true; }

  // Trims, and cuts without breaking a letter of a longer alphabet in half
  static std::string shorten(const char* text, size_t most) {
    std::string s = text ? text : "";
    size_t a = s.find_first_not_of(" \t\r\n");
    if(a == std::string::npos) return "";
    s = s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
    if(s.size() > most) { size_t n = most; while(n && ((uint8_t)s[n] & 0xC0) == 0x80) n--; s.resize(n); }
    return s;
  }

  bool read(const char* name, std::string& s) {
    size_t n = disk ? disk->size(name) : 0;
    if(!n || n > 8000) return false;
    s.resize(n);
    return disk->load(name, &s[0], n, 0) == n;
  }
};
