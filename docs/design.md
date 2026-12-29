# PurePulse: what was decided and why

## Intent
Notice when an elderly person falls, and bring help. Everything else (pulse, oxygen, the page) comes second.
Easy for old hands and eyes, light, and without needless waiting.

## How should the family hear about it?
A page on the watch only alarms phones that are at home with the page open. A family member at work with a locked phone hears nothing. So the message has to go through the internet.

| Idea | Rings a locked, muted phone | Cost and effort | |
|---|---|---|---|
| **ntfy app** | yes, after one switch in the app | free, no account, one address for the whole family | **chosen** |
| **Telegram bot** | only if not muted | free, one person has to make a bot | not used |
| Page with alarm sound | only while it is open | nothing | kept, helps at home |
| Pushover | yes | 5 dollars for each phone, accounts | |
| WhatsApp | only if not muted | official way needs a business account, the others may stop any day | |
| SMS or voice call by a service | a call does | account, a credit card, cost for each message | |
| Push from the page itself | yes | needs a secure address (https), which a watch at home does not have | |
| E-mail | no | needs a mailbox password on the watch | |
| GSM module with a SIM card | a call does | about 10 dollars, more space and battery | best next step: works outdoors and without WiFi |

## Rules
- **One simple order for every alert:** ask on the wrist, then tell everybody at once. No first and second group.
- **10 seconds** from the impact to the message. Enough to press a button, short enough to matter. The secure line takes 3 seconds to open, so it is opened while the watch asks.
- The family's buttons carry their names. One tap answers, the others hear who is going, and the noise stops.
- A press by the wearer *after* the family was told does not end it silently: the family reads "pressed I'm OK, please still call".
- **Honest at all times.** The bell on the watch and the page only show "ready" when there is internet and a person has proved that their phone rings.
- The message about a silent watch is left at ntfy in advance and moved on every hour. It is delivered 2 hours after the last time. If the watch dies, nobody moves it, and it is delivered.
- Restarts lose nothing: an open alert is asked again and told again.
- If the network part hangs for 1 minute, the watch restarts itself. The list of events (`/api/log`) says why it started.
- New programs over the WiFi must be signed (ECDSA P-256), because whoever changes the program controls the watch. A password would travel unencrypted. The signature covers a code that counts once, the size and the SHA-256, and is checked before anything is written.
- A new program is on trial until it is online and the movement sensor answers. If not after 3 minutes, or if it crashes before, the old one comes back.
- ntfy gives 250 free messages a day to each internet connection. The watch asks every 15 minutes how many are left, which costs none, and says when nobody can be called. The message about a silent watch uses 24 a day.
- An alert does not wait for the check whether there is internet: it is sent at once.
- Urgent alerts repeat after 20 and 40 seconds, because a push to an iPhone is sometimes lost on its way.

## The watch
From the drawings (left wrist, rev B): the display stands upright, the red button is left of it, the motor lies on the skin, there is no buzzer, and the pulse sensor sits on a finger with a cable. So the program needs only one button, writes big, and vibrates. A buzzer still works if one is added.

## The page and the display
- **One card answers "is she OK?"** Its colour, the pulse line and the two numbers are together, so one look is enough.
- **Red only means help or alarm.** Blue is for everything else that can be pressed. The raised red Help button is the red button of the watch. It asks once more, and touches in the first 0.8 seconds after that do not count, for shaky hands.
- **Setup is needed once**, so it sits in the top corner and not in the bar. When something is missing, a yellow card on Now leads to the right step.
- **No finger on the sensor is normal**, so the page then says "Watching for falls" and not "Not measuring". Without the movement sensor it never says so.
- **The watch rests when nothing has moved for 5 minutes**, but it only darkens. The sensors and the home WiFi stay on, because a person who lies very still looks like a table. So the page says "Maybe nobody is wearing it" and never claims it. A deeper sleep would save more, but the WiFi would have to go off.
- The display says in words why no phone would ring. A crossed-out bell was not clear enough.

## Falls
The first rule (light, hard, turned) came from the owner's sketch. On recordings it missed half of the falls and would have asked an elderly person 45 times a day. The new rule: a hard bump, then rest in a new position. It counts against a fall if there were similar bumps just before (clapping, running) or if the arm goes on moving. First look after 2 seconds, second look after 7.

Tuned on one half of the people, tested on the other half:

| | Before | Now |
|---|---|---|
| WEDA-FALL, falls noticed | 64 % | 91 % |
| BITS-2, falls noticed | 47 % | 69 % |
| Question after the impact, median | 0.7 s / 4.5 s | 2.1 s |
| Elderly people doing daily things, recordings with a false question | 25 of 157 | 1 of 157 |
| Ordinary days of people over 75 (CDC NHANES), false questions a day | 45 | 1.6 (30 hours, so 0.3 to 4.7) |

All these falls are staged by younger people: there are no recordings of real falls of elderly people in them. The turning sensor added nothing, so it is switched off and saves about 3 mA.
"Got up" means that the steady rhythm of steps is back. Walking ended the question in only 5 of 14 recordings of elderly people, so the button stays the normal answer.

## Pulse and oxygen
Tuned on 11 people and tested on 11 others, sitting, with real finger signals (PhysioNet "Pulse Transit Time PPG"). Landing of the finger and LED steps are made up.

| Median (90 % within) | Before | Now |
|---|---|---|
| First number | 8.2 s (9.1) | 2.5 s (3.1) |
| Final pulse | 8.8 s (9.3) | 3.6 s (6.0) |
| Final oxygen | 8.9 s (12) | 3.6 s (6.6) |
| Final pulse wrong | 6.6 % | 1.1 % |

## Dropped, to keep it simple and light
A second group of contacts, weekly report, care notes, separate Live and Alerts pages, 5-minute history (now 10), and from the first website: Bluetooth buttons, recordings, breathing rate.

## Measured on the real watch
| | |
|---|---|
| Impact to message at the phone (made-up fall, real ntfy.sh) | 10.1 to 10.3 s |
| Tap "is going" to the watch / to the other phones | 2.2 s / 2.5 s |
| Longest gap between two looks at the sensors | 0.05 s, the sensors store more than that |
| Lowest free memory during an alert | 24 KB in the test version, which itself needs about 20 KB more than the normal one |
| Internet comes back in an alert, message at the phone | 5.7 s |
| Power cut in an alert, family told again | 7.4 s |

These ran over a test cable instead of WiFi, because the home WiFi password is not known here.

## Files
`config.h` pins and limits, `motion.h` falls, `ppg.h` and `light.h` pulse and oxygen, `guard.h` when to ask and tell, `courier.h` messages, `records.h` list and history, `core.h` joins them and answers the page, `screen.h` and `font.h` display, `net.h` WiFi, `drivers.h` sensors, `synth.h` made-up signals. Only `net.h`, `drivers.h` and the `.ino` need the chip; everything else is tested on a PC.
