// Brings alerts to the family's phones, and their answers back.
//   First way: the free app ntfy. Every phone listens to one secret address.
//   Second way, optional: a Telegram bot of the family.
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
struct Chat   { long long id = 0; std::string name; };

struct Mail {                                      // all that the courier needs. Core keeps it, the network side uses a copy
  std::string wearer = "Mum", phone, topic, token;
  std::vector<Person> people; std::vector<Chat> chats;
  bool silent = true;                              // tell the family when the watch goes silent
  int  zone = 0; bool zoneKnown = false;           // minutes east of London
  struct { uint32_t id = 0, rev = 0, at = 0, told = 0, ended = 0; uint8_t kind = 0, how = 0, hr = 0, spo2 = 0; std::string by, who; } alert;
  struct { uint32_t rev = 0; int priority = 2; std::string title, text; } note;     // evening message, low battery
  uint32_t test = 0;                               // goes up with every test
  uint32_t seen = 0;                               // when the watch was last on before this start
};

struct Found {                                     // what the courier brings back
  enum What { SENT, GOING, PHONE_OK, TEST_SENT, TEST_FAILED, BOT_OK, BOT_REFUSED, JOINED, LEFT } what;
  uint32_t id = 0; std::string who; long long chat = 0;
};

struct Courier {
  std::vector<Found> found;                        // take these after every step
  uint32_t goodAt = 0, badAt = 0;                  // when something last reached the internet, and last failed to

  // Does the most urgent thing and comes back. ms: a running clock. now: the date in seconds, 0 if nobody told it yet.
  //   soon: a question is open or the button is held, so connect already. joining: look for new Telegram members
  void step(const Mail& m, bool soon, bool joining, uint32_t ms, uint32_t now, Web& web) {
    if(m.topic.empty()) return;
    this->web = &web; this->ms = ms;
    if(m.alert.rev != newsRev) { newsRev = m.alert.rev; nextChat = 0; push.wait = chat.wait = 0; }      // news: do not wait because of an old failure
    if(m.alert.id != newsId)   { newsId = m.alert.id; simple = false; }
    bool bot = works(m), loud = m.alert.told && !m.alert.ended, listening = loud || (testAt && ms - testAt < 180000);

    if(push.due(m, ms))                                      sendPush(m);
    else if(bot && m.chats.size() && chat.due(m, ms))        sendChats(m);
    else if(m.test != testDone)                              sendTest(m);
    else if(listening && ms - lookedAt >= (push.times < 3 ? 3000u : 6000u)) {
      lookedAt = ms;
      if(bot && ++turn % 5 == 0 && !chat.rest(ms)) updates(m); else if(!push.rest(ms)) replies(m);     // changing over takes 3 seconds
    }
    else if(soon && !push.rest(ms) && (!open || ms - usedAt > 30000)) { std::string a; get(NTFY "/v1/health", a); }
    else if(soon || (loud && push.times < 3))                return;                 // the rest can wait for the first 2 minutes
    else if(m.token.size() && m.token != goodToken && m.token != badToken && !chat.rest(ms)) checkBot(m);
    else if(m.note.rev != noteDone && !push.rest(ms))        sendNote(m);
    else if(!push.rest(ms) && (!beatAt || ms - beatAt >= 1200000 || m.silent != beating)) beat(m, now, bot);
    else if(bot && joining && !chat.rest(ms) && ms - lookedAt >= 5000) { lookedAt = ms; updates(m); }
    else if(open && !listening && ms - usedAt > 15000)       { web.close(); open = false; }              // gives the memory back
  }

private:
  struct Way {                                     // how far one of the two ways has come
    uint32_t id = 0, rev = 0, at = 0, times = 0;   // the last alert message that was delivered, and how often
    uint32_t failedAt = 0, wait = 0;
    bool rest(uint32_t ms) const { return wait && ms - failedAt < wait; }
    void bad(uint32_t ms, uint32_t most) { wait = wait ? std::min(wait * 2, most) : 1000; failedAt = ms; }
    bool due(const Mail& m, uint32_t ms) const {
      if(!m.alert.told || rest(ms)) return false;
      if(m.alert.id != id || m.alert.rev != rev) return true;
      return !m.alert.ended && ms - at >= (times < 6 ? 60000u : times < 15 ? 360000u : 900000u);         // nobody has answered: again
    }
    void done(const Mail& m, uint32_t ms) { times = m.alert.id == id ? times + 1 : 1; id = m.alert.id; rev = m.alert.rev; at = ms; }
  } push, chat;
  // A bot that has members has worked before, so after a restart there is no need to check first
  bool works(const Mail& m) const { return m.token.size() && (m.token == goodToken || (m.chats.size() && m.token != badToken)); }
  struct Text { std::string title, text; int priority; const char* tag; };

  Web*     web = nullptr;
  uint32_t ms = 0, usedAt = 0, lookedAt = 0, testAt = 0, beatAt = 0, lastOn = 0, testDone = 0, noteDone = 0, turn = 0, newsRev = 0, newsId = 0;
  bool     open = false, beating = false, simple = false;
  size_t   nextChat = 0; long long nextUpdate = 0;
  std::string lastReply, goodToken, badToken;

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
    if(code == 200) { push.wait = 0; return true; }
    if(code == 429) { push.wait = 8000; push.failedAt = ms; }          // too many requests: a place gets free every 5 seconds
    else push.bad(ms, 30000);
    if(code >= 400 && code < 429) simple = true;                       // rather a plain message than none
    return false;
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
    if(works(m)) for(auto& c : m.chats) { if(chat.rest(ms)) break; good |= say(m, c, t.title + "\nPlease tap the button.", "My phone rang", "ok") == 200; }
    if(good) { testAt = ms ? ms : 1; lookedAt = ms; }
    found.push_back({good ? Found::TEST_SENT : Found::TEST_FAILED});
  }

  void sendNote(const Mail& m) {
    if(!publish(m, {m.note.title, m.note.text, m.note.priority, "watch"}, "note")) return;
    noteDone = m.note.rev;
    if(works(m)) for(auto& c : m.chats) { if(chat.rest(ms)) break; say(m, c, m.note.title + "\n" + m.note.text); }
  }

  // A message that ntfy only delivers if the watch does not cancel it in time
  void beat(const Mail& m, uint32_t now, bool bot) {
    if(m.silent) {
      if(!lastOn) lastOn = m.seen;
      if(lastOn && now && now > lastOn + 2400 && !publish(m, {m.wearer + "'s watch is on again", "It was silent" + clock(m, lastOn, "since") + ".", 2, "watch"}, "silent")) return;
      if(!publish(m, {m.wearer + "'s watch is silent", "No news from the watch" + clock(m, now, "since") + ". It may be off, empty or without WiFi. Please call.", 4, "warning"}, "silent", {}, "40m")) return;
      if(now) lastOn = now;
    } else if(beating) { std::string a; if(!note(web->ask("DELETE", NTFY "/" + m.topic + "/silent", "", a))) { push.bad(ms, 30000); return; } }
    beating = m.silent; beatAt = ms ? ms : 1;
    replies(m); if(bot && !chat.rest(ms)) updates(m);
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
      heard(d["message"] | "", "");
    }
  }
  void heard(const char* text, const std::string& name) {             // "go 17 Sara" or "ok Sara"
    unsigned id = 0; int n = 0;
    if(sscanf(text, "go %u %n", &id, &n) == 1 && n) { std::string who = name.size() ? name : text + n; found.push_back({Found::GOING, id, who.empty() ? "Someone" : who}); }
    else if(!strncmp(text, "ok", 2))                { std::string who = name.size() ? name : text[2] ? text + 3 : ""; if(who.size()) found.push_back({Found::PHONE_OK, 0, who}); }
  }

  // ---------------- TELEGRAM ----------------
  int bot(const Mail& m, const char* what, const JsonDocument& d, JsonDocument& out) {
    std::string answer;
    int code = post("https://api.telegram.org/bot" + m.token + "/" + what, d, answer);
    if(code == 200 && deserializeJson(out, answer)) {                  // too long for the watch: leave out this message, or it comes again for ever
      size_t at = answer.find("\"update_id\":");
      if(at != std::string::npos) { nextUpdate = atoll(answer.c_str() + at + 12) + 1; return 400; }
      code = 500;
    }
    if(code == 200) chat.wait = 0; else if(code != 400 && code != 403) chat.bad(ms, 60000);
    return code;
  }
  int say(const Mail& m, const Chat& c, const std::string& text, const char* button = nullptr, const std::string& data = "") {
    JsonDocument d, out;
    d["chat_id"] = c.id; d["text"] = text;
    if(button) { JsonObject b = d["reply_markup"]["inline_keyboard"][0][0].to<JsonObject>(); b["text"] = button; b["callback_data"] = data; }
    int code = bot(m, "sendMessage", d, out);
    if(code == 403) found.push_back({Found::LEFT, 0, c.name, c.id});   // blocked the bot
    return code;
  }
  void sendChats(const Mail& m) {
    Text t = words(m, m.alert.id == chat.id && m.alert.rev == chat.rev ? chat.times : 0);
    std::string s = t.title + "\n" + t.text + (m.phone.empty() ? "" : "\n" + m.phone);
    bool any = nextChat > 0;
    for(; nextChat < m.chats.size(); nextChat++) {
      int code = say(m, m.chats[nextChat], s, m.alert.ended ? nullptr : "I'm going", "go " + std::to_string(m.alert.id));
      if(code == 200) any = true;
      else if(code != 403 && code != 400) return;                      // try again from this one
    }
    nextChat = 0; chat.done(m, ms); lookedAt = ms;
    if(any) found.push_back({Found::SENT, m.alert.id});
  }
  void checkBot(const Mail& m) {
    JsonDocument none, out; none.to<JsonObject>();
    int code = bot(m, "getMe", none, out);
    if(code == 200) { goodToken = m.token; nextUpdate = 0; found.push_back({Found::BOT_OK, 0, out["result"]["username"] | ""}); }
    else if(code == 401 || code == 404) { badToken = m.token; chat.wait = 0; found.push_back({Found::BOT_REFUSED}); }
  }
  void updates(const Mail& m) { for(int i = 0; i < 6 && update(m); i++) {} }
  bool update(const Mail& m) {                     // one at a time, because each can be long. True if there may be more
    JsonDocument d, out;
    d["offset"] = nextUpdate; d["timeout"] = 0; d["limit"] = 1; d["allowed_updates"][0] = "message"; d["allowed_updates"][1] = "callback_query";
    long long before = nextUpdate;
    if(bot(m, "getUpdates", d, out) != 200) return nextUpdate != before;
    for(JsonObjectConst u : out["result"].as<JsonArrayConst>()) {
      nextUpdate = (u["update_id"] | 0LL) + 1;
      JsonObjectConst tap = u["callback_query"], msg = u["message"];
      if(tap) {
        long long from = tap["message"]["chat"]["id"] | 0LL; const char* name = tap["from"]["first_name"] | "Someone";
        if(std::none_of(m.chats.begin(), m.chats.end(), [&](const Chat& c) { return c.id == from; })) continue;   // not one of the family
        heard(tap["data"] | "", name);
        JsonDocument r, x; r["callback_query_id"] = tap["id"]; r["text"] = "Thank you. The others will be told.";
        bot(m, "answerCallbackQuery", r, x);
      } else if(msg) {
        Chat c; c.id = msg["chat"]["id"] | 0LL; c.name = msg["from"]["first_name"] | "Someone";
        std::string text = msg["text"] | "", code = m.topic.substr(m.topic.rfind('-') + 1);
        if(text == "/start " + code) { found.push_back({Found::JOINED, 0, c.name, c.id}); say(m, c, "Hello " + c.name + ". You will get a message here when " + m.wearer + " needs help."); }
        else if(text == "/stop")     { found.push_back({Found::LEFT, 0, c.name, c.id}); }
      }
    }
    return nextUpdate != before;
  }
};
