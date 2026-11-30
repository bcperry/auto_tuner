# Guitar auto tuner

Two ways to tune: a local **on-screen microphone tuner**, and experimental
**Arduino motor-control firmware**. The browser UI does not control a motor
or change the firmware's standard-tuning targets.

## Run locally on this device

From this directory:

```sh
uv run python -m http.server 8000 --bind 127.0.0.1 --directory web
```

Open **http://localhost:8000** in your browser and click **Start microphone**.
You can also choose **Start local guitar tuner** from the Agents window's Run
button. Stop the server with Ctrl+C in its terminal. The local browser app uses
Python's standard-library development server, with no additional dependencies,
build step, remote fonts, analytics, or external services.

- Choose **Standard, Drop D, Drop C, Half step down, Whole step down, Open G,
  or DADGAD**.
- Pluck one open string. The large note shows what is heard; the highlighted
  string shows the closest target in the selected tuning.
- The live frequency view centers a bell-shaped curve and solid line on the
  heard note's frequency in Hz (green). A translucent blue curve and dashed line
  show the ideal target note and its frequency. The frequency axis automatically
  widens for distant locked targets. Both curves are illustrative, not measured
  spectra or statistical confidence estimates.
- **↑ Tighten** raises pitch; **↓ Loosen** lowers it. The needle centers and
  the status changes to **in tune** within +/-4 cents of the target.
  Arrows describe pitch direction, **not clockwise/counterclockwise peg rotation**.
- Click a string card to **lock its target** when changing tunings or starting
  far out of tune. Click **Auto-detect string** to resume nearest-target matching.
  For example, lock string 6 when lowering E2 to D2 or C2.
- Click **Stop microphone** to release microphone access. Audio is processed
  in the browser, never recorded or uploaded, and never played to your speakers.
  Close the page to release access too.

Use a current browser with Web Audio and microphone support. Permission errors
appear on screen. If using VS Code remotely/WSL, forward port 8000 in the Ports
panel and open `http://localhost:8000` in your **local browser** so the microphone
is the one attached to your device. Ordinary HTTP over a LAN IP is not a secure
context; use localhost or a properly configured HTTPS host instead.

Automatic string identification is a closest-frequency estimate, not physical
string recognition. Harmonics, chords, and nearby instruments can fool it; mute
unused strings and use manual locking if needed. Lower tunings may require
appropriate strings/setup for stable tension. The detector covers about
50-450 Hz; tuning tolerance is not a measured microphone accuracy guarantee.

Run local detector tests (requires Node.js 18+):

```sh
node --test web/test/*.test.mjs
```

The local UI is in [web/](web/). Browser tests use synthesized microphone data;
verify real microphone readings against a trusted tuner before relying on them.

## Arduino motorized prototype

Arduino-framework firmware for an **Arduino Nano ESP32**, an analog microphone,
and one removable stepper-driven tuning-key attachment. Select the string,
pluck it, and the motor makes short corrections. Mute the other five strings.
This version does **not** separate a six-string chord or automatically move the
attachment between tuning keys.

Two alternative display builds are included:

- **128x64 SSD1306 I2C OLED:** string number/name, target and measured frequency,
  signed cents, a centered tuning indicator, and status messages.
- **MAX7219 eight-digit seven-segment module:** string number, operating state,
  and signed cents; fault numbers are shown on the display.

This is a bench prototype, not a validated instrument-protection device.
Firmware tests cannot establish safe torque or safe rotation on your guitar.
Always supervise it; use a slipping coupling and an independent motor-power
disconnect. Do not mount an untested actuator on a valuable instrument.

## Parts

| Part | Selection / purpose |
| --- | --- |
| Arduino Nano ESP32 | 3.3 V logic, enough RAM for audio processing; not a classic ATmega Nano |
| MAX4466 analog microphone breakout | Adjustable gain, powered at 3.3 V; use its analog audio output, not a sound-threshold module's digital output |
| Four-wire bipolar stepper | Start with a small, low-torque, 200-full-step/revolution motor; choose torque and current for your mechanism, not the largest available NEMA motor |
| A4988 driver carrier | STEP/DIR interface and adjustable current limit; use 1/16 microstepping |
| Motor supply | Regulated 12 V with sufficient current for the chosen motor/driver; separate from USB |
| Mechanical coupling | Removable tuning-key socket, supported motor mount, and torque-limiting/slipping coupling; do not put the motor's weight on the tuning key |
| Three normally-open buttons | SELECT, ARM, STOP; connect to ground |
| Driver protection | At least 47 uF electrolytic across VMOT/GND, rated above supply voltage (25 V for 12 V), close to driver; appropriate supply fuse |
| Resistors / filtering | 10 kOhm ENABLE pull-up, STEP/DIR pull-downs, and microphone low-pass filter |
| One display option | SSD1306 128x64 at address 0x3C **or** a single MAX7219 eight-digit seven-segment module |
| MAX7219 option only | Regulated 5 V supply and 74AHCT125 level shifter for DIN, CLK, and LOAD; 100 nF IC decoupling |

A normal positional servo has limited travel; a continuous-rotation servo lacks
step-based displacement control. Neither is supported by this first firmware.
Changing actuator type requires a different driver and new motion validation.

## Wiring

Disconnect all power before wiring or connecting/disconnecting motor coils.
**Nano ESP32 pins are not 5 V tolerant.** Use the printed Arduino pin labels;
the firmware uses `D2`, `A0`, etc., not raw ESP32 GPIO numbers.

### Common connections

| Nano pin | Connection |
| --- | --- |
| 3V3 | MAX4466 VCC, A4988 VDD |
| GND | Microphone, driver logic/motor ground, display ground, supply negative |
| A0 | Microphone OUT through 1 kOhm; 82 nF from A0 to GND gives about 1.94 kHz low-pass filtering |
| D2 | SELECT button to GND |
| D3 | ARM button to GND |
| D4 | STOP button to GND |
| D5 | A4988 STEP, with 10 kOhm pull-down to GND |
| D6 | A4988 DIR, with 10 kOhm pull-down to GND |
| D7 | A4988 active-low ENABLE, with **external 10 kOhm pull-up to 3V3** |

- Connect A4988 RESET and SLEEP to 3V3; MS1, MS2, MS3 to 3V3 for 1/16 steps.
- Connect the two identified coil pairs to 1A/1B and 2A/2B.
- Connect the fused 12 V supply to VMOT and motor GND, with the local bulk capacitor.
- Set the driver current limit using the **actual carrier's sense resistance and
  manufacturer instructions**; clones differ. Start low, stay within motor and
  driver ratings, and verify temperature. Microstepping does not guarantee low torque.
- Power the Nano through USB for this prototype. Do not feed motor voltage into
  3V3, VBUS, or microphone/display wiring; do not power the motor from the Nano.
- Keep motor wiring away from the microphone and ADC wiring. Place the mic near
  the guitar, not the motor; provide local microphone supply decoupling.
- The STOP button is polled in software. It is **not** a safety-rated emergency
  stop and cannot act during a CPU hang. Add a separately rated motor-power
  disconnect; test it before attaching the mechanism.
- ENABLE is released between bursts. Use a mechanism that does not back-drive
  when the motor is unpowered.

### Option A: OLED

| Nano pin | SSD1306 |
| --- | --- |
| 3V3 | VCC (use a module that operates at 3.3 V) |
| GND | GND |
| A4 / SDA | SDA |
| A5 / SCL | SCL |

Use 3.3 V I2C pull-ups, not pull-ups to 5 V. Firmware checks address `0x3C`
at startup and locks the motor off if the OLED is absent or initialization fails.
It cannot guarantee detection of a display failure after startup.

Example screen layout (the firmware draws the meter):

```text
6 E2
Target 82.41 Hz
81.0Hz -30c
       *-------|-------
LISTENING
```

### Option B: eight-digit display

Use a **MAX7219 seven-segment** module, not a MAX7219 dot-matrix board or
a TM1637 four-digit module.

| Nano output | 74AHCT125 input -> output | MAX7219 |
| --- | --- | --- |
| D8 | Channel 1 | DIN |
| D9 | Channel 2 | CLK |
| D10 | Channel 3 | CS / LOAD |

Power both MAX7219 and 74AHCT125 at regulated **5 V**. Tie each used
74AHCT125 output-enable low; tie unused inputs to ground and disable their
outputs. Common all grounds. Use the actual buffer's datasheet for package pin
numbers. A **74HC125 is not an equivalent substitute** at 5 V: choose AHCT/HCT
with input thresholds compatible with 3.3 V.
Never connect a 5 V output back into the Nano.

MAX7219 requires a logic-high input of at least 3.5 V under its specified
conditions; directly driving it from 3.3 V is not guaranteed. Provide the
module's required decoupling (typically 100 nF plus 10 uF close to the IC).
Keep this supply isolated from the Nano's USB 5 V rail unless you have designed
a proper power-sharing circuit. MAX7219 has no display-presence feedback here:
verify the visible digits before arming.

Eight positions, left to right:

```text
6P - 030    string 6, parked/disarmed, 30 cents flat
6A   025    string 6, armed, 25 cents sharp (blank sign means positive)
60   000    string 6, tuning complete
6F E 003   string 6, fault 3: check string / rough tuning
```

`---` replaces cents when there is no reliable pitch.
State `P` includes uncalibrated/parked; USB serial gives full calibration,
microphone, and sampling diagnostics. Fault codes:

1. Session timeout (45 seconds).
2. No usable, in-range pitch for 8 seconds.
3. Pitch more than 150 cents from selected target.
4. Cumulative movement limit reached.
5. Error worsened by more than 3 cents on two consecutive corrections.

## Build, test, upload

Use PlatformIO Core or the PlatformIO VS Code extension. On Linux, native tests
need a C++ compiler (for example `g++`). Install [uv](https://docs.astral.sh/uv/)
to manage the Python-based build tools.

```sh
uv sync --locked
uv run pio test -e native
uv run pio run -e nano_oled -e nano_digits

# Upload ONE display build:
uv run pio run -e nano_oled -t upload
# or: uv run pio run -e nano_digits -t upload
uv run pio device monitor -b 115200
```

Use `uv add --dev <package>` to add development dependencies; commit both
`pyproject.toml` and `uv.lock` when dependencies change.

The project uses the Arduino framework but is laid out for PlatformIO, not as
a standalone Arduino IDE sketch. If upload fails, follow the Nano ESP32
bootloader/reset instructions and select the correct USB port. No network,
cloud service, or computer is involved in pitch processing. USB serial is
currently required to confirm direction after boot or changing strings.

## First use and calibration

1. **Leave the tuning-key socket detached.** Verify STOP, the power disconnect,
   direction, motor current, and low-speed motion on the bench.
2. Select a string using SELECT: `6 E2 -> 5 A2 -> 4 D3 -> 3 G3 -> 2 B3 -> 1 E4`.
   Standard tuning is E2 82.4069, A2 110, D3 146.8324, G3 195.9977,
   B3 246.9417, E4 329.6276 Hz (A4 = 440 Hz).
3. With the driver disarmed, pluck only that string and check the displayed
   frequency against a trusted tuner. Adjust mic gain to avoid clipping and
   get stable readings. Rough-tune manually to within 150 cents (1.5 semitones).
4. Fit the supported, torque-limited socket to the selected tuning key.
   Never assume winding direction is the same on every peg.
5. In USB serial, send `j` for **four microstep pulses** in the configured
   pitch-up direction. Repluck and verify the pitch actually rises.
   If it falls, send `r` to reverse direction and repeat verification.
   Repeated jogging is a manual action, not covered by the automatic travel
   budget; do not use it to wind a string blindly.
6. Only after verifying direction and movement size, send `c` to confirm.
   Confirmation is an operator assertion, not an automatic calibration test.
   No calibration is saved across reboot; SELECT and `j`/`r` invalidate it.
7. Press ARM and pluck the selected open string. Repluck when it decays.
   The sequence is **listen -> stable pitch -> short move -> motor off ->
   450 ms settling -> listen again**.
8. It stops automatically at three stable readings within +/-4 cents.
   STOP cancels immediately when polled; ARM toggles an active session off.
   USB `s` also stops, but is processed only between audio frames.
   After completion or a fault, press STOP before rearming.
9. Press STOP before removing the socket. Recalibrate whenever the attachment
   is moved, even if the selected string has not changed.

Direction is relative to the mounted mechanism. The same confirmation must
not be trusted after physically remounting it. Firmware cannot detect that.

## How it works / limits

- Captures 2048 12-bit samples at a scheduled 8 kHz, about 256 ms per frame,
  then applies YIN normalized difference pitch estimation over roughly
  65-380 Hz with parabolic interpolation.
- Rejects quiet audio, rail clipping, low-confidence pitch, and sample
  deadline overruns. An overrun is reported via serial, and its frame cannot
  command movement. This polling sampler must be validated on the physical
  board; if overruns recur, use timed ADC/DMA acquisition rather than loosening
  timing checks. Wi-Fi/Bluetooth are not started.
- Requires three valid readings with at most 8 cents spread before a decision.
  Silence or an unreliable frame clears the pending stability group.
- Adjusts 12, 4, or 1 **microstep pulses**, depending on pitch error, at at most
  about 400 pulses/second. No fixed pulses-to-cents relationship is assumed.
- Caps automatic travel at 240 pulses per arming and session duration at
  45 seconds. With 200 full steps/revolution and 1/16 microstepping, 240 pulses
  is 27 degrees **at the motor shaft**, before extra gearing. Changing motor,
  gearing, or microstepping changes physical travel and requires revalidation.
- Stops on no signal, timeout, excessive travel, gross target mismatch, or
  repeated worsening error. These are heuristics, **not tension/torque sensing**.
  Small consistent errors or missed motor steps may only hit the travel limit.
- Wrong-string protection cannot distinguish strings that happen to produce
  the same frequency/harmonic. Microphone pitch estimation can octave-lock,
  reject noisy attacks, or react to nearby instruments. Mute unused strings,
  avoid chords, and never rely on it as the only over-tension protection.
- SELECT and ARM are polled during audio acquisition and between frames, with
  30 ms debounce. Presses are latched until the frame ends, so a normal short
  press need not span frame boundaries. Pending selection/arming actions discard
  that frame before it can command motion; repeated presses of the same button
  within a frame coalesce into one action. Actions can have approximately
  one-frame latency. STOP is checked throughout sampling and between motor
  pulses. DSP/display operations are not interruptible, but run with the motor
  disabled.
- Target tolerance is an algorithm setting, not a measured real-world accuracy
  specification. Synthetic-audio tests are not acoustic or mechanical validation.

Core logic is in [TunerCore](lib/TunerCore/src/TunerCore.cpp); hardware integration
and display rendering are in [main.cpp](src/main.cpp). Native tests cover pitch,
harmonics, signal rejection, stability, correction direction, faults, travel
budgets, and timer rollover. Host integration tests exercise the firmware's
actual acquisition loop with simulated GPIO/time, including short SELECT/ARM
presses wholly inside a frame, contact bounce, and held buttons.

### Hardware acceptance checks (still required)

Before any unattended use (not supported by this prototype), verify both display
builds on their actual modules, measure the sample period with a scope/logic
analyzer, test all six strings against an independent tuner, and measure rotation
and torque for every burst size. Confirm STOP cancels a jog and an automatic
move, reset keeps ENABLE high, selecting a string disarms, unplugged/quiet/clipped
microphone cannot move the motor, faults latch, and reversed direction is caught.
Start with a sacrificial string and slipping coupling. No hardware validation
has been performed as part of this source-only project.

## Hardware references

- [Arduino Nano ESP32 manual and pin naming](https://docs.arduino.cc/tutorials/nano-esp32/cheat-sheet/)
- [PlatformIO Nano ESP32 board configuration](https://docs.platformio.org/en/latest/boards/espressif32/arduino_nano_esp32.html)
- [Pololu A4988 wiring, capacitor and current-limit guidance](https://www.pololu.com/product/1182)
- [MAX7219/MAX7221 electrical specifications](https://www.analog.com/media/en/technical-documentation/data-sheets/MAX7219-MAX7221.pdf)
