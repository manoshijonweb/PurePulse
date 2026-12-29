// Everything you might want to change is in this file.
#pragma once

// ---------------- PINS (ESP32-C3 SuperMini) ----------------
#define PIN_SDA        6     // MAX30102, MPU6050 and OLED share these two wires
#define PIN_SCL        7
#define PIN_MOTOR      3     // to the transistor, never straight to the motor
#define PIN_BOOT       9     // the BOOT button already on the board
#define PIN_BUTTON     4     // the red button, other leg to GND
#define PIN_LED        8     // LED through 220 ohm to GND
#define PIN_BUZZER     10    // optional: an active buzzer, if you ever add one
#define PIN_BATTERY    -1    // optional: 0 when the two battery resistors are fitted (see README)
#define BATTERY_RATIO  2.0f  // two equal resistors halve the voltage

// The display stands upright in the watch, with its pins toward the hand.
#define SCREEN_TURN    3     // 1 if the text is upside down

// Some cheap MAX30102 boards have red and infrared swapped. If oxygen is always
// far too low with a good signal, change this to true.
#define SWAP_RED_IR    false

// ---------------- ALERTS ----------------
// The page shows these but cannot change them.
namespace Limit {
  const float SPO2_LOW = 92,  SPO2_FLOOR = 88;      // percent
  const float HR_HIGH = 110,  HR_HIGH_FLOOR = 140;  // beats a minute
  const float HR_LOW = 45,    HR_LOW_FLOOR = 40;
  const float HR_CHANGE = 25, SPO2_CHANGE = 4;      // away from the wearer's usual
  const int FALL_SECONDS  = 10;    // after a possible fall: time to press the button, counted from the impact
  const int ASK_LEAST     = 8;     // but never less than this
  const int WATCH_SECONDS = 30;    // a worrying reading must last this long
  const int ASK_SECONDS   = 15;    // then the wearer has this long to press the button
  const int FLOOR_SECONDS = 8;     // a dangerous reading must be clear for this long, then the family is told at once
  const int FLOOR_SECONDS_BLIND = 30;   // the same without a movement sensor: a shake can look like low oxygen
  const int QUIET_SECONDS = 300;   // the same worry does not come back sooner than this ...
  const int QUIET_TOLD_SECONDS = 1800;   // ... or this, if the family knew about it. Dangerous readings always use the shorter time
  const int OFF_SECONDS   = 600;   // finger off this long: a gentle reminder
  const int SOS_HOLD_MS   = 2000;  // hold the button this long to call for help
  const int REST_SECONDS  = 300;   // nothing has moved for this long: the watch rests, because maybe nobody wears it
  const float WAKE_G      = 0.12f; // it wakes when the pull changes this much for 0.05 s: somebody picks it up or puts it on
}

// ---------------- FALLS ----------------
// After a bump of the arm the watch asks "Are you OK?" if the bump was harder than NEED_G, times everything that speaks against a fall.
// Tune these with the "Knock" lines in the Serial Monitor, or in Setup on the page.
namespace Fall {
  const float NEED_G     = 2.1f;    // enough if the arm then rests in a new position. Lower = notices softer falls, asks more often
  const float SAME_PLACE = 1.35f;   // times harder if the arm did not turn at all
  const float SERIES     = 2.0f;    // times harder if there were similar bumps in the 3 seconds before (clapping, running)
  const float MOVES_ON   = 1.4f;    // times harder if the arm goes on moving afterwards
  const float EASE       = 1.08f;   // after each question that was answered: this many times harder ...
  const float EASE_MOST  = 1.26f;   // ... at most this ...
  const float EASE_HOURS = 8;       // ... and one step is forgotten in this time
  const float BUMP_G     = 1.8f;    // softer bumps are not looked at
  const float KNOCK_G    = 2.0f;    // bumps from here on are shown as the last knock, for tuning
  const float TURN_DPS   = 200;     // a fast turn in degrees a second (only shown with the last knock)
}
