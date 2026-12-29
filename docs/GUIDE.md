# PurePulse: the simple guide

1. [What it does](#1-what-it-does)
2. [How it works](#2-how-it-works)
3. [Set it up](#3-set-it-up)

<img src="images/watch.png" alt="The watch, with a red button and a small display" width="420">

## 1. What it does

PurePulse is a watch for an elderly person. **If they fall, it rings the phones of the family.**

- **It notices a fall** and asks "Are you OK?"
- **It calls for help.** Hold the red button for 2 seconds and every phone rings.
- **It measures pulse and oxygen** when a finger is on the sensor.
- **It shows the time.**

> **Good to know:** this is a student prototype, not a medical device. It can miss a fall, most often a slow slide from a chair or bed. Never let it be the only way to get help.

## 2. How it works

![The watch asks, the family's phones ring, the watch shows who is coming](images/after-a-fall.png)

1. **Bump.** The watch feels a hard hit, and then an arm that lies still.
2. **Question.** After about 2 seconds it vibrates and asks "Are you OK?"
3. **All fine?** Press the red button once. Nobody is called.
4. **No answer?** 10 seconds after the fall, every family phone rings.
5. **Someone taps "Sara is going".** The others see that Sara is going, and so does the person with the watch.

If nobody answers, the phones ring again and again.

**How does the message get to the phones?** Watch → home WiFi → internet → a free app called **ntfy** on each phone. So the family can be anywhere, but **the watch must be on a WiFi with internet**. Outside the home it can't call anyone.

## 3. Set it up

It takes about 10 minutes. You need the watch, your phone, and the password of the home WiFi.

![The three steps on the page](images/setup.png)

### Part A: the watch (once)

1. **Switch the watch on.** It shows a square code. If it shows the time instead, press the red button twice. If the display is dark, press once to wake it.
2. **Scan the code** with your phone's camera and join the WiFi of the watch. The page opens by itself. If it doesn't, open `http://192.168.4.1` in your browser.
3. **Names.** Type who wears the watch and who should be called. Press **Save**.
4. **Home WiFi.** Tap your WiFi, type its password and press **Connect**. It must be a 2.4 GHz WiFi.
5. **Put your phone back on the home WiFi.** The page is now at `http://purepulse.local`. If that doesn't open, use the address that the page showed you.

### Part B: every family phone

Do this on **each** phone. In step 3 of the page, **Send these steps by WhatsApp** sends them to the others.

1. **Install the free app ntfy** from the App Store or Google Play. You don't need an account.
2. **Allow notifications** if the app asks.
3. **Tap +** in ntfy and type the secret address that the page shows. It looks like `pp-xxxx-xxxx-xxxx`.
4. **Make it loud**, see below.

#### Make it loud

Without this, a muted phone may stay silent.

| Phone | Switch on |
|---|---|
| **iPhone** | In ntfy's settings: **Critical alerts for max priority** |
| **Android** | In ntfy's settings: **Keep alerting for highest priority**. Then in the menu of the new address: **Instant delivery** |

#### If an iPhone rings late

An iPhone can get a message minutes late, or not at all, while an Android phone rings at once. The watch sent it in time. ntfy has to pass messages for iPhones through Google and Apple, and [some are lost there](https://github.com/binwiederhier/ntfy/issues/2249) at certain times of every hour. The makers of ntfy are working on it.

- **Keep the ntfy app up to date**, so you get the fix when it comes.
- **Wait a few minutes between tests.** After many messages in a short time, ntfy holds back the next ones.
- **Add an Android phone to the family list** if you can, with Instant delivery switched on.

The watch helps too: if nobody answers, it rings again after 20 and 40 seconds, then every minute, and later less often.

### Part C: test it

1. On the page, press **Ring all phones now**.
2. Everyone **taps their own name** in the message.
3. The page shows a **tick** next to each name. No tick? That phone is not ready: do Part B again.

**Done!** Test it again about once a month.

## Every day

| I want to | Do this |
|---|---|
| Say "I'm OK" | Press the red button once |
| Call for help | Hold the red button for 2 seconds |
| See pulse and oxygen | Put a finger on the sensor and hold still for about 5 seconds |
| See how Mum is | Open the page on the home WiFi |
| Charge it | Every night, not on the wrist |

![The page: how Mum is now, the history, and the Help button](images/page.png)

## When nobody wears it

If the watch lies still for 5 minutes, it goes to sleep: the display and the red light switch off. **Pick it up, put it on, or press the button, and it wakes up.**

While it sleeps, it still notices falls, and holding the red button still calls for help. It can only feel movement, so it may also go dark on someone who sits or sleeps very still. That is fine.

## What the display says

| Words | Meaning |
|---|---|
| **No WiFi** | The watch is not on the home WiFi. No phone would ring. |
| **No internet** | The WiFi works but has no internet. No phone would ring. |
| **No phones** | Nobody has tapped their name in a test yet. Do Part C. |
| A small bell | All is ready |
| Nothing, it is dark | The watch is asleep. Move it or press the button. |
| **Nobody reached** | The message did not get out. Call out for help. |

## Two rules

- **Keep the secret address in the family.** Anyone who has it can read the messages.
- **Before you use the battery**, the charger needs a different small resistor, or the battery can overheat. See [BUILD.md](BUILD.md#before-you-connect-the-battery).
