# PurePulse

**A watch that rings the family's phones when an elderly person falls.**

<img src="docs/images/watch.png" alt="The watch, with a red button and a small display" width="380">

It notices a fall, asks "Are you OK?", and if nobody presses the button within 10 seconds, every family phone rings. One tap on "Sara is going" tells everyone who is on the way. It also measures pulse and oxygen, and shows the time.

![The watch asks, the family's phones ring, the watch shows who is coming](docs/images/after-a-fall.png)

> **Not a medical device.** This is a student prototype. It misses some falls and needs WiFi with internet. Never let it be the only way to get help.

## Start here

| I want to | Read |
|---|---|
| Understand it and set it up | **[The simple guide](docs/GUIDE.md)** |
| Build it, wire it, upload the program | [Build it](docs/BUILD.md) |
| Know why it works this way | [Design](docs/design.md) |
| See how the page talks to the watch | [API](docs/api.md) |

## Parts

ESP32-C3 SuperMini, MPU6050 (movement), MAX30102 (pulse and oxygen), 0.96 inch OLED display, vibration motor, red button, LED, TP4056 charger and a 551240 LiPo battery.

**Before you connect the battery, read [this warning](docs/BUILD.md#before-you-connect-the-battery).** The charger as sold is too strong for this battery.

## Upload the program

1. In the Arduino IDE, install the **esp32** boards by Espressif (3.3.11) and the library **ArduinoJson** (7.4.3).
2. Open `PurePulse_C3/PurePulse_C3.ino`.
3. In Tools, choose **ESP32C3 Dev Module**, USB CDC On Boot **Enabled**, Partition Scheme **Huge APP (3MB No OTA/1MB SPIFFS)**.
4. Choose the port and press **Upload**.

## Folders

| Folder | What it is |
|---|---|
| `PurePulse_C3/` | The program of the watch. Pins and limits are in `config.h` |
| `web/` | The page that the watch shows on a phone |
| `docs/` | The guides |
| `tests/` | Tests for a PC: `sh tests/run.sh` |
| `tools/` | Small helpers, for example to pack the page |

The page talks only to the watch. Alerts go through the free service [ntfy.sh](https://ntfy.sh), and through Telegram if you switch it on.
