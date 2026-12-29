// New programs over the WiFi, sent by tools/push.py.
// Whoever can change the program controls the watch. So it only takes programs that are signed with the owner's key.
// That key stays on the owner's computer. The watch knows only its public half, from update_key.h, which the tool makes.
// Without that file, updates over the WiFi are switched off.
// The old program stays as a spare. A new one is on trial until it has reached the internet: if it crashes or does
// not get there in 3 minutes, the watch goes back to the old one.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_app_desc.h>
#include <esp_http_server.h>
#include <esp_ota_ops.h>
#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <string>
#if __has_include("update_key.h")
  #include "update_key.h"
#else
  #define UPDATE_KEY ""
#endif

extern "C" bool verifyRollbackLater() { return true; }       // Arduino must not call a new program good before we do

struct Updater {
  bool trial = false;                              // this program is new and has not proved itself yet
  volatile uint32_t doneAt = 0;                    // a new program is ready to start, since then in ms

  void begin() { esp_ota_img_states_t s; trial = esp_ota_get_state_partition(esp_ota_get_running_partition(), &s) == ESP_OK && s == ESP_OTA_IMG_PENDING_VERIFY; }
  void good()  { trial = false; esp_ota_mark_app_valid_cancel_rollback(); }

  // Which program runs, and a new code that counts once, so nobody can send an old permission again
  std::string about() {
    for(int i = 0; i < 4; i++) snprintf(code + i * 8, 9, "%08lx", (unsigned long)esp_random());
    char version[9]; esp_app_get_elf_sha256(version, sizeof(version));
    JsonDocument d; d["on"] = sizeof(UPDATE_KEY) > 1; d["version"] = version; d["trial"] = trial; d["room"] = place() ? place()->size : 0; d["code"] = code;
    std::string s; serializeJson(d, s); return s;
  }

  // First the permission: size and fingerprint of the program, signed by the owner. Gives what is wrong, or nullptr.
  const char* permit(const char* body) {
    JsonDocument d; if(deserializeJson(d, body)) return "not understood";
    const char* sign = d["sign"] | ""; const char* sha = d["sha"] | ""; uint32_t n = d["size"] | 0;
    size = 0;
    if(sizeof(UPDATE_KEY) <= 1) return "updates over the WiFi are switched off";
    if(trial || doneAt) return "the last program is still on trial, try again in 3 minutes";
    if(!place()) return "this watch needs the cable once more";
    if(n < 100000 || n > place()->size) return "the program is too big";
    if(strlen(sha) != 64 || !*code) return "ask for a new code first";
    char text[128]; snprintf(text, sizeof(text), "%s:%lu:%s", code, (unsigned long)n, sha); *code = 0;
    if(!ours(text, sign)) return "not signed with the key of this watch";
    strlcpy(want, sha, sizeof(want)); size = n; since = millis();
    return nullptr;
  }

  // Then the program itself, straight into the free place. stop: something more important has happened
  template<class F> const char* take(httpd_req_t* req, char* part, size_t most, F stop) {
    if(!size || req->content_len != size || millis() - since > 30000) return "no permission";
    size = 0;
    const esp_partition_t* to = place(); esp_ota_handle_t h;
    if(esp_ota_begin(to, OTA_WITH_SEQUENTIAL_WRITES, &h) != ESP_OK) return "the watch could not prepare";
    mbedtls_sha256_context sha; mbedtls_sha256_init(&sha); mbedtls_sha256_starts(&sha, 0);
    const char* bad = nullptr; int late = 0;
    for(size_t left = req->content_len; left && !bad; ) {
      int k = httpd_req_recv(req, part, std::min(left, most));
      if(k == HTTPD_SOCK_ERR_TIMEOUT && ++late < 4) continue;
      if(k <= 0)                                         bad = "the connection broke";
      else if(stop())                                    bad = "somebody may need help right now";
      else if(esp_ota_write(h, part, k) != ESP_OK)       bad = "it could not be saved";
      else { late = 0; left -= k; mbedtls_sha256_update(&sha, (const uint8_t*)part, k); }
    }
    uint8_t is[32]; mbedtls_sha256_finish(&sha, is); mbedtls_sha256_free(&sha);
    char hex[65]; for(int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", is[i]);
    if(!bad && strcmp(hex, want)) bad = "it arrived damaged";
    if(bad) { esp_ota_abort(h); return bad; }
    if(esp_ota_end(h) != ESP_OK || esp_ota_set_boot_partition(to) != ESP_OK) return "this is not a program for the watch";
    doneAt = millis() | 1;
    return nullptr;
  }

private:
  char code[33] = "", want[65] = ""; uint32_t size = 0, since = 0;
  static const esp_partition_t* place() { const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr); return p == esp_ota_get_running_partition() ? nullptr : p; }
  static bool ours(const char* text, const char* sign) {
    uint8_t hash[32], raw[80]; size_t n = 0; mbedtls_pk_context key; mbedtls_pk_init(&key);
    bool yes = !mbedtls_base64_decode(raw, sizeof(raw), &n, (const uint8_t*)sign, strlen(sign)) && !mbedtls_sha256((const uint8_t*)text, strlen(text), hash, 0)
      && !mbedtls_pk_parse_public_key(&key, (const uint8_t*)UPDATE_KEY, sizeof(UPDATE_KEY)) && !mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, hash, sizeof(hash), raw, n);
    mbedtls_pk_free(&key);
    return yes;
  }
};
