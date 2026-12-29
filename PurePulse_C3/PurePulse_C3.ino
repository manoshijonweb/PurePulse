// ============================================================
//  PurePulse, a watch for an elderly person, on the ESP32-C3 SuperMini
//
//  Notices falls (MPU6050) and worrying pulse and oxygen (MAX30102), asks
//  "Are you OK?", and rings the family's phones when nobody answers.
//  Everything is set up on a page that the watch itself serves.
//
//  Arduino IDE: board "ESP32C3 Dev Module"
//               USB CDC On Boot:  Enabled
//               Partition Scheme: Huge APP (3MB No OTA/1MB SPIFFS)
//               Library: ArduinoJson 7
//
//  First start: scan the square code on the display with a phone, or take the
//  WiFi name and password from the Serial Monitor (115200). The page opens by
//  itself, or at http://192.168.4.1
//
//  A learning project, not a medical device. Wiring: README.md. Settings: config.h
// ============================================================

#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_http_server.h>
#include <esp_random.h>
#include <esp_sntp.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <lwip/sockets.h>
#include <qrcode.h>
#include "config.h"
#include "core.h"
#include "drivers.h"
#include "net.h"
#include "update.h"
#include "screen.h"
#include "web_page.h"

Core core;                                         // only touch it while holding coreLock
Screen screen;                                     // the same
SemaphoreHandle_t coreLock;
volatile uint32_t slowest = 0;                     // longest time between two looks at the sensors, in ms
RTC_NOINIT_ATTR uint32_t left;                     // why the program itself starts the watch again, kept through the restart
enum { HANG_WIFI = 1, HANG_SEARCH, HANG_MESSAGE, NEW_PROGRAM, NEW_WITHOUT_MOTION, WENT_BACK };
void startAgain(uint32_t why) { left = 0x48554E00 | why; esp_restart(); }
Updater updater;
struct Hold { Hold() { xSemaphoreTake(coreLock, portMAX_DELAY); } ~Hold() { xSemaphoreGive(coreLock); } };

// ---------------- STORAGE ----------------
struct FlashDisk : Disk {
  static String path(const char* n) { return String("/") + n; }
  bool put(const String& p, const char* mode, const void* data, size_t n) { File f = LittleFS.open(p, mode); if(!f) return false; bool good = f.write((const uint8_t*)data, n) == n; f.close(); return good; }
  // Write beside the old file and swap, so losing power halfway keeps the old one
  bool save(const char* name, const void* data, size_t n) override { String p = path(name), t = p + ".new"; return put(t, "w", data, n) && LittleFS.rename(t, p); }
  bool append(const char* name, const void* data, size_t n) override { return put(path(name), "a", data, n); }
  size_t size(const char* name) override { if(!LittleFS.exists(path(name))) return 0; File f = LittleFS.open(path(name), "r"); return f ? f.size() : 0; }
  size_t load(const char* name, void* data, size_t most, size_t from) override {
    if(!LittleFS.exists(path(name))) return 0;
    File f = LittleFS.open(path(name), "r");
    if(!f || !f.seek(from)) return 0;
    return f.read((uint8_t*)data, most);
  }
  void remove(const char* name) override { if(LittleFS.exists(path(name))) LittleFS.remove(path(name)); }
} flashDisk;

// ---------------- SENSORS ----------------
Max30102 light;
Mpu6050  mover;
Oled     oled;

void sensorTask(void*) {
  static uint32_t red[32], ir[32];
  static float move[8][6];
  uint32_t lastTry = 0, drawnAt = 0, before = millis();
  uint8_t bright = 200; bool rest = false;
  esp_task_wdt_add(nullptr);                       // if this task ever hangs, the watch starts again after 5 seconds
  TickType_t wake = xTaskGetTickCount();

  for(;;) {
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(10));
    if(xTaskGetTickCount() - wake > pdMS_TO_TICKS(200)) wake = xTaskGetTickCount();
    esp_task_wdt_reset();
    uint32_t now = millis();
    if(now - before > slowest) slowest = now - before;
    before = now;
    if((int32_t)(now - netAlive) > 60000) startAgain(netStep);         // it hangs, so no message could leave. An open alert goes on after the start

    if(now - lastTry > 3000) {                     // a loose wire may be back
      lastTry = now;
      if(!light.ok) light.begin();
      if(!mover.ok) mover.begin();
      if(!oled.ok)  oled.begin();
    }
    int n = light.ok ? light.read(red, ir, 32) : -1, m = mover.ok ? mover.read(move, 8) : -1;
    bool down = digitalRead(PIN_BOOT) == LOW || digitalRead(PIN_BUTTON) == LOW;

    bool motor, buzzer, led; Lamp lamp;
    {
      Hold hold;
      if(n < 0) core.lightLost(); else core.hasPpg = true;
      core.hasMotion = m >= 0; core.hasScreen = oled.ok;
      for(int i = 0; i < n; i++) if(SWAP_RED_IR) core.light(ir[i], red[i]); else core.light(red[i], ir[i]);
      for(int i = 0; i < m; i++) core.accel(move[i][0], move[i][1], move[i][2], move[i][3], move[i][4], move[i][5]);
      core.button(down, now);
      core.step(now);
      if(!core.demo) lamp = core.ppg.lamp;
      rest = core.rest; if(rest) lamp.red = 0;     // the infrared one, which nobody can see, goes on looking for a finger
      motor = core.motor(now); buzzer = core.buzzer(now); led = core.led(now);
      if(now - drawnAt >= 100) { drawnAt = now; screen.draw(core, now); bright = Screen::light(core, now); }
    }
    digitalWrite(PIN_MOTOR, motor); digitalWrite(PIN_BUZZER, buzzer); digitalWrite(PIN_LED, led);
    if(light.ok) { if(SWAP_RED_IR) light.shine(lamp.ir, lamp.red); else light.shine(lamp.red, lamp.ir); }
    if(oled.ok) oled.show(screen.bits, bright, !rest);
  }
}

// ---------------- WEB SERVER ----------------
esp_err_t refuse(httpd_req_t* req, const char* status, const char* why) { httpd_resp_set_status(req, status); httpd_resp_set_type(req, "application/json"); return httpd_resp_sendstr(req, (String("{\"error\":\"") + why + "\"}").c_str()); }

bool needed() { Hold hold; return core.guard.alert.open || core.holding() > 0; }       // no time for a new program

esp_err_t onRequest(httpd_req_t* req) {
  char path[48], query[64] = "", host[64] = "";
  strlcpy(path, req->uri, sizeof(path)); path[strcspn(path, "?")] = 0;
  httpd_req_get_url_query_str(req, query, sizeof(query));
  bool post = req->method == HTTP_POST;

  // Only our own names. A phone that looks for the internet on the watch's WiFi is sent to
  // the page, and a strange website cannot pretend to be the watch.
  httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)); host[strcspn(host, ":")] = 0;
  if(strspn(host, "0123456789.") != strlen(host) && strcasecmp(host, "purepulse.local") && strcasecmp(host, "purepulse")) {
    if(post) return refuse(req, "403 Forbidden", "open the page from the watch");
    sockaddr_in6 me = {}; socklen_t k = sizeof(me); getsockname(httpd_req_to_sockfd(req), (sockaddr*)&me, &k);
    const uint8_t* ip = me.sin6_family == AF_INET ? (uint8_t*)&((sockaddr_in*)&me)->sin_addr : (uint8_t*)&me.sin6_addr + 12;
    char to[40]; snprintf(to, sizeof(to), "http://%d.%d.%d.%d/", ip[0], ip[1], ip[2], ip[3]);
    httpd_resp_set_status(req, "302 Found"); httpd_resp_set_hdr(req, "Location", to); httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, "PurePulse");
  }

  if(!post && (!strcmp(path, "/") || !strcmp(path, "/index.html"))) {
    char have[24] = "";
    httpd_req_get_hdr_value_str(req, "If-None-Match", have, sizeof(have));
    httpd_resp_set_hdr(req, "ETag", PAGE_TAG);
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_set_hdr(req, "Content-Security-Policy", PAGE_RULES);
    if(!strcmp(have, PAGE_TAG)) { httpd_resp_set_status(req, "304 Not Modified"); return httpd_resp_send(req, nullptr, 0); }
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    return httpd_resp_send(req, (const char*)PAGE, sizeof(PAGE));
  }

  static char body[4097];                          // the server handles one request at a time
  size_t got = 0;
  if(post) {
    // Another website open on the same phone cannot send this header
    if(httpd_req_get_hdr_value_len(req, "X-PurePulse") == 0) return refuse(req, "403 Forbidden", "open the page from the watch");
    if(!strcmp(path, "/api/program")) {
      { Hold hold; core.updating = true; core.wake(); }
      const char* bad = updater.take(req, body, sizeof(body) - 1, needed);
      { Hold hold; core.updating = !bad; }
      if(!bad) { httpd_resp_set_type(req, "application/json"); return httpd_resp_sendstr(req, "{\"ok\":true}"); }
      refuse(req, "409 Conflict", bad); return ESP_FAIL;                   // the rest of it is not wanted
    }
    if(req->content_len > sizeof(body) - 1) return refuse(req, "413 Content Too Large", "too long");
    while(got < req->content_len) { int k = httpd_req_recv(req, body + got, req->content_len - got); if(k <= 0) return ESP_FAIL; got += k; }
  }
  body[got] = 0;
  if(!strcmp(path, "/api/update")) {
    httpd_resp_set_type(req, "application/json"); httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if(!post) return httpd_resp_sendstr(req, updater.about().c_str());
    const char* bad = needed() ? "somebody may need help right now" : updater.permit(body);
    return bad ? refuse(req, "409 Conflict", bad) : httpd_resp_sendstr(req, "{\"ok\":true}");
  }
  try {
    Reply r;
    { Hold hold; r = core.handle(post ? "POST" : "GET", path, query, body); }
    httpd_resp_set_status(req, r.code == 200 ? "200 OK" : r.code == 400 ? "400 Bad Request" : r.code == 404 ? "404 Not Found" : "409 Conflict");
    httpd_resp_set_type(req, r.type);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if(!r.history) return httpd_resp_send(req, r.body.data(), r.body.size());
    static Slot part[100];                         // a week of history, piece by piece: a copy would take 12 KB
    for(int from = 0, k; ; from += k) {
      { Hold hold; k = max(0, min(100, core.records.slotCount - from)); memcpy(part, core.records.slots + from, k * sizeof(Slot)); }
      if(httpd_resp_send_chunk(req, (const char*)part, k * sizeof(Slot)) != ESP_OK) return ESP_FAIL;
      if(!k) return ESP_OK;
    }
  } catch(const std::bad_alloc&) { return refuse(req, "503 Service Unavailable", "the watch is busy, try again"); }
}

esp_err_t onConnect(httpd_handle_t, int socket) { int on = 1; setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on)); return ESP_OK; }

bool startServer() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.stack_size = 8192;
  cfg.max_open_sockets = 8;
  cfg.max_req_hdr_len = 2048;                      // some phone browsers send long headers
  cfg.lru_purge_enable = true;                     // a phone that left makes room for a new one
  cfg.open_fn = onConnect;
  cfg.uri_match_fn = httpd_uri_match_wildcard;
  httpd_handle_t server = nullptr;
  if(httpd_start(&server, &cfg) != ESP_OK) return false;
  for(httpd_method_t m : {HTTP_GET, HTTP_POST}) { httpd_uri_t u = {}; u.uri = "/*"; u.method = m; u.handler = onRequest; if(httpd_register_uri_handler(server, &u) != ESP_OK) return false; }
  return true;
}

// ---------------- WIFI AND THE FAMILY'S PHONES ----------------
Radio radio;
volatile bool gotTime = false;                     // the internet told the time

// Gives the time to the chip, which keeps it through a restart
void keepTime() { uint32_t t = core.records.clock.at(core.up), date = time(nullptr); if(t > date + 2 || date > t + 2) { timeval tv = {(time_t)t, 0}; settimeofday(&tv, nullptr); } }

void netTask(void*) {
  static SecureWeb web; static Courier courier; static Mail mail;
  std::vector<Spot> spots;
  uint32_t mailRev = 0, wifiRev = 0, checkedAt = 0, badAt = 0, goodAt = 0;
  bool reach = false, was = false, fast = true;
  for(;;) {
    delay(100);
    netAt(1); uint32_t now = millis();
    bool soon, scan, busy, hurry, rest;
    try {
      {
        Hold hold;
        if(core.wifiRev != wifiRev) { radio.use(core.net.ssid, core.net.pass); wifiRev = core.wifiRev; }
        if(core.mailRev != mailRev) { mail = core.mail; mailRev = core.mailRev; }
        soon = core.soon(); scan = core.scanning; rest = core.rest;
        hurry = core.alarm() || soon; busy = hurry || now - core.lastAsked < 10000;
      }
      bool found = radio.step(now, scan, hurry, rest, spots);
      if(radio.joined != was) { was = radio.joined; reach = false; checkedAt = 0; if(!was) web.close(); }

      // Is there internet? A short knock at the door of the message service
      // An alert does not wait for this: it tries at once, and that shows it too
      if(hurry && courier.badAt != badAt) { badAt = courier.badAt; reach = false; }
      if(courier.goodAt != goodAt) { goodAt = courier.goodAt; reach = true; checkedAt = millis() | 1; }
      if(radio.joined && !hurry && (!checkedAt || courier.badAt != badAt || now - checkedAt > (reach ? 60000u : 5000u))) {
        badAt = courier.badAt; reach = knock("ntfy.sh"); checkedAt = millis() | 1;
      }
      if(busy != fast) { fast = busy; WiFi.setSleep(!fast); setCpuFrequencyMhz(fast ? 160 : 80); }          // saves battery, but makes everything slower

      std::string address = radio.joined ? WiFi.localIP().toString().c_str() : "";
      uint32_t date = time(nullptr); if(date < 1700000000) date = 0;
      if(!gotTime && web.date > 1700000000) { timeval tv = {(time_t)web.date, 0}; settimeofday(&tv, nullptr); date = web.date; gotTime = true; }      // some networks block the time service
      {
        Hold hold;
        core.phones = radio.phones; core.why = radio.why; core.address = address;
        core.online = radio.ssid.empty() ? 0 : !radio.joined ? 1 : reach ? 3 : 2;
        if(found) { core.spots = spots; core.scanning = false; core.scannedAt = now; }
        if(gotTime && date) core.setTime(date);
        else if(core.records.clock.known) keepTime();                    // a phone told it
      }
      if(!radio.joined || !(reach || hurry)) continue;
      courier.step(mail, soon, millis(), date, web);
      Hold hold;
      core.full = courier.full;
      while(courier.found.size()) { core.take(courier.found.front()); courier.found.erase(courier.found.begin()); }
    } catch(const std::bad_alloc&) { web.close(); Serial.println("Memory was short, trying again"); }
  }
}

// ---------------- START ----------------
void drawCode(esp_qrcode_handle_t q) { if(esp_qrcode_get_size(q) == 29) for(int y = 0; y < 29; y++) { screen.code[y] = 0; for(int x = 0; x < 29; x++) if(esp_qrcode_get_module(q, x, y)) screen.code[y] |= 1u << x; } }

bool blind = false;                                // the movement sensor did not answer before the update either

// For the list of events (/api/log), to find out later what went wrong
const char* whyStarted() {
  static const char* const WHY[] = {"restarted", "WiFi hung", "internet check hung", "message hung", "new program", "new program", "new program failed"};
  uint32_t h = left; left = 0; bool ours = (h & ~0xFFu) == 0x48554E00 && (h & 255) <= WENT_BACK;
  blind = ours && (h & 255) == NEW_WITHOUT_MOTION;
  switch(esp_reset_reason()) {
    case ESP_RST_POWERON:  return "switched on";
    case ESP_RST_BROWNOUT: return "battery too weak";
    case ESP_RST_SW:       return WHY[ours ? h & 255 : 0];
    case ESP_RST_PANIC: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "program error";
    default:               return "reset by USB";
  }
}

void setup() {
  for(int pin : {PIN_MOTOR, PIN_BUZZER, PIN_LED}) { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
  pinMode(PIN_BOOT, INPUT_PULLUP); pinMode(PIN_BUTTON, INPUT_PULLUP);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);                        // do not wait for a computer that is not there
  coreLock = xSemaphoreCreateMutex();
  updater.begin();
  if(!LittleFS.begin(true)) Serial.println("Storage failed: nothing will be saved");

  // The sensors first: falls are watched from the first second
  WiFi.setHostname("purepulse");
  WiFi.mode(WIFI_AP_STA);                          // also makes esp_random() truly random
  char name[24]; uint8_t mac[6]; WiFi.softAPmacAddress(mac);
  snprintf(name, sizeof(name), "PurePulse-%02X%02X", mac[4], mac[5]);
  core.wifiName = name;
  core.begin(&flashDisk, esp_random() & 0x7fffffff, esp_random, whyStarted());
  if(time(nullptr) > 1700000000) core.setTime(time(nullptr));          // the chip keeps the time through a restart, but not without power
  esp_qrcode_config_t q = ESP_QRCODE_CONFIG_DEFAULT(); q.display_func = drawCode; q.max_qrcode_version = 3;
  esp_qrcode_generate(&q, ("WIFI:T:WPA;S:" + core.wifiName + ";P:" + core.net.apPass + ";;").c_str());
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  Wire.setTimeOut(20);
  // Above the web server, so sending a page cannot cause gaps in the signal
  xTaskCreate(sensorTask, "sensors", 5120, nullptr, 10, nullptr);

  sntp_set_time_sync_notification_cb([](timeval*) { gotTime = true; });
  radio.begin(name, core.net.apPass.c_str());
  xTaskCreate(netTask, "net", 8192, nullptr, 1, nullptr);
  Serial.println(radio.own && startServer() ? "Page: http://192.168.4.1" : "The page failed to start");
}

int batteryPercent() {
#if PIN_BATTERY >= 0
  uint32_t mv = 0; for(int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_BATTERY);
  float v = mv / 16000.0f * BATTERY_RATIO;
  if(v < 2.5f) return -1;                          // no battery connected
  static const float V[] = {3.3f, 3.6f, 3.7f, 3.8f, 3.95f, 4.15f}; static const int P[] = {0, 10, 30, 55, 80, 100};
  if(v <= V[0]) return 0;
  for(int i = 1; i < 6; i++) if(v < V[i]) return P[i - 1] + (int)((v - V[i - 1]) / (V[i] - V[i - 1]) * (P[i] - P[i - 1]));
  return 100;
#else
  return -1;
#endif
}

void loop() {
  static uint32_t told = 0; static int turns = 0;
  delay(250);
  // The time can also come through the USB cable (tools/set_time.py): time {"t":seconds,"zone":minutes east}
  static char line[64]; static size_t n = 0;
  while(Serial.available()) {
    char c = Serial.read(); if(c != '\n') { if(n < sizeof(line) - 1) line[n++] = c; continue; }
    line[n] = 0; n = 0;
    if(!strncmp(line, "time ", 5)) try { Hold hold; bool yes = core.handle("POST", "/api/time", "", line + 5).code == 200; if(yes) keepTime(); Serial.printf("Time: %s\n", yes ? "set" : "refused"); } catch(const std::bad_alloc&) {}
  }
  FallCheck f; { Hold hold; f = core.motion.last; }
  if(f.count != told) { told = f.count; if(told) Serial.printf("Knock %.1f g (a fall from %.1f g)  drop:%d still:%d angle:%.0f  -> %s\n", f.hit, f.need, f.drop, f.still, f.angle, f.fall ? "possible fall" : "not a fall"); }

  // Writing to the flash stops the chip for a moment. Nothing is locked meanwhile, and the sensors keep their readings.
  try {
    for(Save s; ; ) {
      { Hold hold; if(!core.nextSave(s)) break; }
      if(!(s.append ? flashDisk.append(s.name, s.data.data(), s.data.size()) : flashDisk.save(s.name, s.data.data(), s.data.size()))) Serial.printf("Could not save %s\n", s.name);
    }
  } catch(const std::bad_alloc&) {}                // memory is short for a moment: later

  // A new program is ready: start it, but never in the middle of an alert. After the start it must prove itself
  uint32_t ms = millis(); bool online, moves; { Hold hold; online = core.online == 3; moves = core.hasMotion; }
  if(updater.doneAt && ms - updater.doneAt > 1000 && !needed()) startAgain(moves ? NEW_PROGRAM : NEW_WITHOUT_MOTION);
  if(updater.trial && ms > 20000 && online && (moves || blind)) { updater.good(); Serial.println("The new program works"); }
  if(updater.trial && ms > 180000) { left = 0x48554E00 | WENT_BACK; esp_ota_mark_app_invalid_rollback_and_reboot(); }

  if(++turns < 20) return;                         // the rest every 5 seconds
  turns = 0;
  int b = batteryPercent();
  Hold hold;
  core.setBattery(b);
  if(core.records.clock.known) { uint32_t t = Screen::local(core) % 86400; Serial.printf("%02d:%02d:%02d  ", (int)(t / 3600), (int)(t % 3600 / 60), (int)(t % 60)); } else Serial.print("time not known  ");
  static const char* const NET[] = {"not set up", "not connected", "no internet", "online"};
  Serial.printf("WiFi %s  password %s  home WiFi: %s  | %s%s %s  pulse=%.0f oxygen=%.0f quality=%.0f light=%.0f  sensors: light %s, motion %s, display %s  slowest=%lums  free=%u, lowest=%u\n",
    core.wifiName.c_str(), core.net.apPass.c_str(), NET[core.online], core.rest ? "RESTING, " : "", STATE_NAMES[core.guard.state], REASON_NAMES[core.guard.reason], core.ppg.now.hr, core.ppg.now.spo2, core.ppg.now.sqi, core.ppg.level,
    core.hasPpg ? "ok" : "MISSING", core.hasMotion ? "ok" : "MISSING", core.hasScreen ? "ok" : "MISSING", (unsigned long)slowest, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  slowest = 0;
}
