// The watch's own code with made-up sensors, a pretend home WiFi and a pretend internet.
// tests/sim.js controls it over standard input.
#include <iostream>
#include "fake.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static const struct { Spot spot; const char* pass; } NETS[] = {{{"Home", -52, false}, "sunflower24"}, {{"Al Noor 2G", -71, false}, "x"}, {{"Cafe <b>", -80, true}, ""}, {{"Home", -88, false}, ""}};

int main() {
#ifdef _WIN32
  _setmode(_fileno(stdin), _O_BINARY); _setmode(_fileno(stdout), _O_BINARY);
#endif
  MemoryDisk disk; uint32_t boot = 4711; Synth s; FakeNet net; Board* b = nullptr;
  bool light = true, motion = true, screen = true, button = false, joined = false; int battery = 80; uint32_t wifiRev = 0, joinAt = 0, scanAt = 0;
  auto start = [&] { if(b) { b->c.flush(); net = b->net; delete b; } b = new Board(disk, boot++); b->net = net; b->c.wifiName = "PurePulse-AB12"; b->c.phones = 1; joined = false; wifiRev = joinAt = scanAt = 0; };
  auto step = [&] {
    Core& c = b->c; uint32_t ms = b->ms;
    if(c.wifiRev != wifiRev) { wifiRev = c.wifiRev; joined = false; joinAt = c.net.ssid.empty() ? 0 : ms + 3000; }
    if(joinAt && ms >= joinAt) { joinAt = 0; c.why = "missing"; for(auto& n : NETS) if(c.net.ssid == n.spot.ssid && !joined) { joined = c.net.pass == n.pass; c.why = joined ? "" : "password"; } }
    if(c.scanning && !scanAt) scanAt = ms + 1500;
    if(scanAt && ms >= scanAt) { scanAt = 0; c.spots.clear(); for(auto& n : NETS) c.spots.push_back(n.spot); c.scanning = false; c.scannedAt = ms; }
    b->online = joined; c.online = c.net.ssid.empty() ? 0 : !joined ? 1 : b->net.up ? 3 : 2; c.address = joined ? "192.168.1.23" : "";
    c.hasMotion = motion; c.hasScreen = screen; c.setBattery(battery);
    s.next(); if(light) { c.hasPpg = true; c.light(s.red, s.ir); } else c.lightLost();
    if(motion) c.accel(s.x, s.y, s.z, s.gx);
    c.button(button, ms); b->tick();
    if(ms % 5000 == 0) c.flush();
  };
  start();
  std::string line;
  while(std::getline(std::cin, line)) {
    std::string word = line.substr(0, line.find(' ')), rest = line.size() > word.size() ? line.substr(word.size() + 1) : "", answer; const char* type = "-"; int code = 200;
    if(word == "RUN") for(int i = atoi(rest.c_str()); i > 0; i -= 10) step();
    if(word == "SET") {
      char k[16]; float v = 0; sscanf(rest.c_str(), "%15s %f", k, &v); std::string n = k; Core& c = b->c;
      if(n == "hr") s.hr = v; if(n == "spo2") s.spo2 = v; if(n == "finger") s.finger = v; if(n == "shake") s.shake = v; if(n == "fall") { if(!v && s.fall) c.guard.gotUp(); s.fall = v; }
      if(n == "light") light = v; if(n == "motion") motion = v; if(n == "screen") screen = v; if(n == "battery") battery = v; if(n == "button") button = v;
      if(n == "internet") b->net.up = v; if(n == "refuse") b->net.refuse = v; if(n == "restart") start();
      if(n == "tap" && v < c.mail.people.size()) b->net.tap((c.guard.alert.told && c.guard.alert.open ? "go " + std::to_string(c.guard.alert.id) + " " : "ok ") + c.mail.people[(int)v].name);
      if(n == "join") b->net.updates.push_back("\"message\":{\"chat\":{\"id\":77},\"from\":{\"first_name\":\"Rosa\"},\"text\":\"/start " + c.mail.topic.substr(13) + "\"}");
    }
    if(word == "GET" || word == "POST") {
      char path[64], query[64]; int n = 0; sscanf(rest.c_str(), "%63s %63s %d", path, query, &n);
      std::string body(n, 0); if(n) std::cin.read(&body[0], n);
      Reply r = b->c.handle(word.c_str(), path, query, body.c_str()); code = r.code; type = r.type;
      answer = r.history ? std::string((const char*)b->c.records.slots, b->c.records.slotCount * sizeof(Slot)) : r.body;
    }
    if(word == "PUSHES") { JsonDocument d; d.to<JsonArray>(); for(auto& m : b->net.pushes) { JsonObject o = d.add<JsonObject>(); o["title"] = m.title; o["text"] = m.text; o["priority"] = m.priority; o["later"] = m.later; o["buttons"] = m.buttons.size(); } serializeJson(d, answer); type = "application/json"; }
    printf("%d %s %d\n", code, type, (int)answer.size()); fwrite(answer.data(), 1, answer.size(), stdout); fflush(stdout);
  }
}
