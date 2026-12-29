// Brings alerts to the family's phones, and their answers back.
// They have the free app ntfy, and every phone listens to one secret address.
// It compares what the family should know with what was delivered. So nothing is
// lost when the internet comes and goes, and old news never follows new news.
// No Arduino code in here: the PC tests run it against a pretend internet.
#pragma once
#include <ArduinoJson.h>
#include <algorithm>
#include <string>
#include <vector>
#include "guard.h"
#include "records.h"

#define NTFY "https://ntfy.sh"

struct Web {                                       // one secure connection at a time
  // Gives the answer's status, 0 = no connection. The connection stays open for the next request.
  virtual int  ask(const char* method, const std::string& url, const std::string& body, std::string& answer) = 0;
  virtual void close() = 0;
};

struct Person { std::string name; uint32_t ok = 0; };       // ok: when their phone last proved that it rings

struct Mail {                                      // all that the courier needs. Core keeps it, the network side uses a copy
  std::string wearer = "Mum", phone, topic;
  std::vector<Person> people;
  bool silent = true;                              // tell the family when the watch goes silent
  int  zone = 0; bool zoneKnown = false;           // minutes east of London
  struct { uint32_t id = 0, rev = 0, at = 0, told = 0, ended = 0; uint8_t kind = 0, how = 0, hr = 0, spo2 = 0; std::string by, who; } alert;
  struct { uint32_t rev = 0; int priority = 2; std::string title, text; } note;     // evening message, low battery
  uint32_t test = 0;                               // goes up with every test
  uint32_t seen = 0;                               // when the watch was last on before this start
};

struct Found {                                     // what the courier brings back
  enum What { SENT, GOING, PHONE_OK, TEST_SENT, TEST_FAILED } what;
  uint32_t id = 0; std::string who;
};

struct Courier {
  std::vector<Found> found;                        // take these after every step
  uint32_t goodAt = 0, badAt = 0;                  // when something last reached the internet, and last failed to
  uint32_t full = 0;                               // ntfy's free messages of the day are used up: the date when there are new ones, or 0

  static constexpr uint32_t RENEW = 3600000, SILENT = 7200;        // the message about a silent watch: moved on every hour (ms), delivered after 2 hours (s)

  // Does the most urgent thing and comes back. ms: a running clock. now: the date in seconds, 0 if nobody told it yet.
  //   soon: a question is open or the button is held, so connect already
  void step(const Mail& m, bool soon, uint32_t ms, uint32_t now, Web& web) {
    if(m.topic.empty()) return;
    this->web = &web; this->ms = ms;
    if(m.alert.rev != newsRev) { newsRev = m.alert.rev; push.wait = 0; }      // news: do not wait because of an old failure
    if(m.alert.id != newsId)   { newsId = m.alert.id; simple = false; }
    bool listening = loud(m) || (testAt && ms - testAt < 180000);

    if(push.due(m, ms))                                      sendPush(m);
    else if(m.test != testDone)                              sendTest(m);
    else if(listening && ms - lookedAt >= (push.times < 5 ? 3000u : 6000u)) {
      lookedAt = ms;
      if(!push.rest(ms)) replies(m);
    }
    else if(soon && !push.rest(ms) && (!open || ms - usedAt > 30000)) { std::string a; if(!get(NTFY "/v1/health", a)) push.bad(ms, 4000); }
    else if(soon || (loud(m) && push.times < 5))               return;                 // the rest can wait for the first 2 minutes
    else if(m.note.rev != noteDone && !push.rest(ms))        sendNote(m);
    else if(!push.rest(ms) && (!beatAt || ms - beatAt >= RENEW || m.silent != beating)) beat(m, now);
    else if(!countedAt || ms - countedAt >= (full ? 300000u : 900000u)) count();
    else if(open && !listening && ms - usedAt > 15000)       { web.close(); open = false; }              // gives the memory back
  }

private:
  struct {                                         // how far the news of the alert has come
    uint32_t id = 0, rev = 0, at = 0, times = 0;   // the last alert message that was delivered, and how often
    uint32_t failedAt = 0, wait = 0;
    bool rest(uint32_t ms) const { return wait && ms - failedAt < wait; }
    void bad(uint32_t ms, uint32_t most) { wait = wait ? std::min(wait * 2, most) : 1000; failedAt = ms; }
    bool due(const Mail& m, uint32_t ms) const {
      if(!m.alert.told || rest(ms)) return false;
      if(m.alert.id != id || m.alert.rev != rev) return true;
      // Nobody has answered: again. Soon at first, because a push to an iPhone is sometimes lost on its way
      bool urgent = !isReading(m.alert.kind) || isFloor(m.alert.kind);
      return !m.alert.ended && ms - at >= (urgent && times < 3 ? 20000u : times < 6 ? 60000u : times < 15 ? 360000u : 900000u);
    }
    void done(const Mail& m, uint32_t ms) { times = m.alert.id == id ? times + 1 : 1; id = m.alert.id; rev = m.alert.rev; at = ms; }
  } push;
  static bool loud(const Mail& m) { return m.alert.told && !m.alert.ended; }                             // somebody must come
  struct Text { std::string title, text; int priority; const char* tag; };

  Web*     web = nullptr;
  uint32_t ms = 0, usedAt = 0, lookedAt = 0, testAt = 0, beatAt = 0, countedAt = 0, lastOn = 0, testDone = 0, noteDone = 0, newsRev = 0, newsId = 0;
  bool     open = false, beating = false, simple = false;
  std::string lastReply;

  // ---------------- WORDS ----------------
  static std::string clock(const Mail& m, uint32_t t, const char* before) {        // " at 14:02", or nothing when the time is not known
    if(!m.zoneKnown || t < REAL_TIME) return "";
    uint32_t s = (t + m.zone * 60) % 86400; char b[24];
    snprintf(b, sizeof(b), " %s %02d:%02d", before, (int)(s / 3600), (int)(s / 60 % 60));
    return b;
  }
  static const char* what(uint8_t kind) {
    static const char* const W[] = {"", "oxygen is low", "heart rate is high", "heart rate is low", "heart rate is unusual", "oxygen is lower than usual",
      "oxygen is very low", "heart rate is very high", "heart rate is very low", "possible fall", "call for help"};
    return kind <= R_SOS ? W[kind] : "";
  }
  static Text words(const Mail& m, uint32_t times) {
    const auto& a = m.alert; const std::string& w = m.wearer; Text t;
    std::string at = clock(m, a.at, "at"), call = m.phone.empty() ? "" : " Tap here to call.";
    if(a.ended) {
      std::string it = std::string(what(a.kind)) + at;
      t.priority = 3; t.tag = "white_check_mark";
      if(a.how == H_ANSWERED)      { t.title = a.who + " is going to " + w; t.text = "The alert was: " + it + "."; }
      else if(a.how == H_WEARER)   { t.title = w + " pressed \"I'm OK\""; t.text = "Before that: " + it + ". Please still call." + call; }
      else                         { t.title = w + ": readings are normal again"; t.text = "The alert was: " + it + "."; }
      return t;
    }
    t.priority = isReading(a.kind) && !isFloor(a.kind) ? 4 : 5; t.tag = "rotating_light";
    if(a.kind == R_FALL)     { t.title = w + " may have fallen"; t.text = "No answer on the watch" + clock(m, a.at, "since") + "."; }
    else if(a.kind == R_SOS) { t.title = w + " needs help"; t.text = (a.by.empty() ? "The red button was held" : a.by + " asked for help on a phone") + at + "."; }
    else {
      t.title = w + ": " + what(a.kind); t.text = "Measured" + at + ":";
      if(a.hr)   t.text += " heart rate " + std::to_string(a.hr);
      if(a.spo2) t.text += std::string(a.hr ? "," : "") + " oxygen " + std::to_string(a.spo2) + "%";
      t.text += isFloor(a.kind) ? "." : ". No answer on the watch.";
    }
    if(times) t.text = "Nobody has answered yet. " + t.text;
    t.text += call + " Who is going?";
    return t;
  }

  // ---------------- NTFY ----------------
  int post(const std::string& url, const JsonDocument& d, std::string& answer) { std::string s; serializeJson(d, s); return note(web->ask("POST", url, s, answer)); }
  int get(const std::string& url, std::string& answer) { return note(web->ask("GET", url, "", answer)); }
  int note(int code) { usedAt = ms; open = code > 0; if(code > 0) goodAt = ms; else badAt = ms; return code; }

  bool publish(const Mail& m, const Text& t, const std::string& chain, const std::vector<std::pair<std::string, std::string>>& buttons = {}, const char* later = nullptr) {
    JsonDocument d; std::string answer;
    d["topic"] = m.topic; d["title"] = t.title; d["message"] = t.text; d["priority"] = t.priority; d["tags"][0] = t.tag; d["sequence_id"] = chain;
    if(later) d["delay"] = later;
    if(m.phone.size() && !simple) d["click"] = "tel:" + m.phone;
    if(!simple) for(auto& b : buttons) {
      JsonObject o = d["actions"].add<JsonObject>();
      o["action"] = "http"; o["label"] = b.first; o["url"] = NTFY "/" + m.topic + "-r"; o["method"] = "POST"; o["body"] = b.second; o["clear"] = true;
    }
    int code = post(NTFY "/", d, answer);
    if(code == 200) { push.wait = 0; full = 0; return true; }
    if(code == 429) {                                                  // too many in a row (a place gets free every 5 seconds), or too many today
      uint32_t before = push.wait; count();
      push.wait = full ? std::min<uint32_t>(std::max<uint32_t>(before * 2, 8000), loud(m) ? 60000 : 600000) : 8000; push.failedAt = ms;
    }
    else push.bad(ms, loud(m) ? 4000 : 30000);                         // in an alert the internet may be back any second
    if(code >= 400 && code < 429) simple = true;                       // rather a plain message than none
    return false;
  }

  // How many messages are left today? Asking costs none
  void count() {
    countedAt = ms ? ms : 1; std::string a;
    if(get(NTFY "/v1/account", a) != 200) return;
    size_t left = a.find("\"messages_remaining\":"), until = a.find("\"reset_at\":");
    if(left == std::string::npos) return;
    bool none = atol(a.c_str() + left + 21) <= 0;
    if(full && !none) push.wait = 0;
    full = !none ? 0 : until == std::string::npos ? 1 : strtoul(a.c_str() + until + 11, nullptr, 10);
  }

  void sendPush(const Mail& m) {
    std::vector<std::pair<std::string, std::string>> b; std::string go = "go " + std::to_string(m.alert.id) + " ";
    if(!m.alert.ended) {
      size_t n = m.people.size(), named = n > 3 ? 2 : n;               // ntfy shows three buttons at most
      for(size_t i = 0; i < named; i++) b.push_back({m.people[i].name + " is going", go + m.people[i].name});
      if(named < n || !n) b.push_back({"I'm going", go + "Someone"});
    }
    if(!publish(m, words(m, m.alert.id == push.id && m.alert.rev == push.rev ? push.times : 0), "alert-" + std::to_string(m.alert.id), b)) return;
    push.done(m, ms); lookedAt = ms;
    found.push_back({Found::SENT, m.alert.id});
  }

  void sendTest(const Mail& m) {
    testDone = m.test;
    bool good = false;
    Text t = {"Test: this phone rings for " + m.wearer, m.people.size() ? "Tap your name, so the watch knows that your phone rings." : "It works.", 5, "bell"};
    for(size_t from = 0; from == 0 || from < m.people.size(); from += 3) {
      std::vector<std::pair<std::string, std::string>> b;
      for(size_t i = from; i < std::min(from + 3, m.people.size()); i++) b.push_back({m.people[i].name, "ok " + m.people[i].name});
      good = publish(m, t, "test-" + std::to_string(from / 3), b) || publish(m, t, "test-" + std::to_string(from / 3), b);
      if(!good) break;
    }
    if(good) { testAt = ms ? ms : 1; lookedAt = ms; }
    found.push_back({good ? Found::TEST_SENT : Found::TEST_FAILED});
  }

  void sendNote(const Mail& m) {
    if(!publish(m, {m.note.title, m.note.text, m.note.priority, "watch"}, "note")) return;
    noteDone = m.note.rev;
  }

  // A message that ntfy only delivers if the watch does not cancel it in time
  void beat(const Mail& m, uint32_t now) {
    if(m.silent) {
      if(!lastOn) lastOn = m.seen;
      if(lastOn && now && now > lastOn + SILENT && !publish(m, {m.wearer + "'s watch is on again", "It was silent" + clock(m, lastOn, "since") + ".", 2, "watch"}, "silent")) return;
      if(!publish(m, {m.wearer + "'s watch is silent", "No news from the watch" + clock(m, now, "since") + ". It may be off, empty or without WiFi. Please call.", 4, "warning"}, "silent", {}, "2h")) return;
      if(now) lastOn = now;
    } else if(beating) { std::string a; if(!note(web->ask("DELETE", NTFY "/" + m.topic + "/silent", "", a))) { push.bad(ms, 30000); return; } }
    beating = m.silent; beatAt = ms ? ms : 1;
    replies(m);
  }

  // Taps on the buttons arrive at a second secret address
  void replies(const Mail& m) {
    std::string all;
    int code = get(NTFY "/" + m.topic + "-r/json?poll=1&since=" + (lastReply.empty() ? "10m" : lastReply), all);
    if(code != 200) { push.bad(ms, 15000); return; }
    push.wait = 0;
    for(size_t a = 0; a < all.size(); ) {
      size_t e = std::min(all.find('\n', a), all.size());
      JsonDocument d; bool good = !deserializeJson(d, all.data() + a, e - a); a = e + 1;
      if(!good || strcmp(d["event"] | "", "message")) continue;
      lastReply = d["id"] | "";
      heard(d["message"] | "");
    }
  }
  void heard(const char* text) {             // "go 17 Sara" or "ok Sara"
    unsigned id = 0; int n = 0;
    if(sscanf(text, "go %u %n", &id, &n) == 1 && n) { std::string who = text + n; found.push_back({Found::GOING, id, who.empty() ? "Someone" : who}); }
    else if(!strncmp(text, "ok", 2))                { std::string who = text[2] ? text + 3 : ""; if(who.size()) found.push_back({Found::PHONE_OK, 0, who}); }
  }

};
