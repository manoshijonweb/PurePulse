// Decides whether the wearer is OK, asks when in doubt, and says when the
// family has to be told. No Arduino code in here, so it can be tested on a PC.
//
//   possible fall ......... asks for 10 seconds, counted from the impact
//   worrying reading ...... must last 30 seconds, then asks for 15 seconds
//   dangerous reading, SOS  tells the family at once
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "config.h"

enum State : uint8_t { ST_OK, ST_WATCH, ST_CANT, ST_ALERT, ST_UNKNOWN };
static const char* const STATE_NAMES[] = {"OK", "POSSIBLE_CONCERN", "CANT_MEASURE", "ALERT", "UNKNOWN"};

// These numbers are kept on the flash: only add at the end
enum Reason : uint8_t { R_NONE, R_SPO2_LOW, R_HR_HIGH, R_HR_LOW, R_USUAL_HR, R_USUAL_SPO2, R_SPO2_FLOOR, R_HR_HIGH_FLOOR, R_HR_LOW_FLOOR,
                        R_FALL, R_SOS, R_NO_SENSOR, R_NO_FINGER, R_MOVING, R_WEAK, R_SHIFTED, R_LOW_SQI, R_MEASURING,
                        R_BOOT, R_FINGER_OFF, R_LOW_BATTERY, R_PHONE_OK, REASONS };       // the last four are only notes in the list of what happened
static const char* const REASON_NAMES[] = {"ok", "spo2_low", "hr_high", "hr_low", "usual_hr", "usual_spo2", "spo2_floor", "hr_high_floor", "hr_low_floor",
                        "fall", "sos", "no_sensor", "no_finger", "moving", "weak_signal", "sensor_shifted", "low_sqi", "measuring",
                        "boot", "finger_off", "low_battery", "phone_ok"};
inline bool isReading(uint8_t k) { return k >= R_SPO2_LOW && k <= R_HR_LOW_FLOOR; }
inline bool isFloor(uint8_t k) { return k >= R_SPO2_FLOOR && k <= R_HR_LOW_FLOOR; }
inline bool isOxygen(uint8_t k) { return k == R_SPO2_LOW || k == R_SPO2_FLOOR || k == R_USUAL_SPO2; }
inline bool isAlert(uint8_t k) { return k > R_NONE && k <= R_SOS; }

// How an alert ended. Also kept on the flash.
enum How : uint8_t { H_OPEN, H_PRESSED, H_UP, H_ANSWERED, H_WEARER, H_RECOVERED, H_RESTART, HOWS };
static const char* const HOW_NAMES[] = {"open", "pressed", "up", "answered", "wearer", "recovered", "restart"};

struct Alert {
  bool     open = false;
  Reason   kind = R_NONE;
  How      how = H_OPEN;
  uint32_t id = 0, at = 0, told = 0, ended = 0;    // seconds since start. told 0 = still asking the wearer
  uint32_t until = 0;                              // in ms: when asking ends
  float    hr = 0, spo2 = 0;
  char     by[24] = "", who[24] = "";              // who asked for help from a phone, and who is going
  bool asking() const { return open && !told; }
};

struct Guard {
  struct Input {
    float hr = 0, spo2 = 0;                        // 0 unless clear
    float usualHr = 0, usualSpo2 = 0;              // 0 = not known yet
    Reason trouble = R_NONE;                       // why there is no clear reading
    bool  seesMotion = true;
  };
  enum Step { ASKED, TOLD, ENDED };
  struct Listener { virtual void alertStep(Step s) = 0; };

  State    state = ST_UNKNOWN;
  Reason   reason = R_NONE;
  uint32_t since = 0;
  Alert    alert;
  Listener* out = nullptr;

  void reset() { Listener* o = out; uint32_t id = alert.id, u = up, m = ms; *this = Guard(); out = o; alert.id = id; since = up = u; ms = m; }

  // Call often: a question ends on time, not at the next full second
  void tick(uint32_t nowMs, uint32_t nowUp) {
    ms = nowMs; up = nowUp;
    if(alert.asking() && (int32_t)(ms - alert.until) >= 0) tell();
  }

  void second(const Input& in) {
    bool clean = in.hr > 0;
    hr = in.hr; spo2 = in.spo2; trouble = in.trouble;

    // Dangerous readings
    Reason floor = !clean ? R_NONE : spo2 > 0 && spo2 < Limit::SPO2_FLOOR ? R_SPO2_FLOOR : hr > Limit::HR_HIGH_FLOOR ? R_HR_HIGH_FLOOR : hr < Limit::HR_LOW_FLOOR ? R_HR_LOW_FLOOR : R_NONE;
    floorFor = floor != R_NONE ? floorFor + 1 : 0;
    if(floorFor >= (in.seesMotion ? Limit::FLOOR_SECONDS : Limit::FLOOR_SECONDS_BLIND) && allowed(floor)) raise(floor, 0);

    // Worrying readings: when they last
    Reason worry = floor != R_NONE ? floor : !clean ? R_NONE
      : spo2 > 0 && spo2 < Limit::SPO2_LOW ? R_SPO2_LOW : hr > Limit::HR_HIGH ? R_HR_HIGH : hr < Limit::HR_LOW ? R_HR_LOW
      : in.usualHr > 0 && fabsf(hr - in.usualHr) > Limit::HR_CHANGE ? R_USUAL_HR
      : in.usualSpo2 > 0 && spo2 > 0 && in.usualSpo2 - spo2 >= Limit::SPO2_CHANGE ? R_USUAL_SPO2 : R_NONE;
    if(worry != R_NONE)      { concern = worry; concernFor++; good = 0; lostFor = 0; }
    else if(clean)           { lostFor = 0; if(++good >= 5) calm(); }
    else if(++lostFor > 30)  { calm(); good = 0; }
    if(concernFor >= Limit::WATCH_SECONDS && worry != R_NONE && allowed(concern)) raise(concern, Limit::ASK_SECONDS * 1000);

    if(alert.open && isReading(alert.kind) && good >= (alert.told ? 60 : 5)) end(H_RECOVERED);

    // A short gap does not change "OK": the finger moves all the time
    if(clean) clearAt = up;
    bool ok = clean || (state == ST_OK && up - clearAt < 8 && in.trouble != R_NO_SENSOR && in.trouble != R_NO_FINGER);
    if(alert.open)             set(alert.told ? ST_ALERT : ST_WATCH, alert.kind);
    else if(concern != R_NONE) set(ST_WATCH, concern);
    else if(ok)                set(ST_OK, R_NONE);
    else                       set(in.trouble == R_NO_SENSOR ? ST_UNKNOWN : ST_CANT, in.trouble);
  }

  // A possible fall whose impact was this many hundredths of a second ago
  void fall(int ago) { raise(R_FALL, ago > (Limit::FALL_SECONDS - Limit::ASK_LEAST) * 100 ? Limit::ASK_LEAST * 1000 : Limit::FALL_SECONDS * 1000 - ago * 10); }
  void gotUp() { if(alert.asking() && alert.kind == R_FALL) end(H_UP); }
  void sos(const char* who) { raise(R_SOS, 0, who); }

  // Somebody said "I'm going"
  bool answer(uint32_t id, const char* who) {
    if(!alert.open || (id && id != alert.id)) return false;
    copy(alert.who, who);
    end(H_ANSWERED);
    return true;
  }

  // The wearer pressed the button: "I'm OK". True if it meant something.
  bool press() { if(!alert.open) return false; end(alert.told ? H_WEARER : H_PRESSED); return true; }

  // The watch restarted in the middle of an alert: go on under the same number. If the family knew already, tell them again
  void resume(uint32_t id, Reason kind, bool told) { alert = Alert(); alert.id = id - 1; raise(kind, told || kind == R_SOS ? 0 : Limit::ASK_SECONDS * 1000); }

  int askSeconds() const { int32_t left = alert.until - ms; return !alert.asking() || left <= 0 ? 0 : (left + 999) / 1000; }

private:
  uint32_t ms = 0, up = 0, quietUntil = 0, clearAt = 0, rangAt = 0;
  Reason   concern = R_NONE, quietKind = R_NONE, trouble = R_NONE;
  int      concernFor = 0, floorFor = 0, good = 0, lostFor = 0;
  float    hr = 0, spo2 = 0;

  void calm() { concern = R_NONE; concernFor = 0; }
  void set(State s, Reason r) { if(s != state) since = up; state = s; reason = r; }
  static void copy(char (&to)[24], const char* from) { strncpy(to, from, 23); to[23] = 0; }
  static int rank(Reason k) { return k == R_SOS ? 4 : k == R_FALL ? 3 : isFloor(k) ? 2 : isReading(k) ? 1 : 0; }

  // The same worry stays quiet for a while after someone took care of it, a worse one does not
  bool allowed(Reason k) const { return up >= quietUntil || isOxygen(k) != isOxygen(quietKind) || (isFloor(k) && !isFloor(quietKind)); }

  void raise(Reason kind, int askMs, const char* who = "") {
    if(alert.open) {
      // Called for help or fell again: ring at once, do not wait for the next turn
      if(kind == alert.kind && (kind == R_SOS || kind == R_FALL) && alert.told && up - rangAt >= 30) { rangAt = up; if(*who) copy(alert.by, who); out->alertStep(TOLD); return; }
      if(rank(kind) <= rank(alert.kind)) return;
      if(alert.told) askMs = 0;                    // the family is on the phone already
      alert.kind = kind; alert.at = up; alert.told = 0;
    } else {
      uint32_t id = alert.id + 1;
      alert = Alert();
      alert.open = true; alert.id = id; alert.kind = kind; alert.at = up;
    }
    alert.hr = hr; alert.spo2 = spo2; alert.until = ms + askMs;
    copy(alert.by, who);
    good = 0;
    if(askMs > 0) { set(ST_WATCH, kind); out->alertStep(ASKED); }
    else tell();
  }
  void tell() { alert.told = rangAt = up ? up : 1; set(ST_ALERT, alert.kind); out->alertStep(TOLD); }
  void end(How how) {
    alert.how = how; alert.open = false; alert.ended = up;
    if(isReading(alert.kind) && (how != H_RECOVERED || alert.told)) { quietKind = alert.kind; quietUntil = up + (alert.told && !isFloor(alert.kind) ? Limit::QUIET_TOLD_SECONDS : Limit::QUIET_SECONDS); }
    calm(); floorFor = 0; good = 0;
    if(hr > 0) set(ST_OK, R_NONE); else set(trouble == R_NO_SENSOR ? ST_UNKNOWN : ST_CANT, trouble);
    out->alertStep(ENDED);
  }
};
