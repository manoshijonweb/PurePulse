# PurePulse v3: what the watch promises, and how the page talks to it

Goal (owner's words): "Major objective is detecting fall for elderly and sending notification to a person."
Also: less clunky, light, no needless delays, faster oxygen.

## Three promises
1. A possible fall is noticed and asked about within about 2 seconds of the impact.
2. No answer 10 seconds after the impact: every family phone rings, also locked and far away, again after 20 and 40 seconds, then every minute and later less often, until someone answers.
3. The page and the watch always say honestly whether that would work right now.

## One simple rule for every alert
| What | The watch asks "Are you OK?" for | Then |
|---|---|---|
| Possible fall | 10 s, counted from the impact | everyone is told |
| Worrying reading that lasted 30 s | 15 s | everyone is told |
| Dangerous reading, SOS | not at all | everyone is told at once |
A press on the watch while it asks = "I'm OK", nobody is told. Getting up and moving also ends a fall question.
After "told", the alert ends when a person says "I'm going" (on the page, in the push message), when the wearer
presses the button (the family is told "pressed I'm OK, please still call"), or, for readings, when they are normal for a minute.
There is ONE list of people. No first and second group any more.

## How phones get told
- The free app **ntfy** (ntfy.sh). No account. The whole family subscribes to one secret address made by the watch,
  like `pp-k7mq-4xwd-r9tn`. The message has up to 3 buttons with names ("Sara is going"); tapping the message calls the wearer
  if a phone number is saved. iPhone: "Critical alerts for max priority" in ntfy's settings makes it sound even when muted (app 1.9.0 or later).
  Android: "Keep alerting for highest priority" (settings) and "Instant delivery" (for the address) make it ring until stopped and without delay.
- iPhones get ntfy's messages through Google's and Apple's services, where some are lost at certain times of every hour
  ([ntfy issue 2249](https://github.com/binwiederhier/ntfy/issues/2249)). That is why urgent alerts repeat after 20 and 40 seconds.
- If the watch goes silent (off, empty, no WiFi), the push service itself tells the family after 1 to 2 hours.
- Pages that are open in the house also show the alert and beep.

## Requests. JSON unless noted. Every POST needs the header `X-PurePulse: 1`. Errors: status 4xx and {"error":"text in lower case, for people"}
### GET /api/live?w=<last wave position>    asked twice a second
```
{ "boot":4711,                 // changes when the watch restarted: forget cached lists and wave position
  "now":1798117000,"clock":true,   // seconds. A real date only if clock is true, otherwise seconds since start
  "demo":"",                   // "" or the running situation: normal, moving, off, low, fall, sos
  "name":"Mum",
  "state":"OK",                // OK, POSSIBLE_CONCERN, CANT_MEASURE, ALERT, UNKNOWN
  "reason":"ok",               // ok, spo2_low, hr_high, hr_low, usual_hr, usual_spo2, spo2_floor, hr_high_floor, hr_low_floor,
                               // fall, sos, no_sensor, no_finger, moving, weak_signal, sensor_shifted, low_sqi, measuring
  "since":1798116000,
  "finger":true,"progress":100,    // progress: percent of the way to the first number after a finger was put on
  "hr":72.1,"spo2":97.0,       // 0 = none
  "sure":true,                 // false = a first estimate or an unclear signal: show it lighter, it is not used for alerts
  "sqi":82,                    // signal, 0 to 100
  "ask":0,                     // seconds left while the watch asks "Are you OK?" (state is then POSSIBLE_CONCERN, alert.told is 0)
  "alert":{"id":17,"kind":"fall","t":1798116990,"told":1798117000,"sent":1798117001,"hr":0,"spo2":0,"by":"Rosa"},
                               // only while one is open. told 0 = still asking. sent 0 = no message has left yet. by: who pressed SOS on a page, or ""
  "last":{"id":16,"kind":"fall","t":1798110000,"end":1798110050,"how":"answered","who":"Sara","told":true},
                               // the latest alert that ended in the last 15 minutes. how: pressed, up, answered, wearer, recovered
  "net":3,                     // 0 no home WiFi saved, 1 not connected, 2 on the WiFi but no internet, 3 online
  "why":"",                    // when net is 1: "password", "missing" (network not found) or ""
  "address":"192.168.1.23",    // on the home WiFi, or ""
  "ready":1,                   // how many people have confirmed that their phone rings in a test
  "full":1798579797,           // ntfy's free messages of the day are used up: when there are new ones. Missing when there are some
  "test":0,                    // test message: 0 none, 1 sending, 2 sent, 3 not sent
  "light":true,"motion":true,"screen":true,   // sensors answering
  "battery":80,                // missing when not measured
  "rest":1798116700,           // the watch rests: since when nothing has moved. Missing when it does not
  "knock":{"t":1798116990,"hit":3.1,"angle":84,"drop":true,"still":true,"fall":true},   // last hard knock, missing if none
  "revLog":3,"revHistory":2,"revSettings":5,     // fetch the list again when its number changed
                               // "now" grows every second while the watch works: still for 5 s = lost. "wave" stands still when the light sensor is unplugged
  "wave":1234,"points":[0,12,40] }      // pulse picture, 25 points a second, -100 to 100, since position w
```
### GET /api/settings
```
{ "wearer":"Mum","phone":"+971501234567",        // phone may be ""
  "people":[{"name":"Sara","ok":1798110000},{"name":"Omar","ok":0}],   // ok: last time this person tapped their name in a message, 0 = never. At most 6
  "silent":true,"daily":true,   // tell the family when the watch goes silent; one quiet "all is well" message in the evening
  "topic":"pp-k7mq-4xwd-r9tn","wifi":"Home","wifiName":"PurePulse-AB12" } // wifi: home WiFi name or ""
```
### GET /api/log    newest last, at most 60
`[{"t":1798110000,"kind":"fall","how":"answered","who":"Sara","told":10,"sent":11,"end":50,"hr":0,"spo2":0}]`
told, sent, end: seconds after t, 0 = did not happen. how: open, pressed (before anyone was told), up (got up), answered (who), wearer (pressed after the family was told), recovered, restart.
kind is a reason from above, or one of these without an ending: boot, finger_off, low_battery, phone_ok (who tapped their name in a test).
### GET /api/update
`{"on":true,"version":"33787f25","trial":false,"room":1572864,"code":"..."}`   on: the watch knows a key. trial: a new program has not proved itself yet. code: counts once, for the signature
### GET /api/history    binary, 12 bytes for each 10 minutes, oldest first, at most 1008
uint32 t (little endian), then bytes: hr, hrMin, hrMax, spo2 x 2, spo2Min x 2, clean (percent of the time with a clear reading), state (0 OK, 1 concern, 2 can't measure, 3 alert, 4 unknown), spare
### GET /api/scan
`{"busy":true,"list":[{"ssid":"Home","rssi":-52,"open":false}]}`   starts a search when none is running; ask again every second until busy is false
### POST
| Path | Body | |
|---|---|---|
| /api/time | {"t":unix,"zone":minutes east} | send when clock is false |
| /api/settings | any of wearer, phone, people:[{name}], silent, daily | ok is kept for names that stay |
| /api/wifi | {"ssid","pass"} | ssid "" forgets it |
| /api/test | {} | rings every phone now, with name buttons |
| /api/answer | {"who","id"} | "I'm going" |
| /api/sos | {"who"} | raises the alarm from a page |
| /api/buzz | {} | short test of buzzer and motor |
| /api/demo | {"play":"normal"} | also moving, off, low, fall, sos, stop |
| /api/press | {} | demo only: presses the watch's button |
| /api/update | {"size","sha","sign"} | permission for a new program, valid for 30 s. sign: ECDSA signature (base64) of "code:size:sha" with the owner's key |
| /api/program | the program itself | needs the permission. The watch then restarts with it |
| /api/clear | {} | deletes everything saved except the WiFi details and the address |
