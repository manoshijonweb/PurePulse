// The watch's own WiFi, the home WiFi, and the secure line to the family's phones.
#pragma once
#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <lwip/netdb.h>
#include "core.h"

// The network side tells here when it begins a new step, and which: 1 the WiFi, 2 looking for the internet, 3 a message.
// Even a step that fails is over in about 20 seconds. If one never ends, the watch starts again.
inline volatile uint32_t netAlive = 0;             // in ms
inline volatile uint8_t  netStep = 0;
inline void netAt(uint8_t step) { netStep = step; netAlive = millis(); }

// Does somebody open the door? Never use connect(name) or hostByName() of Arduino for this: they empty the list of known
// addresses without locking it. While the clock looks for its server, that crashes the watch (seen with version 3.3.11).
inline bool knock(const char* name) {
  netAt(2);
  addrinfo want = {}, *found = nullptr; want.ai_family = AF_INET; want.ai_socktype = SOCK_STREAM;
  if(getaddrinfo(name, "443", &want, &found) || !found) return false;
  IPAddress at(((sockaddr_in*)found->ai_addr)->sin_addr.s_addr); freeaddrinfo(found);
  netAt(2);
  NetworkClient door; bool yes = door.connect(at, 443, 4000); door.stop();
  return yes;
}

// One secure connection that stays open between requests: opening it takes about
// 3 seconds and 47 KB of memory, using it again a quarter of a second.
struct SecureWeb : Web {
  uint32_t date = 0;                               // the time that the other side told, 0 = none yet

  int ask(const char* method, const std::string& url, const std::string& body, std::string& answer) override {
    for(int go = 0; go < 2; go++) {
      netAt(3);
      bool old = line;
      if(!line) {
        esp_http_client_config_t c = {};
        c.url = url.c_str(); c.crt_bundle_attach = esp_crt_bundle_attach; c.timeout_ms = 8000; c.keep_alive_enable = true;
        c.disable_auto_redirect = true; c.buffer_size = 1024; c.buffer_size_tx = 1024; c.event_handler = onData; c.user_data = this;
        if(!(line = esp_http_client_init(&c))) return 0;
      }
      answer.clear(); into = &answer;
      esp_http_client_set_url(line, url.c_str());
      esp_http_client_set_method(line, !strcmp(method, "POST") ? HTTP_METHOD_POST : !strcmp(method, "DELETE") ? HTTP_METHOD_DELETE : HTTP_METHOD_GET);
      esp_http_client_set_post_field(line, body.empty() ? nullptr : body.data(), body.size());
      if(body.empty()) esp_http_client_delete_header(line, "Content-Type"); else esp_http_client_set_header(line, "Content-Type", "application/json");
      if(esp_http_client_perform(line) == ESP_OK) return esp_http_client_get_status_code(line);
      close();
      if(!old) return 0;                           // an open line may have been closed by the other side: once more with a new one
    }
    return 0;
  }
  void close() override { if(line) esp_http_client_cleanup(line); line = nullptr; }

private:
  esp_http_client_handle_t line = nullptr;
  std::string* into = nullptr;
  static esp_err_t onData(esp_http_client_event_t* e) {
    SecureWeb* w = (SecureWeb*)e->user_data;
    if(e->event_id == HTTP_EVENT_ON_DATA && w->into->size() < 8000) try { w->into->append((const char*)e->data, e->data_len); } catch(const std::bad_alloc&) {}       // the caller cannot pass on exceptions
    if(e->event_id == HTTP_EVENT_ON_HEADER && !strcasecmp(e->header_key, "Date")) { tm t = {}; if(strptime(e->header_value, "%a, %d %b %Y %H:%M:%S", &t)) w->date = mktime(&t); }
    return ESP_OK;
  }
};

struct Radio {
  std::string ssid, pass, why;                     // the home WiFi, and what is wrong with it: "password", "missing" or ""
  bool joined = false, own = false;                // on the home WiFi, own WiFi switched on
  int  phones = 0;                                 // on the own WiFi

  void begin(const char* name, const char* password) {
    this->name = name; this->password = password;
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.setMinSecurity(WIFI_AUTH_WPA_PSK);        // also join older routers
    WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t i) { reason = i.wifi_sta_disconnected.reason; }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    ownOn();
    configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    MDNS.begin("purepulse"); MDNS.addService("http", "tcp", 80);
  }

  void use(const std::string& s, const std::string& p) { ssid = s; pass = p; why = ""; tries = channel = 0; stopped = false; tryAt = millis(); WiFi.disconnect(); joined = false; }

  // Call often. scan: a page wants to know which networks there are. hurry: help is needed. rest: maybe nobody wears the watch. True when the list is ready.
  bool step(uint32_t ms, bool scan, bool hurry, bool rest, std::vector<Spot>& spots) {
    bool on = WiFi.status() == WL_CONNECTED;
    if(on && !joined)  { joined = true; tries = 0; why = ""; channel = WiFi.channel(); joinedAt = ms; }
    if(!on && joined)  { joined = false; lostAt = tryAt = ms; }
    phones = own ? WiFi.softAPgetStationNum() : 0;
    if(phones) phoneAt = ms;

    // The own WiFi costs much battery. Once the watch is on the home WiFi it is only there when that is lost.
    // It is also off while the watch rests, unless a phone uses it.
    if(own && ms - phoneAt > 120000 && (rest || (joined && ms - joinedAt > 120000))) { WiFi.softAPdisconnect(true); dns.stop(); own = false; }
    if(!own && !joined && !rest && ms - lostAt > 15000) ownOn();

    if(scan && !scanning) { if(!joined) WiFi.disconnect(); WiFi.scanDelete(); scanning = true; scanAt = ms; return false; }
    if(scanning) {                                 // it cannot search and connect at the same time
      int n = WiFi.scanComplete();
      if(n < 0 && ms - scanAt < 10000) { if(n == WIFI_SCAN_FAILED) WiFi.scanNetworks(true, false, false, 120); return false; }
      spots.clear();
      for(int i = 0; i < n; i++) {                 // strongest first, each name once
        std::string s = WiFi.SSID(i).c_str();
        if(s.empty() || std::any_of(spots.begin(), spots.end(), [&](const Spot& o) { return o.ssid == s; }) || spots.size() >= 15) continue;
        spots.push_back({s, (int)WiFi.RSSI(i), WiFi.encryptionType(i) == WIFI_AUTH_OPEN});
      }
      WiFi.scanDelete(); scanning = stopped = false; tryAt = ms;
      return true;
    }

    if(on || ssid.empty()) return false;
    if(reason && !stopped) {                       // the last try has failed: why, and when to go on
      uint8_t r = reason; reason = 0;
      if(r == WIFI_REASON_NO_AP_FOUND || (r >= 210 && r <= 212)) { if(!hinted) why = "missing"; }
      else if((r == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || r == WIFI_REASON_AUTH_FAIL || r == WIFI_REASON_HANDSHAKE_TIMEOUT || r == WIFI_REASON_MIC_FAILURE) && tries > 1) why = "password";
      // Looking for a network interrupts the own WiFi, so do it less often while a phone uses that
      tryAt = ms + (tries < 2 ? 500 : tries < 5 || hurry ? 8000 : phones || tries > 12 ? 60000 : 20000);
    }
    if(hurry && (int32_t)(tryAt - ms) > 15000) tryAt = ms;
    if((int32_t)(ms - tryAt) < 0) return false;
    stopped = !stopped;
    if(stopped) { WiFi.disconnect(); tryAt = ms + 300; return false; }           // it refuses a new try while the last one is running
    tries++; reason = 0; tryAt = ms + 15000;
    hinted = channel && tries % 2;                 // first where it was the last time
    WiFi.begin(ssid.c_str(), pass.empty() ? nullptr : pass.c_str(), hinted ? channel : 0);
    quiet();
    return false;
  }

private:
  std::string name, password;
  DNSServer dns;
  static inline volatile uint8_t reason = 0;       // why the last try to connect failed
  uint32_t tryAt = 0, joinedAt = 0, lostAt = 0, phoneAt = 0, scanAt = 0; int tries = 0, channel = 0; bool scanning = false, stopped = false, hinted = false;

  // SuperMini boards often have a poor antenna: at full power phones cannot even see the network
  static void quiet() { WiFi.setTxPower(WIFI_POWER_8_5dBm); }
  void ownOn() {
    WiFi.mode(WIFI_AP_STA); quiet();
    own = WiFi.softAP(name.c_str(), password.c_str(), 6, false, 4); quiet();
    WiFi.AP.enableDhcpCaptivePortal();             // the phone opens the page by itself after joining
    dns.start(53, "*", WiFi.softAPIP());
    phoneAt = millis();
  }
};
