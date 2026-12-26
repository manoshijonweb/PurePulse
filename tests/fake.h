// A board with made-up sensors, a pretend flash and a pretend internet. Used by all PC tests.
#pragma once
#include <cstdio>
#include <map>
#include "../PurePulse_C3/core.h"

struct MemoryDisk : Disk {
  std::map<std::string, std::string> f;
  bool save(const char* n, const void* d, size_t k) override { f[n].assign((const char*)d, k); return true; }
  bool append(const char* n, const void* d, size_t k) override { f[n].append((const char*)d, k); return true; }
  size_t size(const char* n) override { return f.count(n) ? f[n].size() : 0; }
  size_t load(const char* n, void* d, size_t most, size_t from) override { if(!f.count(n) || from > f[n].size()) return 0; size_t k = std::min(most, f[n].size() - from); memcpy(d, f[n].data() + from, k); return k; }
  void remove(const char* n) override { f.erase(n); }
};

// ntfy.sh and api.telegram.org, as far as the watch uses them
struct FakeNet : Web {
  struct Message { uint32_t ms; std::string to, title, text, chain, later, click; int priority; std::vector<std::string> buttons, bodies; };
  std::vector<Message> pushes, chats;              // what arrived at the phones
  std::vector<std::string> taps, updates;          // what the phones sent back
  bool up = true, telegram = true, picky = false, limit = false, refuse = false; int asked = 0, opened = 0, cancelled = 0, tapsRead = 0; uint32_t ms = 0; std::string host;

  void tap(const std::string& text) { taps.push_back(text); }
  int ask(const char* method, const std::string& url, const std::string& body, std::string& answer) override {
    asked++;
    std::string to = url.substr(8, url.find('/', 8) - 8), path = url.substr(8 + to.size());
    if(!up || (to != "ntfy.sh" && !telegram)) { host = ""; return 0; }
    if(host != to) { host = to; opened++; }
    JsonDocument d; if(body.size() && deserializeJson(d, body)) return 400;
    if(to == "ntfy.sh") {
      if(path == "/v1/health") return 200;
      if(!strcmp(method, "DELETE")) { cancelled++; return 200; }
      size_t since = path.find("since=");
      if(since != std::string::npos) {
        int from = path[since + 6] == '1' && path[since + 7] == '0' ? 0 : atoi(path.c_str() + since + 7) + 1;
        for(int i = from; i < (int)taps.size(); i++) { JsonDocument m; m["id"] = "x" + std::to_string(i); m["event"] = "message"; m["message"] = taps[i]; std::string s; serializeJson(m, s); answer += s + "\n"; }
        return 200;
      }
      if(limit) return 429;
      if(picky && (d["actions"].is<JsonArray>() || d["click"].is<const char*>())) return 400;
      Message m = {ms, d["topic"] | "", d["title"] | "", d["message"] | "", d["sequence_id"] | "", d["delay"] | "", d["click"] | "", d["priority"] | 0};
      for(JsonObject a : d["actions"].as<JsonArray>()) { m.buttons.push_back(a["label"]); m.bodies.push_back(a["body"]); }
      pushes.push_back(m);
      return 200;
    }
    if(refuse) return 401;
    std::string what = path.substr(path.rfind('/') + 1);
    if(what == "getMe") { answer = "{\"ok\":true,\"result\":{\"username\":\"ahana_family_bot\"}}"; return 200; }
    if(what == "sendMessage") { Message m = {ms, std::to_string(d["chat_id"] | 0LL), "", d["text"] | ""}; if(d["reply_markup"].is<JsonObject>()) m.bodies.push_back(d["reply_markup"]["inline_keyboard"][0][0]["callback_data"]); chats.push_back(m); }
    if(what == "getUpdates") { answer = "{\"ok\":true,\"result\":["; int from = d["offset"] | 0; for(int i = std::max(from - 1, 0); i < std::min((int)updates.size(), std::max(from - 1, 0) + (d["limit"] | 100)); i++) answer += (answer.back() == '[' ? "" : ",") + ("{\"update_id\":" + std::to_string(i + 1)) + "," + updates[i] + "}"; answer += "]}"; if(answer.size() > 8000) answer.resize(8000); return 200; }
    answer = "{\"ok\":true,\"result\":{}}";
    return 200;
  }
  void close() override { host = ""; }
  const Message& last(const char* chain) const { static const Message none = {}; for(size_t i = pushes.size(); i-- > 0; ) if(!pushes[i].chain.rfind(chain, 0)) return pushes[i]; return none; }
  int loud() const { int n = 0; for(auto& m : pushes) n += m.later.empty() && m.priority >= 4 && m.chain.rfind("alert", 0) == 0; return n; }
};

inline uint32_t dice() { static uint32_t s = 1; return (s = s * 1664525u + 1013904223u) >> 3; }

struct Board {
  MemoryDisk own; MemoryDisk& disk; Core& c; Synth s; uint32_t ms = 0; bool motion = true;
  FakeNet net; Courier courier; Mail mail; uint32_t mailRev = 0; bool online = false, watched = true;      // watched: a page is open
  Board() : Board(own) {}
  explicit Board(MemoryDisk& d, uint32_t boot = 1) : disk(d), c(*new Core) { c.begin(&d, boot, dice); c.hasPpg = c.hasMotion = true; }
  ~Board() { delete &c; }
  // On the home WiFi with internet, and Sara and Omar are in the list
  void connect() {
    post("/api/time", "{\"t\":1798117000,\"zone\":0}"); post("/api/settings", "{\"wearer\":\"Mum\",\"phone\":\"+971 50 123\",\"people\":[{\"name\":\"Sara\"},{\"name\":\"Omar\"}]}");
    post("/api/wifi", "{\"ssid\":\"Home\",\"pass\":\"12345678\"}"); online = true; c.online = 3;
  }
  void tick() {
    ms += 10; if(watched) c.lastAsked = ms;
    c.step(ms);
    if(!online || ms % 100) return;
    if(mailRev != c.mailRev) { mailRev = c.mailRev; mail = c.mail; }
    net.ms = ms;
    courier.step(mail, c.soon(), c.joinAt && ms - c.joinAt < 600000, ms, c.records.clock.known ? c.records.clock.at(c.up) : 0, net);
    for(auto& f : courier.found) c.take(f);
    courier.found.clear();
  }
  void run(float seconds) { for(int i = 0; i < seconds * 100 - 0.5f; i++) { s.next(); c.light(s.red, s.ir); if(motion) c.accel(s.x, s.y, s.z, s.gx); tick(); } }
  // The same with a chosen posture and turning speed
  void lie(float seconds, float x, float y, float z, float turn = 0) { for(int i = 0; i < seconds * 100 - 0.5f; i++) { s.next(); c.light(s.red, s.ir); c.accel(x + 0.01f * s.noise(), y, z, turn); tick(); } }
  void hold(int forMs) { for(int i = 0; i < forMs; i += 10) { c.button(true, ms); run(0.01f); } for(int i = 0; i < 3; i++) { c.button(false, ms); run(0.01f); } }
  int post(const char* path, const char* body = "{}") { return c.handle("POST", path, "", body).code; }
  std::string get(const char* path) { return c.handle("GET", path, "", "").body; }
  bool live(const char* part) { return get("/api/live").find(part) != std::string::npos; }
  const Record* last() const { for(int i = c.records.logCount - 1; i >= 0; i--) if(isAlert(c.records.log[i].kind)) return &c.records.log[i]; return nullptr; }
  int alerts() const { int n = 0; for(int i = 0; i < c.records.logCount; i++) n += isAlert(c.records.log[i].kind); return n; }
  int told() const { int n = 0; for(int i = 0; i < c.records.logCount; i++) n += isAlert(c.records.log[i].kind) && c.records.log[i].told; return n; }
};
