#include <Arduino.h>
#include <TunerCore.h>
#include <math.h>

#if TUNER_OLED
#include <Adafruit_SSD1306.h>
#include <Wire.h>
#endif

namespace {
constexpr int kSelect = D2, kArm = D3, kStop = D4;
constexpr int kStep = D5, kDir = D6, kEnable = D7;
constexpr int kData = D8, kClock = D9, kLoad = D10;
constexpr uint32_t kSettleMs = 450;

tuner::PitchDetector detector;
tuner::Controller controller;
uint16_t samples[tuner::kSampleCount];
tuner::Pitch latest{tuner::Signal::Quiet, 0, 0};
bool calibrated = false;
bool positiveDirHigh = true;
bool moving = false;
unsigned remaining = 0;
uint32_t nextStep = 0, settledAt = 0;
const char* notice = "CALIBRATE VIA USB";

#if TUNER_OLED
Adafruit_SSD1306 display(128, 64, &Wire, -1);
#else
void maxWrite(uint8_t address, uint8_t value) {
  digitalWrite(kLoad, LOW);
  shiftOut(kData, kClock, MSBFIRST, address);
  shiftOut(kData, kClock, MSBFIRST, value);
  digitalWrite(kLoad, HIGH);
}

uint8_t glyph(char ch) {
  // MAX7219 raw segment order: DP A B C D E F G.
  static const uint8_t digits[] = {0x7e, 0x30, 0x6d, 0x79, 0x33,
                                    0x5b, 0x5f, 0x70, 0x7f, 0x7b};
  if (ch >= '0' && ch <= '9') return digits[ch - '0'];
  switch (ch) {
    case '-': return 0x01;
    case 'A': return 0x77;
    case 'C': return 0x4e;
    case 'E': return 0x4f;
    case 'F': return 0x47;
    case 'L': return 0x0e;
    case 'P': return 0x67;
    case 'r': return 0x05;
    default: return 0;
  }
}
#endif

struct Button {
  explicit Button(int inputPin) : pin(inputPin) {}
  int pin;
  bool raw = true, stable = true;
  bool pending = false;
  uint32_t changed = 0;
  void poll(uint32_t now) {
    const bool value = digitalRead(pin);
    if (value != raw) { raw = value; changed = now; }
    if (value != stable && uint32_t(now - changed) >= 30) {
      stable = value;
      if (!stable) pending = true;
    }
  }
  bool takePress() {
    const bool pressed = pending;
    pending = false;
    return pressed;
  }
};
Button selectButton{kSelect}, armButton{kArm};

void pollButtons() {
  const uint32_t now = millis();
  selectButton.poll(now);
  armButton.poll(now);
}

void stopMotor() {
  digitalWrite(kStep, LOW);
  digitalWrite(kEnable, HIGH);
  moving = false;
  remaining = 0;
}

void stopAll() {
  stopMotor();
  controller.stop();
  armButton.takePress();
  notice = calibrated ? "STOPPED" : "CALIBRATE VIA USB";
}

void startMove(int direction, unsigned steps) {
  digitalWrite(kDir, (direction > 0) == positiveDirHigh ? HIGH : LOW);
  digitalWrite(kEnable, LOW);
  remaining = steps;
  moving = true;
  nextStep = micros() + 1000;
}

void serviceMotor() {
  if (!moving || int32_t(micros() - nextStep) < 0) return;
  digitalWrite(kStep, HIGH);
  delayMicroseconds(3);
  digitalWrite(kStep, LOW);
  nextStep = micros() + 2500;
  if (--remaining == 0) {
    stopMotor();
    settledAt = millis();
  }
}

const char* statusText() {
  if (controller.mode() == tuner::Mode::Fault) return tuner::faultText(controller.fault());
  if (moving) return "MOVING";
  if (controller.mode() == tuner::Mode::Tuned) return "IN TUNE";
  if (controller.mode() == tuner::Mode::Disarmed) return notice;
  switch (latest.signal) {
    case tuner::Signal::Quiet: return "PLUCK ONE STRING";
    case tuner::Signal::Clipped: return "MIC CLIPPING";
    case tuner::Signal::Unclear: return "UNCLEAR / REPLUCK";
    case tuner::Signal::Good: return "LISTENING";
  }
  return "LISTENING";
}

void render() {
  const auto& string = tuner::kStrings[controller.selected()];
  const bool good = latest.signal == tuner::Signal::Good;
  const float cents = good ? tuner::centsBetween(latest.frequency, string.frequency) : 0;
#if TUNER_OLED
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(0, 0);
  display.print(string.number); display.print(" "); display.print(string.name);
  display.setTextSize(1);
  display.setCursor(0, 19);
  display.print("Target "); display.print(string.frequency, 2); display.print(" Hz");
  display.setCursor(0, 30);
  if (good) {
    display.print(latest.frequency, 1); display.print("Hz ");
    if (cents >= 0) display.print("+");
    display.print(cents, 0); display.print("c");
  } else display.print("-- Hz");
  display.drawFastHLine(8, 48, 112, SSD1306_WHITE);
  display.drawFastVLine(64, 43, 11, SSD1306_WHITE);
  if (good) {
    const float bounded = fmaxf(-50, fminf(50, cents));
    display.fillCircle(64 + static_cast<int>(bounded), 48, 2, SSD1306_WHITE);
  }
  display.setCursor(0, 56);
  display.print(statusText());
  display.display();
#else
  // Left: string, mode, sign; right: rounded cents magnitude.
  char text[9] = "        ";
  text[0] = '0' + string.number;
  text[1] = controller.mode() == tuner::Mode::Fault ? 'F' :
            (controller.mode() == tuner::Mode::Tuned ? '0' :
             (controller.mode() == tuner::Mode::Armed ? 'A' : 'P'));
  if (good) {
    const unsigned magnitude = static_cast<unsigned>(fminf(999, roundf(fabsf(cents))));
    text[3] = cents < 0 ? '-' : ' ';
    text[5] = '0' + magnitude / 100;
    text[6] = '0' + (magnitude / 10) % 10;
    text[7] = '0' + magnitude % 10;
  } else {
    text[5] = text[6] = text[7] = '-';
  }
  if (controller.mode() == tuner::Mode::Fault) {
    text[3] = 'E';
    text[5] = text[6] = '0';
    text[7] = '0' + static_cast<unsigned>(controller.fault());
  }
  for (unsigned i = 0; i < 8; ++i) maxWrite(8 - i, glyph(text[i]));
#endif
  Serial.printf("String %u %s | %.2f Hz | %+.1f cents | %s\n",
                string.number, string.name, good ? latest.frequency : 0, cents, statusText());
}

bool capture() {
  uint32_t due = micros();
  for (size_t i = 0; i < tuner::kSampleCount; ++i) {
    while (int32_t(micros() - due) < 0) {
      if (digitalRead(kStop) == LOW) { stopAll(); return false; }
    }
    if (digitalRead(kStop) == LOW) { stopAll(); return false; }
    if (uint32_t(micros() - due) > 40) {
      notice = "SAMPLE OVERRUN";
      Serial.println("ERROR: sample timing overrun; frame rejected");
      latest = {tuner::Signal::Unclear, 0, 0};
      return false;
    }
    samples[i] = analogRead(A0);
    due += 1000000 / tuner::kSampleRate;
    pollButtons();
  }
  return true;
}

bool processButtonEvents() {
  bool handled = false;
  if (selectButton.takePress()) {
    handled = true;
    stopMotor();
    controller.select((controller.selected() + 1) % tuner::kStringCount);
    calibrated = false;
    latest = {tuner::Signal::Quiet, 0, 0};
    notice = "CALIBRATE VIA USB";
  }
  if (armButton.takePress()) {
    handled = true;
    if (digitalRead(kStop) == LOW) return handled;
    if (controller.mode() == tuner::Mode::Armed) stopAll();
    else if (!calibrated) {
      notice = "CALIBRATE VIA USB";
      Serial.println("ERROR: confirm pitch-up direction via j/r/c first");
    } else if (!controller.arm(millis())) {
      Serial.println("ERROR: press STOP to clear completed tuning or fault before arming");
    }
  }
  return handled;
}

void serialCommand() {
  if (!Serial.available()) return;
  const char command = Serial.read();
  if (command == '\n' || command == '\r') return;
  if (command == 's') { stopAll(); return; }
  if (digitalRead(kStop) == LOW || moving || controller.mode() != tuner::Mode::Disarmed) {
    Serial.println("ERROR: stop/disarm and release STOP before calibration");
    return;
  }
  if (command == 'r') {
    positiveDirHigh = !positiveDirHigh;
    calibrated = false;
    notice = "DIRECTION REVERSED";
    Serial.println("Direction reversed; repeat jog verification before c");
  } else if (command == 'j') {
    calibrated = false;
    notice = "VERIFY PITCH RISE";
    startMove(1, 4);
    Serial.println("Jog: 4 pitch-up pulses requested; verify actual pitch rises");
  } else if (command == 'c') {
    calibrated = true;
    notice = "READY - PRESS ARM";
    Serial.println("Direction confirmed for this attachment; ARM enabled");
  } else {
    Serial.println("Commands: j=jog, r=reverse, c=confirm, s=stop");
  }
}
}  // namespace

void setup() {
  // External pull-up on ENABLE keeps the driver off during reset/boot.
  digitalWrite(kEnable, HIGH);
  pinMode(kEnable, OUTPUT);
  pinMode(kStep, OUTPUT); pinMode(kDir, OUTPUT);
  digitalWrite(kStep, LOW);
  pinMode(kSelect, INPUT_PULLUP); pinMode(kArm, INPUT_PULLUP); pinMode(kStop, INPUT_PULLUP);
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(A0, ADC_11db);
#if TUNER_OLED
  Wire.begin();
  Wire.setTimeOut(20);
  Wire.beginTransmission(0x3c);
  const bool present = Wire.endTransmission() == 0;
  if (!present || !display.begin(SSD1306_SWITCHCAPVCC, 0x3c)) {
    while (true) {
      stopMotor();
      Serial.println("ERROR: OLED missing or initialization failed; motor locked off");
      delay(1000);
    }
  }
#else
  pinMode(kData, OUTPUT); pinMode(kClock, OUTPUT); pinMode(kLoad, OUTPUT);
  digitalWrite(kLoad, HIGH);
  maxWrite(0x0f, 0); maxWrite(0x09, 0); maxWrite(0x0b, 7);
  maxWrite(0x0a, 2); maxWrite(0x0c, 1);
#endif
  Serial.println("Auto tuner: mute other strings; j/r/c calibration required; s stops");
  render();
}

void loop() {
  const uint32_t now = millis();
  pollButtons();
  if (digitalRead(kStop) == LOW) stopAll();
  controller.tick(now);
  if (controller.mode() == tuner::Mode::Fault) stopMotor();
  if (processButtonEvents() && !moving) render();
  serialCommand();
  serviceMotor();
  if (moving || uint32_t(millis() - settledAt) < kSettleMs) return;
  if (digitalRead(kStop) == LOW) {
    delay(1);
    return;
  }
  const bool captured = capture();
  // Selection/arming changes invalidate the frame acquired before that action.
  if (processButtonEvents()) {
    if (!moving) render();
    return;
  }
  if (captured) {
    latest = detector.detect(samples);
    if (digitalRead(kStop) == LOW) stopAll();
    const auto adjustment = controller.accept(latest, millis());
    if (adjustment.steps) startMove(adjustment.direction, adjustment.steps);
  } else {
    controller.accept({tuner::Signal::Unclear, 0, 0}, millis());
  }
  // Display transfers occur only with the motor off, never during pulse generation.
  if (!moving) render();
}
