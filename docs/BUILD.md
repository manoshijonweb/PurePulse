# Build it and change it

The technical part: battery, wires, upload, tests, problems. The simple guide is [GUIDE.md](GUIDE.md).

## Before you connect the battery

**1. Change the charging resistor on the TP4056 board.** A 551240 cell holds only about 250 mAh. Most TP4056 boards charge at 1000 mA, about four times too fast: the cell can overheat, swell or catch fire. The current is set by one small resistor, called RPROG (usually marked `122`, 1.2 kΩ):

| RPROG | Charging current | |
|---|---|---|
| 1.2 kΩ (as sold) | 1000 mA | **Too much for this cell** |
| **10 kΩ** | about 130 mA | Use this |

Replace it, or ask someone who solders small parts. Until then, power the watch from USB only.

**2. Never connect USB and the battery to the watch together.** The SuperMini's 5V pin is joined to its USB socket, so USB would push 5 V back towards the battery. Switch the battery off before you plug in the SuperMini's USB cable.

**3. Use a TP4056 board with OUT+ and OUT- terminals** (it has a protection chip). Do not wear the watch while it charges, and do not leave it charging alone. Check the + and - of the battery plug: there is no standard.

## Wiring

The three modules share the same two signal wires.

| Part | Pin | Goes to |
|---|---|---|
| MAX30102, MPU6050, OLED | VIN / VCC | 3.3V |
| | GND | GND |
| | SDA | **GPIO 6** |
| | SCL | **GPIO 7** |
| Battery | + and - | TP4056 B+ and B- |
| TP4056 | OUT+ | a switch, then the SuperMini's **5V** pin |
| | OUT- | GND |

**Vibration motor.** A pin cannot power a motor. It needs a transistor (2N2222 or S8050), a 1 kΩ resistor and a diode (1N4148):

| From | To |
|---|---|
| Motor, one wire | 3.3V |
| Motor, other wire | transistor **collector** |
| Transistor **emitter** | GND |
| **GPIO 3** | 1 kΩ resistor, then transistor **base** |
| Diode, end with the stripe | 3.3V |
| Diode, other end | transistor **collector** |

The order of the transistor's legs differs between types, so check its datasheet.

**Red button and LED:**

| Part | Pin | Goes to |
|---|---|---|
| Red button | one leg | **GPIO 4** |
| | other leg | GND |
| LED | long leg | 220 Ω resistor, then **GPIO 8** |
| | short leg | GND |
| Active buzzer (optional, not in the drawing) | + | **GPIO 10** |
| | - | GND |

The SuperMini's own **BOOT** button does the same as the red button.

**Battery level** (optional): two 100 kΩ resistors in a row from the switched battery + to GND, their middle to GPIO 0. Then set `PIN_BATTERY` to `0` in `config.h`. Without them the app shows no battery level.

The display stands upright, with its pins toward the hand, as in [the drawing](images/watch-drawing.png). If the text is upside down, set `SCREEN_TURN` to `1` in `config.h`.

## Upload the program

1. In the Arduino IDE, install the **esp32** boards by Espressif (built with 3.3.11) and the library **ArduinoJson** (7.4.3).
2. Open `PurePulse_C3/PurePulse_C3.ino`.
3. In Tools, choose board **ESP32C3 Dev Module**, USB CDC On Boot **Enabled**, Partition Scheme **Huge APP (3MB No OTA/1MB SPIFFS)**.
4. Choose the port and press Upload. If no port appears, hold BOOT while plugging in the cable.

## Upload over the WiFi

After the first time the cable is not needed any more. The watch and the computer must be on the same WiFi. The computer needs Python and [Git for Windows](https://git-scm.com) (for `openssl`).

1. Once: run `py tools/push.py`. It makes your key. Then upload once with the cable, as above, so that the watch knows the key.
2. From then on: run `py tools/push.py` after every change. It builds the program, sends it and says if it works.

- **Only you can do this.** The watch takes only programs signed with your key, `.purepulse/update-key.pem` in your user folder. Keep it secret and keep a copy. Without it you need the cable again.
- **A bad program does not stay.** The watch keeps the old one as a spare. It goes back to it if the new one crashes, or does not reach the internet within 3 minutes. It cannot notice other mistakes, so run the tests first.
- **Help comes first.** The watch refuses a new program while an alert is open, and stops the upload if someone falls.
- It takes about 40 seconds after building. For about 5 seconds of that the watch restarts and notices no falls.
- The program may be up to 1536 KB. It now has about 1475 KB.

If `purepulse.local` is not found, use the address on the display (press the button twice): in PowerShell `$env:PUREPULSE = "192.168.1.23"`, then run the tool again.

## The display

| Press the button | You see |
|---|---|
| | The time, or pulse and oxygen while a finger is on the sensor (with the time above them) |
| once | The other of the two |
| twice | WiFi, how many phones ring, and the address of the page. Before the home WiFi is set up: the code to scan |

The watch gets the time from the internet, or from a phone that opens the page. After the battery was empty or unplugged it needs one of the two again. Until then it shows the code to scan. With a cable, `py tools/set_time.py COM11` works too.

**No WiFi**, **No internet** or **No phones** at the top means: **no phone would ring now.** A bell means all is ready. Pale numbers are a first estimate. The display gets darker after 30 seconds, and very dark at night.

**Resting.** After 5 minutes without any movement (`REST_SECONDS` in `config.h`) the display, the red LED of the finger sensor and the watch's own WiFi go off. Movement (`WAKE_G`), a finger on the sensor or the button wakes it. The first press only wakes it, holding it still calls for help. It does not rest during an alert, in the demo, for 10 minutes after Setup was used, or without a working movement sensor. It stays on the home WiFi, so falls, the button and the "watch is silent" message work as before.

The first number comes about 3 seconds after the finger is on the sensor, the final one after about 4 to 6 seconds. Hold still and press lightly.

## Test it

- **Without a watch or a fall:** press **Start the demo** in Setup. No phone is rung in the demo.
- **The falls:** strap the watch around a cushion or a filled bag, about as heavy as an arm, and let it tip over from the height of a table onto something soft. Never let a person fall for a test.
- Every hard knock is written in the Serial Monitor and on the page, with the reason why it counted as a fall or not.

**How it decides:** the arm hits something hard and then rests in a new position. The watch looks 2 seconds and again 7 seconds after the bump. Each knock is written like this:

`Knock 2.4 g (a fall from 2.1 g)  drop:0 still:1 angle:90  -> possible fall`

If it misses falls, make `NEED_G` in `config.h` smaller. If it asks too often, make it larger. After every question that was answered with the button it becomes a little less sensitive for some hours.

The home WiFi password is stored unencrypted on the watch.

## If something is wrong

| You see | Try this |
|---|---|
| **No WiFi**, **No internet** or **No phones** on the display | Open the page: it says what is missing. **No phones** means nobody has tapped their name in a test yet. |
| **Can't call** on the display | The 250 free ntfy messages of the day for your internet connection are used up, usually by many tests. **No phone can ring** until the time shown on the page. |
| "Nobody reached" in an alert | There is no internet. The watch keeps trying. |
| The phone shows a message but makes no sound | See "Make it loud" in the [guide](GUIDE.md#make-it-loud). |
| Sensor not found | Check its four wires. Some GY-MAX30102 boards hold SDA and SCL at 1.8 V, which stops every part on the wires. Search for "GY-MAX30102 pull-up fix". |
| Oxygen always far too low with a clear signal | Set `SWAP_RED_IR` to `true` in `config.h`. |
| The watch's own WiFi is gone | It switches off 2 minutes after the watch joined the home WiFi, to save the battery. It comes back when the home WiFi is lost. It is also off while the watch rests: pick the watch up. |
| Uploading fails with an LED on GPIO 8 | Unplug the LED while uploading. The chip reads that pin when it starts. |
| It restarts when it vibrates | The battery is low, or the motor has no transistor. |

## Change it

| Folder | What it is |
|---|---|
| `PurePulse_C3/` | The program of the watch. Pins and limits are in `config.h`. |
| `web/` | The page. After a change, run `node tools/build_page.js` and upload again. |
| `tests/` | Tests that run on a PC in about a minute: `sh tests/run.sh` |
| [design.md](design.md) | What was decided and why |

`node tests/sim.js` runs the whole watch on your PC with made-up sensors, at http://localhost:8080.

## Limits

- It missed 9 of 100 staged falls in one test and 31 of 100 in another, tried on recordings of people it was not tuned on. Slow slides from a chair or out of bed are missed most often. **Then the red button must help: practise holding it for 2 seconds.**
- Expect one or two false questions on an ordinary day. One press ends them.
- It cannot call for help without internet. Outside the home WiFi it only vibrates and shows the question.
- Pulse and oxygen were tested with recorded signals of real people, not yet with this sensor on a real finger. Oxygen may read about 2 % too high: compare it once with a clip from a pharmacy.
- The watch has no skin sensor. It rests when nothing moves, so it cannot tell a table from a person who lies very still.
- The battery life is not measured, and neither is what resting saves. Expect several hours, not days (250 mAh), so charge it every night.
- The Arabic, Hindi, Tagalog and Malayalam texts are drafts. Ask a native speaker to check them.
