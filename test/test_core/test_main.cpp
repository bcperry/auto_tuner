#include <TunerCore.h>
#include <unity.h>

#include <math.h>
#include <stdint.h>
#include <initializer_list>

using namespace tuner;
static uint16_t samples[kSampleCount];
static PitchDetector detector;

static void synthesize(float hz, bool harmonics = false) {
  for (size_t i = 0; i < kSampleCount; ++i) {
    const float phase = 6.28318530718f * hz * i / kSampleRate;
    const float wave = harmonics ? 240 * sinf(phase) + 600 * sinf(2 * phase) +
                                     150 * sinf(3 * phase) : 900 * sinf(phase);
    samples[i] = static_cast<uint16_t>(2048 + wave);
  }
}

static Pitch atCents(float cents, unsigned string = 0) {
  return {Signal::Good, kStrings[string].frequency * powf(2, cents / 1200), 0.99f};
}

static Adjustment stable(Controller& c, float cents, uint32_t now) {
  c.accept(atCents(cents, c.selected()), now);
  c.accept(atCents(cents, c.selected()), now + 1);
  return c.accept(atCents(cents, c.selected()), now + 2);
}

void test_pitch_all_strings_and_detuning() {
  for (const auto& string : kStrings) {
    for (float cents : {-80.0f, 0.0f, 80.0f}) {
      const float hz = string.frequency * powf(2, cents / 1200);
      synthesize(hz);
      const auto p = detector.detect(samples);
      TEST_ASSERT_EQUAL_INT(static_cast<int>(Signal::Good), static_cast<int>(p.signal));
      TEST_ASSERT_LESS_THAN_FLOAT(2, fabsf(centsBetween(p.frequency, hz)));
    }
  }
}

void test_harmonic_rich_signal() {
  for (const auto& string : kStrings) {
    synthesize(string.frequency, true);
    const auto p = detector.detect(samples);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Signal::Good), static_cast<int>(p.signal));
    TEST_ASSERT_LESS_THAN_FLOAT(2, fabsf(centsBetween(p.frequency, string.frequency)));
  }
}

void test_reject_silence_clipping_and_noise() {
  for (auto& sample : samples) sample = 1800;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Signal::Quiet), static_cast<int>(detector.detect(samples).signal));
  for (auto& sample : samples) sample = 4095;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Signal::Clipped), static_cast<int>(detector.detect(samples).signal));
  uint32_t random = 17;
  for (auto& sample : samples) {
    random = random * 1664525u + 1013904223u;
    sample = 1400 + ((random >> 16) % 1200);
  }
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Signal::Unclear), static_cast<int>(detector.detect(samples).signal));
}

void test_disarmed_stable_direction_and_tuned() {
  Controller c;
  TEST_ASSERT_EQUAL_UINT(0, stable(c, -50, 0).steps);
  TEST_ASSERT_TRUE(c.arm(10));
  TEST_ASSERT_EQUAL_UINT(0, c.accept(atCents(-50), 11).steps);
  TEST_ASSERT_EQUAL_UINT(0, c.accept(atCents(-50), 12).steps);
  auto adjustment = c.accept(atCents(-50), 13);
  TEST_ASSERT_EQUAL_INT(1, adjustment.direction);
  TEST_ASSERT_EQUAL_UINT(12, adjustment.steps);
  adjustment = stable(c, 12, 1000);
  TEST_ASSERT_EQUAL_INT(-1, adjustment.direction);
  TEST_ASSERT_EQUAL_UINT(1, adjustment.steps);
  TEST_ASSERT_EQUAL_UINT(0, stable(c, 3, 2000).steps);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Mode::Tuned), static_cast<int>(c.mode()));
}

void test_bad_and_unstable_readings_do_not_move() {
  Controller c;
  c.arm(0);
  c.accept(atCents(-50), 1);
  c.accept({Signal::Quiet, 0, 0}, 2);
  TEST_ASSERT_EQUAL_UINT(0, c.accept(atCents(-50), 3).steps);
  TEST_ASSERT_EQUAL_UINT(0, c.accept(atCents(-50), 4).steps);
  c.accept(atCents(-20), 5);
  TEST_ASSERT_EQUAL_UINT(0, stable(c, NAN, 10).steps);
  TEST_ASSERT_EQUAL_UINT(0, c.accept({Signal::Good, INFINITY, 1}, 20).steps);
  TEST_ASSERT_EQUAL_UINT(0, c.accept({Signal::Good, 80, 0.5f}, 21).steps);
  TEST_ASSERT_EQUAL_UINT(0, c.travel());
}

void test_wrong_string_and_fault_latch() {
  Controller c;
  c.arm(0);
  TEST_ASSERT_EQUAL_UINT(0, c.accept(atCents(151), 1).steps);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Fault::WrongString), static_cast<int>(c.fault()));
  TEST_ASSERT_FALSE(c.arm(2));
  c.stop();
  TEST_ASSERT_TRUE(c.arm(3));
}

void test_wrong_direction_and_travel_limits() {
  Controller c;
  c.arm(0);
  stable(c, -40, 10);
  stable(c, -50, 1000);
  TEST_ASSERT_EQUAL_UINT(0, stable(c, -60, 2000).steps);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Fault::NotImproving), static_cast<int>(c.fault()));
  c.stop();
  c.arm(0);
  for (unsigned i = 0; i < 20; ++i) TEST_ASSERT_EQUAL_UINT(12, stable(c, -60, 100 + i * 1000).steps);
  TEST_ASSERT_EQUAL_UINT(0, stable(c, -60, 21000).steps);
  TEST_ASSERT_EQUAL_UINT(240, c.travel());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Fault::TravelLimit), static_cast<int>(c.fault()));
}

void test_timeouts_wraparound_and_selection() {
  Controller c;
  c.arm(UINT32_MAX - 1000);
  c.tick(7000);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Fault::NoSignal), static_cast<int>(c.fault()));
  c.stop();
  c.arm(0);
  for (uint32_t t = 5000; t < 45000; t += 5000) c.accept(atCents(-20), t);
  c.tick(45000);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Fault::Timeout), static_cast<int>(c.fault()));
  c.select(5);
  TEST_ASSERT_EQUAL_UINT(5, c.selected());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Mode::Disarmed), static_cast<int>(c.mode()));
  TEST_ASSERT_TRUE(c.arm(45001));
  TEST_ASSERT_EQUAL_INT(1, stable(c, -20, 45002).direction);
}

void setUp() {}
void tearDown() {}
int main() {
  UNITY_BEGIN();
  RUN_TEST(test_pitch_all_strings_and_detuning);
  RUN_TEST(test_harmonic_rich_signal);
  RUN_TEST(test_reject_silence_clipping_and_noise);
  RUN_TEST(test_disarmed_stable_direction_and_tuned);
  RUN_TEST(test_bad_and_unstable_readings_do_not_move);
  RUN_TEST(test_wrong_string_and_fault_latch);
  RUN_TEST(test_wrong_direction_and_travel_limits);
  RUN_TEST(test_timeouts_wraparound_and_selection);
  return UNITY_END();
}
