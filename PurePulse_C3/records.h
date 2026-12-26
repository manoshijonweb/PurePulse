// The clock, the list of what happened, and a week of history.
// No Arduino code in here, so it can be tested on a PC.
#pragma once
#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <string>
#include "guard.h"

// Where things are kept when the power is off
struct Disk {
  virtual bool   save(const char* name, const void* data, size_t n) = 0;
  virtual bool   append(const char* name, const void* data, size_t n) = 0;
  virtual size_t size(const char* name) = 0;
  virtual size_t load(const char* name, void* data, size_t most, size_t from) = 0;
  virtual void   remove(const char* name) = 0;
};
struct Save { const char* name = nullptr; std::string data; bool append = false; };      // one thing to write

// The board has no clock of its own. Until the internet or a phone tells it the
// time, times are seconds since it started. Those are far below any real date,
// so they can be told apart and corrected later.
static const uint32_t REAL_TIME = 1000000000u;
struct Clock {
  uint32_t offset = 0; bool known = false;
  uint32_t at(uint32_t up) const { return known ? up + offset : up; }
};

struct Record {                                    // one line in the list. told, sent and end: seconds after t, 0 = did not happen
  uint32_t t = 0, id = 0;
  uint16_t told = 0, sent = 0, end = 0;
  uint8_t  kind = 0, how = 0, hr = 0, spo2 = 0;
  char     who[24] = "";
};

struct __attribute__((packed)) Slot {              // 10 minutes. The page reads these bytes directly.
  uint32_t t; uint8_t hr, hrMin, hrMax, spo2x2, spo2Minx2, clean, state, spare;
};
static_assert(sizeof(Slot) == 12, "the page expects 12 bytes");

struct Records {
  static const int LOG = 60, SLOTS = 7 * 144, SLOT_SECONDS = 600;
  Record log[LOG];     int logCount = 0;           // oldest first
  Slot   slots[SLOTS]; int slotCount = 0, unsaved = 0;      // unsaved: this many of the newest are not on the flash yet
  uint32_t logRev = 1, slotRev = 1;
  Clock  clock;
  bool   keep = true, logChanged = false;          // keep: false in the demo, nothing is saved then
  float  usualHr = 0, usualSpo2 = 0;

  void clear() { logCount = slotCount = unsaved = inFile = 0; logChanged = false; usualHr = usualSpo2 = 0; startSlot(); logRev++; slotRev++; }

  void load(Disk* disk) {
    clear();
    logCount = disk->load("log", log, sizeof(log), 0) / sizeof(Record);
    for(int i = 0; i < logCount; i++) {
      Record& r = log[i];
      r.who[sizeof(r.who) - 1] = 0;
      if(r.kind >= REASONS || r.how >= HOWS) { logCount = i; break; }
      if(r.t < REAL_TIME) r.t = 0;                 // from an earlier start whose time was never known
    }
    bool newest = true;                            // only the newest alert can still be open
    for(int i = logCount - 1; i >= 0; i--) if(isAlert(log[i].kind)) { if(!newest && log[i].how == H_OPEN) log[i].how = H_RESTART; newest = false; }
    size_t have = disk->size("history") / sizeof(Slot), from = have > (size_t)SLOTS ? have - SLOTS : 0;
    slotCount = disk->load("history", slots, sizeof(slots), from * sizeof(Slot)) / sizeof(Slot);
    // Leave out what cannot be true, after a damaged file
    slotCount = std::remove_if(slots, slots + slotCount, [](const Slot& s) { return s.t < REAL_TIME || s.clean > 100 || s.state > ST_CANT || s.hrMin > s.hr || s.hr > s.hrMax || s.spo2x2 > 200; }) - slots;
    inFile = have;
    if(from > (size_t)SLOTS || disk->size("history") % sizeof(Slot)) { disk->save("history", slots, slotCount * sizeof(Slot)); inFile = slotCount; }
    learnUsual();
  }

  // The next thing that should go to the flash. False if there is none.
  bool next(Save& s) {
    if(!keep) return false;
    if(logChanged) { s.name = "log"; s.append = false; s.data.assign((const char*)log, logCount * sizeof(Record)); logChanged = false; return true; }
    if(unsaved && clock.known) {
      s.name = "history"; s.append = inFile < 4 * SLOTS;            // once a month the file is written anew, so it stays small
      int n = s.append ? unsaved : slotCount;
      s.data.assign((const char*)(slots + slotCount - n), n * sizeof(Slot)); inFile = s.append ? inFile + n : n; unsaved = 0;
      return true;
    }
    return false;
  }

  uint32_t lastId() const { uint32_t id = 0; for(int i = 0; i < logCount; i++) id = std::max(id, log[i].id); return id; }
  Record*  alert(uint32_t id) { for(int i = logCount - 1; i >= 0; i--) if(log[i].id == id && id) return &log[i]; return nullptr; }

  Record& add(uint8_t kind, uint32_t up, uint32_t id = 0, const char* who = "") {
    bool again = !id && logCount && log[logCount - 1].kind == kind && !strcmp(log[logCount - 1].who, who);
    if(!again) {
      if(logCount == LOG) { std::move(log + 1, log + LOG, log); logCount--; }
      logCount++;
    }
    Record& r = log[logCount - 1] = Record();
    r.t = clock.at(up); r.id = id; r.kind = kind;
    strncpy(r.who, who, sizeof(r.who) - 1);
    changed();
    return r;
  }
  void changed() { logRev++; logChanged = true; }

  void setTime(uint32_t up, uint32_t real) {
    bool first = !clock.known;
    clock.offset = real - up; clock.known = true;
    if(!first) return;
    for(int i = 0; i < logCount; i++)  if(log[i].t && log[i].t < REAL_TIME) { log[i].t += clock.offset; changed(); }
    for(int i = 0; i < slotCount; i++) if(slots[i].t < REAL_TIME) { slots[i].t += clock.offset; slotRev++; }
  }

  // Once a second. hr and spo2 are 0 unless clear.
  void second(uint32_t up, float hr, float spo2, State st) {
    if(!slotFor) slotUp = up;
    slotFor++;
    uint8_t h = byte(hr), s = byte(spo2 * 2);
    if(h) { hrN++; hrSum += hr; hrLo = std::min(hrLo, h); hrHi = std::max(hrHi, h); }
    if(s) { spN++; spSum += spo2; spLo = std::min(spLo, s); }
    static const uint8_t RANK[] = {0, 2, 1, 3, 1};         // the worst state colours the whole slot
    if(st == ST_CANT || st == ST_UNKNOWN) cant++;
    else if(RANK[st] > RANK[worst]) worst = st;
    if(slotFor >= SLOT_SECONDS) endSlot();
  }

  void addSlot(const Slot& s) {
    if(slotCount == SLOTS) { std::move(slots + 1, slots + SLOTS, slots); slotCount--; }
    slots[slotCount++] = s;
    slotRev++;
    if(keep && unsaved < SLOTS) unsaved++;
  }

  // The middle of the clear readings of the last week, once there are 2 hours of them
  void learnUsual() {
    static uint8_t a[SLOTS];
    int n = 0; for(int i = 0; i < slotCount; i++) if(slots[i].hr && slots[i].clean >= 30) a[n++] = slots[i].hr;
    usualHr = n >= 12 ? middle(a, n) : 0;
    n = 0;     for(int i = 0; i < slotCount; i++) if(slots[i].spo2x2 && slots[i].clean >= 30) a[n++] = slots[i].spo2x2;
    usualSpo2 = n >= 12 ? middle(a, n) / 2.0f : 0;
  }

private:
  int inFile = 0;                                  // slots in the file
  int slotFor = 0, hrN = 0, spN = 0, cant = 0; uint32_t slotUp = 0;
  float hrSum = 0, spSum = 0; uint8_t hrLo = 255, hrHi = 0, spLo = 255, worst = ST_OK;

  static uint8_t byte(float v) { return v <= 0 ? 0 : v >= 255 ? 255 : (uint8_t)(v + 0.5f); }
  static uint8_t middle(uint8_t* a, int n) { std::nth_element(a, a + n / 2, a + n); return a[n / 2]; }
  void startSlot() { slotFor = hrN = spN = cant = 0; hrSum = spSum = 0; hrLo = 255; hrHi = 0; spLo = 255; worst = ST_OK; }
  void endSlot() {
    Slot s = {};
    s.t = clock.at(slotUp);
    if(hrN) { s.hr = byte(hrSum / hrN); s.hrMin = hrLo; s.hrMax = hrHi; }
    if(spN) { s.spo2x2 = byte(2 * spSum / spN); s.spo2Minx2 = spLo; }
    s.clean = hrN * 100 / slotFor;
    s.state = worst != ST_OK ? worst : cant * 2 > slotFor ? (uint8_t)ST_CANT : (uint8_t)ST_OK;
    startSlot();
    addSlot(s);
    learnUsual();
  }
};
