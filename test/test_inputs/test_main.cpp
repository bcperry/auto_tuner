#include <unity.h>

#define TUNER_OLED 0
#include "../../src/main.cpp"

FakeSerial Serial;
static uint32_t clockUs;
static int pressedPin;
static uint32_t pressStart, pressEnd;
static unsigned capturedSamples, stepPulses;

uint32_t micros() { return clockUs++; }
uint32_t millis() { return clockUs / 1000; }
int digitalRead(int pin) {
  return pin == pressedPin && millis() >= pressStart && millis() < pressEnd ? LOW : HIGH;
}
void digitalWrite(int pin, int value) {
  if (pin == kStep && value == HIGH) ++stepPulses;
}
void pinMode(int, int) {}
void delay(unsigned long ms) { clockUs += ms * 1000; }
void delayMicroseconds(unsigned int us) { clockUs += us; }
uint16_t analogRead(int) {
  ++capturedSamples;
  clockUs += 20;
  const float phase = 6.28318530718f * 80 * capturedSamples / tuner::kSampleRate;
  return static_cast<uint16_t>(2048 + 900 * sinf(phase));
}
void analogReadResolution(int) {}
void analogSetPinAttenuation(int, int) {}
void shiftOut(int, int, int, uint8_t) {}

void setUp() {
  clockUs = 0;
  pressedPin = -1;
  pressStart = 50;
  pressEnd = 130;
  capturedSamples = stepPulses = 0;
  selectButton = Button{kSelect};
  armButton = Button{kArm};
  controller = tuner::Controller{};
  calibrated = true;
  moving = false;
  remaining = 0;
  settledAt = 0;
  latest = {tuner::Signal::Quiet, 0, 0};
}
void tearDown() {}

void test_short_select_press_inside_frame_is_processed_once() {
  pressedPin = kSelect;
  TEST_ASSERT_TRUE(capture());
  TEST_ASSERT_EQUAL_UINT(tuner::kSampleCount, capturedSamples);
  TEST_ASSERT_EQUAL_UINT(0, controller.selected());
  TEST_ASSERT_TRUE(processButtonEvents());
  TEST_ASSERT_EQUAL_UINT(1, controller.selected());
  TEST_ASSERT_FALSE(calibrated);
  TEST_ASSERT_FALSE(processButtonEvents());
  TEST_ASSERT_EQUAL_UINT(0, stepPulses);
}

void test_short_arm_press_inside_frame_cancels_before_adjustment() {
  pressedPin = kArm;
  TEST_ASSERT_TRUE(controller.arm(0));
  const tuner::Pitch flat{tuner::Signal::Good, 80, 0.99f};
  controller.accept(flat, 1);
  controller.accept(flat, 2);
  clockUs = 450000;
  pressStart = 500;
  pressEnd = 580;
  loop();
  TEST_ASSERT_EQUAL_UINT(tuner::kSampleCount, capturedSamples);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(tuner::Mode::Disarmed), static_cast<int>(controller.mode()));
  TEST_ASSERT_FALSE(moving);
  TEST_ASSERT_EQUAL_UINT(0, stepPulses);
  TEST_ASSERT_FALSE(processButtonEvents());
}

void test_bounce_is_ignored_and_hold_does_not_repeat() {
  pressedPin = kSelect;
  pressEnd = 60;
  TEST_ASSERT_TRUE(capture());
  TEST_ASSERT_FALSE(processButtonEvents());
  pressStart = 300;
  pressEnd = 1000;
  TEST_ASSERT_TRUE(capture());
  TEST_ASSERT_TRUE(processButtonEvents());
  TEST_ASSERT_TRUE(capture());
  TEST_ASSERT_FALSE(processButtonEvents());
  TEST_ASSERT_EQUAL_UINT(1, controller.selected());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_short_select_press_inside_frame_is_processed_once);
  RUN_TEST(test_short_arm_press_inside_frame_cancels_before_adjustment);
  RUN_TEST(test_bounce_is_ignored_and_hold_does_not_repeat);
  return UNITY_END();
}
