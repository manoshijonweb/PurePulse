// Tests of everything in the watch that is not hardware. Run with: sh tests/run.sh
#include "fake.h"
#include "../PurePulse_C3/screen.h"

static int failed = 0, passed = 0;
#define CHECK(ok, ...) do { if(ok) passed++; else { failed++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while(0)
#define ALERT b.c.guard.alert

void signals() {
  float worstHr = 0, worstSp = 0;
  for(int hr = 42; hr <= 180; hr += 6) for(float sp : {80.0f, 88.0f, 92.0f, 97.0f}) {
    Board b; b.s.hr = hr; b.s.spo2 = sp; b.run(16);
    const PpgReading& r = b.c.ppg.now;
    CHECK(r.hrOk && r.spo2Ok, "hr %d spo2 %.0f not trusted: sqi %.0f (%.2f %.2f %.2f %.2f)", hr, sp, r.sqi, r.strength, r.rhythm, r.contact, r.still);
    worstHr = std::max(worstHr, fabsf(r.hr - hr)); worstSp = std::max(worstSp, fabsf(r.spo2 - sp));
  }
  CHECK(worstHr < 3, "heart rate off by %.1f", worstHr); CHECK(worstSp < 1.5f, "oxygen off by %.1f", worstSp);
  printf("  largest error with a clean made-up signal: %.1f bpm, %.1f%% oxygen\n", worstHr, worstSp);

  { Board b; b.s.finger = false; b.run(20); CHECK(b.c.guard.state == ST_CANT && b.c.guard.reason == R_NO_FINGER, "no finger: %s", REASON_NAMES[b.c.guard.reason]); CHECK(!b.c.ppg.now.hr, "a pulse without a finger"); }
  { Board b; b.s.shake = 1; b.run(20); CHECK(b.c.guard.state == ST_CANT && b.c.guard.reason == R_MOVING, "moving: %s", REASON_NAMES[b.c.guard.reason]); }
  { Board b; b.run(15); b.c.lightLost(); for(int i = 0; i < 300; i++) b.tick(); CHECK(b.c.guard.state == ST_UNKNOWN && b.c.guard.reason == R_NO_SENSOR, "sensor unplugged: %s", STATE_NAMES[b.c.guard.state]); }
  { Board b; b.run(15); b.s.shake = 1; b.run(3); CHECK(b.c.guard.state == ST_OK, "a short movement changed OK to %s", STATE_NAMES[b.c.guard.state]); b.run(12); CHECK(b.c.guard.state == ST_CANT, "still OK after 15 s without a clear reading"); }
  // Only noise must never be trusted
  int trusted = 0; Synth dice; Board n;
  for(int i = 0; i < 12000; i++) { n.c.light(100000 + 300 * dice.noise(), 120000 + 300 * dice.noise()); n.c.accel(0, 0, 1); n.tick(); if(i % 25 == 0) trusted += n.c.ppg.now.hrOk; }
  CHECK(trusted == 0, "noise was trusted %d times", trusted);
}

void alerts() {
  { // low oxygen: must last 30 s, asks for 15 s, then the family
    Board b; b.connect(); b.run(15); CHECK(b.c.guard.state == ST_OK, "not OK at the start");
    b.s.spo2 = 90; b.run(20); CHECK(b.c.guard.state == ST_WATCH && !b.alerts(), "low oxygen: %s, %d alerts", STATE_NAMES[b.c.guard.state], b.alerts());
    b.run(25); CHECK(ALERT.asking() && ALERT.kind == R_SPO2_LOW, "does not ask"); CHECK(b.c.guard.state == ST_WATCH && b.c.guard.askSeconds() > 0, "asking looks like an alarm");
    b.run(16); CHECK(ALERT.told && b.c.guard.state == ST_ALERT, "family not told"); CHECK(b.net.loud() == 1 && b.net.pushes.back().priority == 4, "message: %d", b.net.loud());
    CHECK(b.post("/api/answer", "{\"who\":\"Sara\",\"id\":99}") == 409, "wrong alert closed"); CHECK(b.post("/api/answer", "{}") == 400, "closed without a name");
    CHECK(b.post("/api/answer", "{\"who\":\"Sara\",\"id\":1}") == 200 && !ALERT.open, "not closed"); CHECK(b.last()->how == H_ANSWERED && !strcmp(b.last()->who, "Sara"), "the name is lost");
    b.run(200); CHECK(!ALERT.open, "asked again too soon"); b.s.spo2 = 84; b.run(25); CHECK(ALERT.told && ALERT.kind == R_SPO2_FLOOR, "a worse problem stayed quiet"); }
  { Board b; b.run(15); b.s.spo2 = 84; b.run(25); CHECK(ALERT.told && ALERT.kind == R_SPO2_FLOOR, "very low oxygen must tell the family at once"); }
  { Board b; b.run(15); b.s.hr = 150; b.run(25); CHECK(ALERT.told && ALERT.kind == R_HR_HIGH_FLOOR, "fast heart: %s", REASON_NAMES[ALERT.kind]); }
  { Board b; b.run(15); b.s.spo2 = 90; b.run(46); CHECK(ALERT.asking(), "does not ask"); b.hold(300); CHECK(!ALERT.open && b.last()->how == H_PRESSED && !b.told(), "a press did not stop the question"); }
  { Board b; b.run(15); b.s.spo2 = 90; b.run(44); CHECK(ALERT.asking(), "does not ask"); b.s.spo2 = 97; b.run(14); CHECK(b.last()->how == H_RECOVERED && !b.told(), "normal again, but it went on: %s", HOW_NAMES[b.last()->how]); }
  { Board b; b.run(15); b.s.spo2 = 90; b.run(65); CHECK(ALERT.told, "not told"); b.s.spo2 = 97; b.run(80); CHECK(b.last()->how == H_RECOVERED, "did not recover"); }
  { Board b; b.connect(); b.run(15); b.s.spo2 = 90; b.run(65); int id = ALERT.id; b.hold(2200); CHECK(ALERT.kind == R_SOS && ALERT.told && (int)ALERT.id == id, "SOS during an alert"); b.run(1); CHECK(b.net.pushes.back().title == "Mum needs help", "SOS not passed on"); }
  { Board b; b.connect(); b.run(15); b.hold(2200); CHECK(ALERT.kind == R_SOS && ALERT.told, "SOS"); b.run(3); b.hold(200); b.run(1); CHECK(!ALERT.open && b.last()->how == H_WEARER, "a press after SOS"); CHECK(b.net.pushes.back().title.find("pressed") != std::string::npos && b.net.pushes.back().text.find("Please still call") != std::string::npos, "the family does not hear about the press"); }
  { Board b; b.run(15); b.hold(1800); CHECK(!ALERT.open, "SOS too early"); b.hold(2100); CHECK(ALERT.kind == R_SOS, "SOS after two seconds"); }
  { Board b; b.run(5); for(int i = 0; i < 20; i++) { b.c.button(i % 2, b.ms); b.run(0.01f); } CHECK(b.c.view == 0, "a bouncing contact counted as a press"); }
  { // without the movement sensor a short shake must not raise an alarm, but a lasting low reading must
    Board b; b.motion = false; b.run(15); b.s.shake = 1; b.run(12); b.s.shake = 0; b.run(20); CHECK(!b.alerts(), "a shake without the movement sensor caused an alert");
    b.s.spo2 = 82; b.run(60); CHECK(ALERT.kind == R_SPO2_FLOOR, "low oxygen without the movement sensor"); }
  { Board b; b.run(15); b.s.shake = 0.8f; b.run(200); CHECK(!b.alerts(), "walking caused an alert"); }
}

void falls() {
  { // the whole way: impact, question after a moment, message 10 seconds after the impact
    Board b; b.connect(); b.run(15); b.s.fall = 1; b.run(0.40f); uint32_t hit = b.ms - 40; b.run(2.2f); CHECK(ALERT.asking() && ALERT.kind == R_FALL && b.c.guard.state == ST_WATCH, "fall not noticed");
    CHECK(b.live("\"ask\":8"), "the page does not count down"); CHECK(!b.net.loud(), "no time to get up"); CHECK(b.net.host == "ntfy.sh", "the line is not opened while it asks");
    b.run(8.4f); CHECK(ALERT.told && b.net.loud() == 1, "family not told"); float after = b.net.loud() ? (b.net.pushes.back().ms - hit) / 1000.0f : 99; printf("  message leaves %.1f s after the impact\n", after); CHECK(after > 9.5f && after < 10.6f, "%.1f s", after);
    const auto& m = b.net.pushes.back(); CHECK(m.priority == 5 && m.title == "Mum may have fallen" && m.click == "tel:+97150123" && m.buttons.size() == 2 && m.buttons[0] == "Sara is going", "message: %s", m.title.c_str());
    CHECK(b.c.buzzer(0) && !b.c.buzzer(3000) && b.c.led(0), "no alarm light"); }
  { Board b; b.run(15); b.s.fall = 1; b.run(5); b.hold(200); b.run(20); CHECK(b.last()->how == H_PRESSED && !b.told(), "a press did not stop the question"); }
  { Board b; b.run(15); b.s.fall = 1; b.run(5); b.hold(2500); CHECK(ALERT.kind == R_SOS && ALERT.told, "holding on after a fall must call for help"); }
  { // the floor presses the button in the moment of the fall
    Board b; b.run(15); b.s.fall = 1; b.run(0.37f); for(int i = 0; i < 20; i++) { b.c.button(true, b.ms); b.run(0.01f); } b.c.button(false, b.ms); b.run(0.01f); b.c.button(false, b.ms); b.run(12); CHECK(b.told() == 1, "the fall itself answered the question"); }
  { Board b; b.s.shake = 1; b.run(120); CHECK(!b.alerts(), "waving looks like a fall"); }
  { Board b; b.connect(); b.run(15); b.s.fall = 1; b.run(15); CHECK(ALERT.told, "not told"); b.net.tap("go 1 Sara"); b.run(4); b.s.fall = 0; b.run(3); b.s.fall = 1; b.run(15); CHECK(b.told() == 2 && ALERT.id == 2, "a second fall stayed quiet"); }
}

void records() {
  MemoryDisk disk;
  {
    Board b(disk); b.run(620);
    CHECK(b.c.records.slotCount == 1 && b.c.records.slots[0].t < REAL_TIME, "first ten minutes"); b.c.flush();
    CHECK(disk.size("history") == 0, "saved without knowing the time");
    CHECK(b.post("/api/time", "{\"t\":5}") == 400, "1970 accepted"); CHECK(b.live("\"zone\":null"), "zone made up");
    CHECK(b.post("/api/time", "{\"t\":1798117000,\"zone\":330}") == 200, "time refused"); b.c.flush();
    CHECK(b.c.records.slots[0].t > 1798116000 && disk.size("history") == 12, "old times not corrected");
    b.run(10); b.hold(2200); b.hold(200);
    CHECK(b.post("/api/settings", "{\"wearer\":\" \xD8\xA3\xD9\x85\xD9\x8A \",\"phone\":\"+971 50-123\",\"people\":[{\"name\":\"Sara\"},{\"name\":\"Omar\"}]}") == 200, "settings");
    for(const char* bad : {"{\"people\":[{\"name\":\" \"}]}", "{\"people\":[{\"name\":\"A\"},{\"name\":\"a\"}]}", "{\"phone\":\"call me\"}", "{\"phone\":\"12345678901234567890\"}", "{\"wearer\":\"  \"}", "{oops", "{\"people\":[{\"name\":\"1\"},{\"name\":\"2\"},{\"name\":\"3\"},{\"name\":\"4\"},{\"name\":\"5\"},{\"name\":\"6\"},{\"name\":\"7\"}]}"}) CHECK(b.post("/api/settings", bad) == 400, "accepted: %s", bad);
    CHECK(b.c.mail.wearer == "\xD8\xA3\xD9\x85\xD9\x8A" && b.c.mail.phone == "+97150123" && b.c.mail.people.size() == 2, "a refused change was half taken over");
    CHECK(b.post("/api/wifi", "{\"ssid\":\"Home\",\"pass\":\"short\"}") == 400, "short password accepted"); CHECK(b.post("/api/wifi", "{\"ssid\":\"Home\",\"pass\":\"HIDDENPASS\"}") == 200, "wifi");
    for(const char* p : {"/api/live", "/api/settings", "/api/log", "/api/scan"}) { std::string t = b.get(p); CHECK(t.find("SECRET") == std::string::npos && t.find("HIDDEN") == std::string::npos && t.find(b.c.net.apPass) == std::string::npos, "%s gives away a password", p); }
    b.c.flush();
  }
  {
    Board b(disk);                                 // switched off and on again
    CHECK(b.alerts() == 1 && b.last()->how == H_WEARER && b.c.records.log[b.c.records.logCount - 1].kind == R_BOOT, "list lost: %d", b.c.records.logCount);
    CHECK(b.c.records.slotCount == 1 && b.c.mail.people.size() == 2 && b.c.mail.zone == 330, "settings lost"); CHECK(b.c.mail.seen > 1798116000, "does not know when it was last on");
    std::string address = b.c.mail.topic, pass = b.c.net.apPass; b.hold(2200); CHECK(ALERT.id == 2, "alert numbers start again"); b.hold(200); b.c.flush();
    CHECK(b.post("/api/clear") == 200, "clear"); b.run(1); b.c.flush(); Board x(disk); CHECK(x.c.mail.people.empty() && !x.alerts() && !x.c.records.slotCount, "not everything was deleted"); CHECK(x.c.mail.topic == address && x.c.net.apPass == pass && x.c.net.ssid == "Home", "the address or the WiFi is gone");
  }
  { // switched off in the middle of an alert: asks again under the same number, then tells
    MemoryDisk d; { Board b(d); b.connect(); b.run(15); b.s.fall = 1; b.run(4); CHECK(ALERT.asking(), "no question"); b.c.flush(); }
    Board b(d); CHECK(ALERT.asking() && ALERT.id == 1 && ALERT.kind == R_FALL, "the fall is forgotten after a restart"); b.connect(); b.run(16); CHECK(ALERT.told && b.net.loud() == 1 && b.alerts() == 1, "not told after a restart"); }
  { // settings of the earlier version
    MemoryDisk d; d.f["settings"] = "{\"wearer\":\"Nani\",\"contacts\":[{\"name\":\"Sara\",\"role\":\"x\",\"first\":true},{\"name\":\"Omar\"}],\"dailyCheck\":true}"; d.f["net"] = "{\"ssid\":\"Home\",\"pass\":\"abcdefgh\",\"token\":\"\",\"chat\":\"\",\"ap\":\"48210937\"}"; d.f["events"] = "old";
    Board b(d); CHECK(b.c.mail.wearer == "Nani" && b.c.mail.people.size() == 2 && b.c.net.apPass == "48210937" && b.c.net.ssid == "Home" && b.c.mail.topic.size() == 17 && !d.size("events"), "earlier settings not taken over"); }
  { // damaged files must not stop the watch
    for(char junk : {'\xEE', '\0', '{', '9'}) { MemoryDisk bad; for(const char* f : {"settings", "net", "log", "history"}) bad.f[f] = std::string(777, junk); Board b(bad); b.run(13); CHECK(b.c.guard.state == ST_OK && b.get("/api/live").size() > 100 && b.get("/api/log").size() > 2, "damaged files (%d)", junk); } }
  { // a full week, then more
    MemoryDisk d; Core& c = *new Core; c.begin(&d, 1, dice); c.setTime(1798117000);
    for(int i = 0; i < 5000; i++) { Slot s = {}; s.t = 1798117000 + i * 600; s.hr = 60; s.hrMin = 50; s.hrMax = 70; s.spo2x2 = 194; s.clean = 90; c.records.addSlot(s); if(i % 7 == 0) c.flush(); }
    c.flush(); CHECK(c.records.slotCount == Records::SLOTS && c.records.slots[Records::SLOTS - 1].t == 1798117000 + 4999 * 600, "history does not roll"); CHECK(d.size("history") % 12 == 0 && !memcmp(d.f["history"].data() + d.size("history") - 12 * Records::SLOTS, c.records.slots, 12 * Records::SLOTS), "slots lost on the way to the flash: %d", (int)d.size("history") / 12);
    for(int i = 5000; i < 12000; i++) { Slot s = c.records.slots[Records::SLOTS - 1]; s.t = 1798117000 + i * 600; c.records.addSlot(s); if(i % 7 == 0) c.flush(); } c.flush(); CHECK(d.size("history") < 5 * Records::SLOTS * 12, "the history file fills the storage: %d", (int)d.size("history"));
    c.records.load(&d); CHECK(c.records.slotCount == Records::SLOTS && d.size("history") == Records::SLOTS * 12 && c.records.slots[Records::SLOTS - 1].t == 1798117000 + 11999 * 600 && c.records.slots[0].t == 1798117000 + (12000 - Records::SLOTS) * 600, "history file keeps growing");
    CHECK(c.records.usualHr == 60 && c.records.usualSpo2 == 97, "usual values");
    for(int i = 0; i < 200; i++) c.records.add(i % 2 ? R_FALL : R_PHONE_OK, 5, i % 2 ? i : 0, "x"); CHECK(c.records.logCount == Records::LOG && c.records.lastId() == 199, "list does not roll"); delete &c; }
  { // cutting a long name must not split a letter
    Board b; std::string n; for(int i = 0; i < 20; i++) n += "\xE0\xA4\xAE"; b.post("/api/settings", ("{\"people\":[{\"name\":\"" + n + "\"}]}").c_str()); CHECK(b.c.mail.people[0].name.size() == 21, "a letter was cut in half"); }
}

void demo() {
  MemoryDisk disk; Board b(disk); b.run(15);
  CHECK(b.post("/api/press") == 409, "press from the page outside the demo"); CHECK(b.post("/api/demo", "{\"play\":\"normal\"}") == 409, "demo without a clock");
  b.connect(); b.run(5); b.c.flush(); auto before = disk.f; int real = b.c.records.logCount; size_t sent = b.net.pushes.size();
  CHECK(b.post("/api/demo", "{\"play\":\"nonsense\"}") == 400, "unknown situation"); CHECK(b.post("/api/demo", "{\"play\":\"sos\"}") == 200, "demo");
  b.run(130); b.c.flush(); CHECK(ALERT.told && b.live("\"sent\":0"), "demo SOS"); CHECK(b.net.pushes.size() == sent, "the demo sent a real message"); CHECK(disk.f == before, "the demo was saved"); CHECK(b.post("/api/test") == 409, "test message in the demo");
  CHECK(b.post("/api/answer", "{\"who\":\"Sara\"}") == 200, "demo answer"); b.run(15); CHECK(b.c.guard.state == ST_OK, "demo normal: %s", REASON_NAMES[b.c.guard.reason]);
  b.post("/api/demo", "{\"play\":\"fall\"}"); b.run(4); CHECK(ALERT.asking() && ALERT.kind == R_FALL, "demo fall"); CHECK(b.post("/api/press") == 200 && !ALERT.open, "demo press");
  for(float wait : {0.0f, 0.5f, 1.0f, 1.9f, 2.0f, 3.0f}) { Board q; q.connect(); if(wait) q.post("/api/demo", "{\"play\":\"normal\"}"); q.run(wait); q.post("/api/demo", "{\"play\":\"fall\"}"); q.run(5); CHECK(q.c.guard.alert.asking(), "a fall %.1f s after the demo starts", wait); }
  b.post("/api/demo", "{\"play\":\"low\"}"); b.run(75); CHECK(ALERT.told && ALERT.kind == R_SPO2_LOW, "demo low oxygen: %s", REASON_NAMES[ALERT.kind]);
  b.post("/api/demo", "{\"play\":\"stop\"}"); CHECK(!b.c.demo && b.c.records.logCount == real && !ALERT.open, "the demo left something behind"); b.run(5); CHECK(b.net.pushes.size() == sent, "a message after the demo");
  b.post("/api/demo", "{\"play\":\"normal\"}"); b.run(1810); CHECK(!b.c.demo, "the demo does not end by itself");
  b.post("/api/demo", "{\"play\":\"normal\"}"); b.watched = false; b.run(25); CHECK(!b.c.demo, "a forgotten demo goes on"); b.watched = true;
  b.post("/api/demo", "{\"play\":\"normal\"}"); b.run(3); b.hold(2200); b.run(3); CHECK(!b.c.demo && ALERT.kind == R_SOS && b.net.loud() == 1, "the real button calls nobody during the demo");
}

void family() {
  { // repeats until somebody answers, and the answer replaces the alarm
    Board b; b.connect(); b.run(2); CHECK(b.net.pushes.size() == 1 && b.net.pushes[0].later == "2h" && b.net.pushes[0].chain == "silent", "no message for a silent watch"); CHECK(!b.c.ready(), "nobody has shown that a phone rings");
    b.post("/api/sos", "{\"who\":\"Rosa\"}"); b.run(1); CHECK(b.net.loud() == 1 && b.net.last("alert").text.find("Rosa asked for help") != std::string::npos, "SOS from the page: %s", b.net.last("alert").text.c_str()); CHECK(b.last()->sent > 0 && !b.live("\"sent\":0"), "the page does not learn that it was sent");
    b.run(299); CHECK(b.net.loud() == 6 && b.net.last("alert").text.find("Nobody has answered yet") == 0, "repeats in 5 minutes: %d", b.net.loud()); b.run(3300); CHECK(b.net.loud() >= 14 && b.net.loud() <= 16, "repeats in an hour: %d", b.net.loud());
    for(auto& m : b.net.pushes) CHECK(m.chain == "alert-1" || m.chain == "silent", "chain %s", m.chain.c_str());
    CHECK(b.ms - b.net.last("silent").ms < 3700000, "a long alert makes the watch look silent"); int asked = b.net.asked; b.run(600); CHECK(b.net.asked - asked < 600 / 5, "too many requests: %d in 10 minutes", b.net.asked - asked);
    b.net.tap("go 9 Omar"); b.run(8); CHECK(ALERT.open, "an answer to another alert"); b.net.tap("go 1 Sara"); b.run(8); CHECK(!ALERT.open && b.last()->how == H_ANSWERED, "answer lost");
    CHECK(b.net.last("alert").title == "Sara is going to Mum" && b.net.last("alert").priority == 3 && b.net.last("alert").buttons.empty(), "the others do not hear it: %s", b.net.last("alert").title.c_str());
    size_t n = b.net.pushes.size(); b.run(600); CHECK(b.net.pushes.size() - n <= 1, "goes on after the answer"); CHECK(b.net.host.empty(), "the line stays open"); }
  { // no internet at first: nothing is lost, and only the newest state is told
    Board b; b.connect(); b.net.up = false; b.run(1); b.hold(2200); b.run(100); CHECK(b.live("\"sent\":0") && !b.net.loud(), "says it was sent"); b.net.up = true; b.run(5); CHECK(b.net.loud() == 1, "not sent when the internet is back: %d", b.net.loud());
    b.net.up = false; b.hold(200); b.run(50); b.net.up = true; b.run(32); CHECK(b.net.last("alert").title.find("pressed") != std::string::npos && b.net.loud() == 1, "old news after new news"); }
  { // ntfy does not like something, or has too much to do
    Board b; b.connect(); b.net.picky = true; b.hold(2200); b.run(5); CHECK(b.net.loud() == 1 && b.net.last("alert").buttons.empty(), "no plain message instead"); }
  { Board b; b.connect(); b.net.burst = true; b.hold(2200); b.run(60); b.net.burst = false; int asked = b.net.asked; b.run(10); CHECK(b.net.loud() == 1 && asked < 60, "after 'too many requests': %d, %d", b.net.loud(), asked); }
  { // a test proves which phones ring. Six people need two messages.
    Board b; b.connect(); b.post("/api/settings", "{\"people\":[{\"name\":\"Sara\"},{\"name\":\"Omar\"},{\"name\":\"Ali\"},{\"name\":\"Mia\"}]}"); b.c.online = 2; CHECK(b.post("/api/test") == 409, "test without internet"); b.c.online = 3; CHECK(b.post("/api/test") == 200 && b.post("/api/test") == 409, "test"); b.run(1);
    CHECK(b.live("\"test\":2") && b.net.last("test-0").buttons.size() == 3 && b.net.last("test-1").buttons.size() == 1, "test messages"); b.net.tap("ok sara"); b.run(5); CHECK(b.c.ready() == 1 && b.c.mail.people[0].ok > REAL_TIME, "the tap did not count"); b.c.flush(); Board again(b.disk); CHECK(again.c.ready() == 1, "forgotten after a restart");
    b.post("/api/settings", "{\"people\":[{\"name\":\"Omar\"},{\"name\":\"Sara\"}]}"); CHECK(b.c.mail.people[1].ok && !b.c.mail.people[0].ok, "the tick moved to another person"); b.net.up = false; b.post("/api/test"); b.run(1); CHECK(b.live("\"test\":3"), "a failed test looks fine");
    b.net.up = true; b.post("/api/settings", "{\"people\":[{\"name\":\"Sara\"},{\"name\":\"Omar\"},{\"name\":\"Ali\"},{\"name\":\"Mia\"}]}"); b.hold(2200); b.run(35); CHECK(b.net.last("alert").buttons.size() == 3 && b.net.last("alert").buttons[2] == "I'm going", "buttons for four people"); }
  { // nobody told the time yet: help comes first
    Board b; b.post("/api/wifi", "{\"ssid\":\"Home\",\"pass\":\"12345678\"}"); b.online = true; b.c.online = 3; b.run(1); b.hold(2200); b.run(1); CHECK(b.net.loud() == 1 && b.net.last("alert").text.find(":") == std::string::npos, "no message without a clock: %s", b.net.last("alert").text.c_str()); b.post("/api/time", "{\"t\":1798117000,\"zone\":0}"); b.run(61); CHECK(b.net.last("alert").text.find(" at 12:5") != std::string::npos, "%s", b.net.last("alert").text.c_str()); }
  { // silent watch, and back again
    Board b; b.connect(); b.run(3700); int n = 0; for(auto& m : b.net.pushes) n += m.later == "2h"; CHECK(n == 2, "refreshed %d times in an hour", n); b.post("/api/settings", "{\"silent\":false}"); b.run(2); CHECK(b.net.cancelled == 1, "not cancelled");
    b.post("/api/settings", "{\"silent\":true}"); b.run(2); b.net.up = false; b.run(7300); b.net.up = true; b.run(35); bool back = false; for(auto& m : b.net.pushes) back |= m.title.find("on again") != std::string::npos; CHECK(back, "the family still thinks that the watch is silent"); }
  { // urgent: again after 20 and 40 seconds, then every minute. A mild reading: every minute
    Board b; b.connect(); b.run(1); b.hold(2200); b.run(15); CHECK(b.net.loud() == 1, "too often: %d", b.net.loud()); b.run(30); CHECK(b.net.loud() == 3, "not again after 20 and 40 seconds: %d", b.net.loud()); b.run(45); CHECK(b.net.loud() == 3, "too often: %d", b.net.loud()); b.run(15); CHECK(b.net.loud() == 4, "not again after a minute: %d", b.net.loud()); }
  { Board b; b.connect(); b.run(15); b.s.spo2 = 89; for(int i = 0; i < 900 && !ALERT.told; i++) b.run(0.1f); CHECK(ALERT.told && isReading(ALERT.kind) && !isFloor(ALERT.kind), "no mild alert"); b.run(50); CHECK(b.net.loud() == 1, "a mild reading rings too often: %d", b.net.loud()); b.run(15); CHECK(b.net.loud() == 2, "a mild reading is not repeated: %d", b.net.loud()); }
  { // evening message, only on a day without alerts
    for(int alarm = 0; alarm < 2; alarm++) { Board b; b.connect(); b.post("/api/time", "{\"t\":1798141500,\"zone\":0}"); if(alarm) { b.hold(2200); b.hold(200); } b.run(1600); int n = 0; for(auto& m : b.net.pushes) n += m.chain == "note"; CHECK(n == !alarm, "evening message: %d", n); } }
  { Board b; b.connect(); b.c.setBattery(18); b.c.setBattery(17); b.run(2); int n = 0; for(auto& m : b.net.pushes) n += m.title.find("charging") != std::string::npos; CHECK(n == 1, "low battery: %d", n); }
}

// What an independent review found
void review() {
  for(int note = 0; note < 3; note++) {            // a line after the open alert must not hide it after a restart, and the family is told again
    MemoryDisk d; { Board b(d); b.connect(); b.run(15); b.hold(2200); b.run(2); if(note == 1) b.c.setBattery(15); if(note == 2) b.c.take({Found::PHONE_OK, 0, "Sara"}); b.c.flush(); }
    Board b(d); CHECK(ALERT.open && ALERT.id == 1 && ALERT.told, "alert forgotten after a restart (%d)", note); b.connect(); b.run(2); CHECK(b.net.loud() == 1 && b.alerts() == 1, "not told again: %d", b.net.loud()); b.hold(200); b.run(2); CHECK(b.net.last("alert").title.find("pressed") != std::string::npos, "the press after a restart stays secret"); }
  { Board b; b.connect(); b.run(5); b.hold(2200); b.run(3600); int n = b.net.loud(); b.hold(2200); b.run(1); CHECK(b.net.loud() == n + 1, "called for help again, and nothing happened"); }
  { // oxygen that goes up and down around the limit all night
    Board b; b.connect(); b.run(15); for(int i = 0; i < 40; i++) { b.s.spo2 = 90; b.run(60); b.s.spo2 = 96; b.run(90); } CHECK(b.net.pushes.size() < 25, "%d messages in 100 minutes", (int)b.net.pushes.size()); CHECK(b.told() >= 2, "it stays quiet for ever: %d", b.told()); }
  { Board b; b.connect(); b.run(2); b.net.limit = true; b.post("/api/test"); b.run(3); for(int i = 0; i < 4; i++) { b.post("/api/settings", i % 2 ? "{\"silent\":true}" : "{\"silent\":false}"); b.run(20); } b.net.limit = false; uint32_t t = b.ms; b.hold(2200); b.run(1); CHECK(b.net.loud() == 1 && b.net.last("alert").ms - t < 2500, "a new alert waits because of an old failure"); }
  { // the free messages of the day are used up: say it at once, do not hammer, and go on as soon as there are new ones
    Board b; b.connect(); b.run(2); b.c.take({Found::PHONE_OK, 0, "Sara"}); CHECK(!b.c.full, "full too early"); b.net.limit = true; b.run(910); CHECK(b.c.full == 1798160400 && b.live("\"full\":1798160400"), "not noticed without an alert");
    CHECK(b.post("/api/test") == 409, "a test without messages"); int n = b.net.asked; b.run(7200); CHECK(b.net.asked - n < 100, "hammers: %d in 2 hours", b.net.asked - n);
    b.net.limit = false; b.run(610); CHECK(!b.c.full, "still full"); CHECK(b.net.last("silent").ms > b.ms - 700000, "the silent message was not renewed");
    b.net.limit = true; b.hold(2200); b.run(2); CHECK(ALERT.told && b.c.full && !b.c.sentAt, "an alert does not notice it"); n = b.net.asked; b.run(600); CHECK(b.net.asked - n < 60, "hammers in an alert: %d", b.net.asked - n);
    b.net.limit = false; b.run(62); CHECK(b.c.sentAt && !b.c.full, "the alert does not go on"); }
  { // a short restart is no news for the family
    MemoryDisk disk; { Board b(disk); b.connect(); b.run(4000); b.c.flush(); } Board c(disk, 2); c.connect(); c.run(5); for(auto& m : c.net.pushes) CHECK(m.title.find("on again") == std::string::npos, "on again after a short restart"); }
  { Board b; b.connect(); b.run(2); b.net.picky = true; b.post("/api/test"); b.run(5); b.net.picky = false; b.hold(2200); b.run(3); CHECK(b.net.last("alert").buttons.size() == 2, "no buttons after one refused message"); }
}

// Nonsense from the network must never stop the watch
void nonsense() {
  Board b; b.connect(); uint32_t seed = 5; auto rnd = [&](int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 12) % n); };
  const char* paths[] = {"/api/time", "/api/answer", "/api/sos", "/api/settings", "/api/test", "/api/demo", "/api/press", "/api/wifi", "/api/clear", "/api/buzz", "/api/live", "/api/log", "/api/history", "/api/scan", "/", "/api/", ""};
  const char* bits[] = {"{", "}", "[", "]", "\"", ":", ",", "\"people\"", "\"name\"", "\"who\"", "\"id\"", "\"t\"", "\"zone\"", "\"wearer\"", "\"phone\"", "\"token\"", "\"ssid\"", "\"pass\"", "\"play\"", "\"fall\"", "\"normal\"", "null", "true", "-1", "1e99", "1798117000", "\"\\u0000\"", "\"\xFF\xFE\"", "\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"", " "};
  for(int i = 0; i < 40000; i++) { std::string body; for(int k = rnd(14); k > 0; k--) body += bits[rnd(sizeof(bits) / sizeof(*bits))]; Reply r = b.c.handle(rnd(4) ? "POST" : "GET", paths[rnd(sizeof(paths) / sizeof(*paths))], rnd(2) ? "w=99999999999" : "", body.c_str()); CHECK(r.code == 200 || r.code == 400 || r.code == 404 || r.code == 409, "code %d", r.code); if(i % 40 == 0) b.run(0.1f); }
  for(int i = 0; i < 3000; i++) { std::string t; for(int k = rnd(40); k > 0; k--) t += (char)(rnd(3) ? 32 + rnd(95) : rnd(256)); b.net.tap(rnd(2) ? t : "go " + std::to_string(rnd(9)) + " " + t); if(i % 30 == 0) b.run(0.5f); }
  b.post("/api/demo", "{\"play\":\"stop\"}"); b.run(5); CHECK(b.get("/api/live").size() > 100, "stopped answering");
}

void screens() {
  static Screen s; auto look = [&](Board& b, const char* title, uint32_t ms = 0) { s.draw(b.c, ms ? ms : b.ms); int on = 0; for(int y = 0; y < 128; y++) for(int x = 0; x < 64; x++) on += s.dot(x, y); CHECK(on > 150, "%s is empty", title); CHECK(!s.outside, "%s: %d dots do not fit", title, s.outside); return on; };
  { Board b; b.c.wifiName = "PurePulse-AB12"; b.s.finger = false; look(b, "start", 500); b.run(3); look(b, "WiFi details"); b.c.phones = 1; look(b, "phone connected"); b.c.online = 1; look(b, "finger"); b.c.lightLost(); look(b, "no sensor"); }
  { Board b; b.connect(); b.c.battery = 100; b.run(3); look(b, "measuring"); b.run(12); look(b, "readings"); for(int hr : {40, 99, 100, 199}) { b.c.ppg.now.hr = hr; b.c.ppg.now.spo2 = hr == 199 ? 100 : 70; look(b, "large numbers"); } b.run(1); b.hold(200); b.run(1); look(b, "clock"); b.hold(200); b.c.address = "192.168.100.254"; look(b, "about"); b.s.shake = 1; b.run(20); look(b, "moving"); }
  { Board b; b.connect(); b.c.battery = 7; b.s.finger = false; for(int h = 0; h < 24; h++) { b.post("/api/time", ("{\"t\":" + std::to_string(1798117000 + h * 3600 * 25) + ",\"zone\":" + std::to_string(h * 60 - 700) + "}").c_str()); b.run(0.1f); look(b, "clock"); } }
  { Board b; b.connect(); b.run(15); b.s.fall = 1; for(int i = 0; i < 24; i++) { b.run(0.5f); look(b, "fall"); } b.c.sentAt = 0; b.c.online = 1; look(b, "nobody reached"); }
  { Board b; b.connect(); b.c.full = 1; b.c.updating = false; b.c.take({Found::PHONE_OK, 0, "Sara"}); look(b, "no messages left"); b.c.full = 0; b.c.updating = true; b.run(1); for(int i = 0; i < 4; i++) look(b, "new program", 5000 + i * 400); std::string before((char*)s.bits, 1024); b.c.updating = false; b.hold(2300); look(b, "alert"); std::string alert((char*)s.bits, 1024); b.c.updating = true; look(b, "an alert during an update"); CHECK(ALERT.open && before != alert && alert == std::string((char*)s.bits, 1024), "the update hides the alert"); }
  { // The clock says in words why no phone would ring. Nothing else may look like "all is well"
    Board b; b.connect(); b.c.battery = -1; b.s.finger = false; b.run(3); auto top = [&](uint32_t ms) { look(b, "clock with words", ms); std::string t; for(int y = 0; y < 15; y++) for(int x = 0; x < 64; x++) t += s.dot(x, y) ? '#' : '.'; return t; };
    std::string none = top(90000); b.c.online = 2; std::string net = top(90000); b.c.online = 1; std::string wifi = top(90000); CHECK(none != net && net != wifi && none != wifi, "the same words for different troubles");
    b.c.battery = 60; CHECK(top(90000) != top(93000), "battery and words do not take turns"); CHECK(top(90000) == wifi || top(93000) == wifi, "a battery hides the words");
    b.c.online = 3; b.c.battery = -1; b.c.mail.people[0].ok = true; std::string well = top(90000); CHECK(b.c.ready() == 0 || (well != none && well != net && well != wifi), "looks like trouble although phones ring"); CHECK(b.c.ready() > 0, "no phone is ready in this test"); }
  { // The time comes first as soon as it is known, also without home WiFi. The code to scan stays two presses away
    Board b; b.c.wifiName = "PurePulse-AB12"; b.c.battery = -1; b.s.finger = false; b.run(3); auto all = [&](const char* title) { look(b, title, 90000); return std::string((char*)s.bits, sizeof(s.bits)); }; auto now = [&](const char* title) { look(b, title); return std::string((char*)s.bits, sizeof(s.bits)); };
    std::string code = all("code"); CHECK(b.post("/api/time", "{\"t\":1798117000,\"zone\":240}") == 200, "time"); std::string first = all("time without WiFi"); CHECK(code != first, "the time does not show without home WiFi");
    b.run(61); CHECK(all("a minute later") != first, "the clock stands still"); b.hold(200); b.run(1); now("finger with the time"); b.hold(200); b.run(1); CHECK(now("code again") == code, "the code cannot be found any more");
    b.c.touched = b.ms - 40000; CHECK(now("back") != code, "does not go back to the time"); }
  for(const char* who : {"Sara", "\xC3\x89lodie", "Wolfeschlegelsteinhausen", "WWWWWWWWWWWWWWWWWWWWWWW", "\xD8\xA3\xD9\x85\xD9\x8A", "i", "\xC3"}) { Board b; b.connect(); b.run(3); b.hold(2200); b.run(1); look(b, "called"); b.c.take({Found::GOING, 1, who}); b.run(5); look(b, who); }
  { Board b; b.connect(); b.run(5); for(int i = 0; i < 199; i++) { b.c.button(true, b.ms); b.run(0.01f); if(i % 10 == 0) look(b, "holding"); } }
  { Board b; b.connect(); b.run(5); int bright = Screen::light(b.c, b.ms); b.run(60); int later = Screen::light(b.c, b.ms); CHECK(bright > later && later > 0, "does not save the battery: %d %d", bright, later); b.hold(2200); CHECK(Screen::light(b.c, b.ms) == 255, "dark in an alert"); }
}

// What the list of events must tell after a restart, and how fast an alert is tried again
void restart() {
  auto started = [](Core& c) { std::string s; for(int i = 0; i < c.records.logCount; i++) if(c.records.log[i].kind == R_BOOT) s = c.records.log[i].who; return s; };
  { Board b; Core& c = *new Core; c.begin(&b.disk, 2, dice, "message hung"); CHECK(started(c) == "message hung" && c.handle("GET", "/api/log", "", "").body.find("message hung") != std::string::npos, "the reason of the start is lost: %s", started(c).c_str()); delete &c; }
  { Board b; b.connect(); b.run(5); b.hold(2300); b.run(2); b.c.flush(); CHECK(ALERT.open, "no alert"); Core& c = *new Core; c.begin(&b.disk, 2, dice, "message hung"); CHECK(c.guard.alert.open && c.guard.alert.kind == R_SOS && started(c) == "message hung", "a hang in an alert leaves no trace, or ends it"); delete &c; }
  { Board b; b.connect(); b.run(5); b.net.up = false; b.hold(2300); b.run(150); CHECK(!b.net.loud(), "told without internet"); b.net.up = true; uint32_t back = b.ms; while(!b.net.loud() && b.ms - back < 60000) b.run(0.1f); CHECK(b.ms - back <= 4500, "the internet was back for %u ms before the family was told", b.ms - back); }
  { // a failing try takes 9 seconds
    Board b; b.connect(); b.run(5); b.net.slow = 9000; b.net.up = false; b.hold(2300); b.run(120); b.net.up = true; uint32_t back = b.ms; while(!b.net.loud() && b.ms - back < 90000) b.run(0.1f); CHECK(b.ms - back <= 14000, "%u ms until the message left", b.ms - back); }
}

// Not worn: it rests, but must not miss anything, because a person who lies still looks the same
void rest() {
  const float WAIT = Limit::REST_SECONDS + 5;
  auto laid = [&](Board& b) { b.s.finger = false; b.lie(WAIT, 0, 0, 1); CHECK(b.c.rest, "does not rest on a table"); };
  { Board b; b.connect(); b.s.finger = false; b.lie(Limit::REST_SECONDS - 10, 0, 0, 1); CHECK(!b.c.rest && !b.live("\"rest\""), "rests too early"); b.lie(15, 0, 0, 1); CHECK(b.c.rest && b.live("\"rest\":17981"), "does not rest");
    b.c.view = 2; b.lie(0.3f, 0.7f, 0, 0.7f); CHECK(!b.c.rest && !b.c.view && !b.live("\"rest\""), "putting it on does not wake it"); CHECK(Screen::light(b.c, b.ms) == 200, "still dark after waking"); b.lie(WAIT, 0.7f, 0, 0.7f); CHECK(b.c.rest, "does not rest again"); }
  { Board b; laid(b); for(int k = 0; k < 20; k++) { b.lie(0.03f, 0, 0, 2.5f); b.lie(20, 0, 0, 1); } CHECK(b.c.rest && !b.alerts(), "knocks on the table wake it"); }
  { Board b; b.run(WAIT * 2); CHECK(!b.c.rest, "rests with a finger on the sensor"); }
  { Board b; laid(b); b.s.finger = true; b.run(1); CHECK(!b.c.rest, "a finger does not wake it"); b.run(14); const PpgReading& r = b.c.ppg.now; CHECK(r.hrOk && r.spo2Ok && fabsf(r.hr - b.s.hr) < 3 && fabsf(r.spo2 - b.s.spo2) < 1.5f, "wrong after waking: %.0f %.0f", r.hr, r.spo2); }
  { Board b; laid(b); int v = b.c.view; b.hold(200); b.run(1); CHECK(!b.c.rest && b.c.view == v && !b.alerts(), "the first press must only wake it"); b.hold(200); CHECK(b.c.view == v + 1, "the second press does nothing"); }
  { Board b; b.connect(); laid(b); b.hold(2300); b.run(3); CHECK(!b.c.rest && ALERT.kind == R_SOS && ALERT.told && b.net.loud() == 1, "the button does not call for help at rest"); }
  { Board b; b.connect(); laid(b); b.post("/api/sos", "{\"who\":\"Sara\"}"); b.run(1); CHECK(!b.c.rest && ALERT.told, "help from a phone does not wake it"); }
  { Board b; b.connect(); laid(b); b.s.fall = 1; b.run(12); CHECK(!b.c.rest && ALERT.kind == R_FALL && b.told() == 1 && b.net.loud() == 1, "a fall at rest is missed"); b.lie(WAIT * 3, 1, 0, 0); CHECK(!b.c.rest && ALERT.open, "goes dark while help is needed"); }
  { Board b; b.connect(); b.watched = false; b.s.finger = false; b.lie(9 * 3600, 0, 0, 1); int n = 0; uint32_t was = 0, gap = 0; for(auto& m : b.net.pushes) if(m.later == "2h") { n++; if(was) gap = std::max(gap, m.ms - was); was = m.ms; }
    CHECK(b.c.rest && n >= 8 && n <= 10 && gap < 4000000, "the family would hear that the watch is silent: %d %u", n, gap); }
  { Board b; b.s.finger = false; b.motion = false; b.run(WAIT * 2); CHECK(!b.c.rest, "rests without a movement sensor"); }
  { Board b; laid(b); b.motion = false; b.run(3); CHECK(!b.c.rest, "stays dark although the movement sensor is gone"); }
  { Board b; b.connect(); b.s.finger = false; for(int i = 0; i < 8; i++) { b.get("/api/settings"); b.lie(100, 0, 0, 1); } CHECK(!b.c.rest, "rests while Setup is open"); }
  { Board b; b.connect(); laid(b); b.get("/api/settings"); b.get("/api/live"); b.lie(5, 0, 0, 1); CHECK(b.c.rest, "a look at the page lights up the bedroom"); b.post("/api/demo", "{\"play\":\"normal\"}"); b.run(2); CHECK(!b.c.rest, "the demo stays dark"); }
}

int main(int argc, char** argv) {
  std::map<std::string, void (*)()> all = {{"signals", signals}, {"alerts", alerts}, {"falls", falls}, {"records", records}, {"demo", demo}, {"family", family}, {"review", review}, {"nonsense", nonsense}, {"screens", screens}, {"rest", rest}, {"restart", restart}};
  for(auto& t : all) if(argc < 2 || t.first == argv[1]) { printf("%s\n", t.first.c_str()); t.second(); }
  printf("%d passed, %d failed\n", passed, failed);
  return failed != 0;
}
