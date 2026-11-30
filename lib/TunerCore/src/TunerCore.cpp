#include "TunerCore.h"

#include <math.h>

namespace tuner {

const GuitarString kStrings[kStringCount] = {
    {"E2", 6, 82.4069f}, {"A2", 5, 110.0f}, {"D3", 4, 146.8324f},
    {"G3", 3, 195.9977f}, {"B3", 2, 246.9417f}, {"E4", 1, 329.6276f}};

Pitch PitchDetector::detect(const uint16_t* samples) {
  float mean = 0;
  unsigned clipped = 0;
  for (size_t i = 0; i < kSampleCount; ++i) {
    mean += samples[i];
    if (samples[i] < 16 || samples[i] > 4079) ++clipped;
  }
  if (clipped > kSampleCount / 100) return {Signal::Clipped, 0, 0};
  mean /= kSampleCount;
  float energy = 0;
  for (size_t i = 0; i < kSampleCount; ++i) {
    const float centered = samples[i] - mean;
    energy += centered * centered;
  }
  if (sqrtf(energy / kSampleCount) < 25) return {Signal::Quiet, 0, 0};

  // YIN cumulative mean normalized difference, using an equal window per lag.
  float sum = 0;
  difference_[0] = 1;
  for (size_t lag = 1; lag <= kMaxLag; ++lag) {
    float difference = 0;
    for (size_t i = 0; i < kSampleCount - kMaxLag; ++i) {
      const float delta = static_cast<float>(samples[i]) - samples[i + lag];
      difference += delta * delta;
    }
    sum += difference;
    difference_[lag] = sum > 0 ? difference * lag / sum : 1;
  }
  for (size_t lag = 20; lag < kMaxLag; ++lag) {
    if (difference_[lag] >= 0.15f) continue;
    while (lag + 1 < kMaxLag && difference_[lag + 1] < difference_[lag]) ++lag;
    if (lag == kMaxLag - 1 && difference_[lag + 1] < difference_[lag]) break;
    const float left = difference_[lag - 1];
    const float mid = difference_[lag];
    const float right = difference_[lag + 1];
    const float curvature = left - 2 * mid + right;
    const float offset = fabsf(curvature) > 1e-8f ? (left - right) / (2 * curvature) : 0;
    const float frequency = kSampleRate / (lag + offset);
    if (frequency < 65 || frequency > 380) break;
    return {Signal::Good, frequency, 1 - mid};
  }
  return {Signal::Unclear, 0, 0};
}

float centsBetween(float frequency, float target) {
  return 1200 * log2f(frequency / target);
}

void Controller::select(unsigned index) {
  if (index >= kStringCount) return;
  stop();
  selected_ = index;
}

bool Controller::arm(uint32_t now) {
  if (mode_ != Mode::Disarmed) return false;
  mode_ = Mode::Armed;
  started_ = lastSignal_ = now;
  travel_ = count_ = worsening_ = 0;
  awaitingProgress_ = false;
  return true;
}

void Controller::stop() {
  mode_ = Mode::Disarmed;
  fault_ = Fault::None;
  count_ = 0;
}

void Controller::fail(Fault reason) {
  mode_ = Mode::Fault;
  fault_ = reason;
  count_ = 0;
}

void Controller::tick(uint32_t now) {
  if (mode_ != Mode::Armed) return;
  if (uint32_t(now - started_) >= 45000) fail(Fault::Timeout);
  else if (uint32_t(now - lastSignal_) >= 8000) fail(Fault::NoSignal);
}

Adjustment Controller::accept(const Pitch& pitch, uint32_t now) {
  tick(now);
  if (mode_ != Mode::Armed) return {0, 0};
  if (pitch.signal != Signal::Good || !isfinite(pitch.frequency) ||
      pitch.frequency <= 0 || !isfinite(pitch.confidence) || pitch.confidence < 0.85f) {
    count_ = 0;
    return {0, 0};
  }
  const float cents = centsBetween(pitch.frequency, kStrings[selected_].frequency);
  if (fabsf(cents) > 150) {
    fail(Fault::WrongString);
    return {0, 0};
  }
  lastSignal_ = now;
  readings_[count_++] = cents;
  if (count_ < 3) return {0, 0};
  count_ = 0;
  float low = readings_[0], high = low, total = low;
  for (unsigned i = 1; i < 3; ++i) {
    if (readings_[i] < low) low = readings_[i];
    if (readings_[i] > high) high = readings_[i];
    total += readings_[i];
  }
  if (high - low > 8) return {0, 0};
  const float median = total - low - high;
  const float error = fabsf(median);
  if (error <= 4) {
    mode_ = Mode::Tuned;
    return {0, 0};
  }
  if (awaitingProgress_) {
    worsening_ = error > previousError_ + 3 ? worsening_ + 1 : 0;
    if (worsening_ >= 2) {
      fail(Fault::NotImproving);
      return {0, 0};
    }
  }
  const unsigned steps = error > 40 ? 12 : (error > 15 ? 4 : 1);
  if (travel_ + steps > 240) {
    fail(Fault::TravelLimit);
    return {0, 0};
  }
  travel_ += steps;
  previousError_ = error;
  awaitingProgress_ = true;
  return {median < 0 ? 1 : -1, steps};
}

const char* faultText(Fault fault) {
  switch (fault) {
    case Fault::None: return "NONE";
    case Fault::Timeout: return "TIMEOUT";
    case Fault::NoSignal: return "NO SIGNAL";
    case Fault::WrongString: return "CHECK STRING";
    case Fault::TravelLimit: return "TRAVEL LIMIT";
    case Fault::NotImproving: return "CHECK DIRECTION";
  }
  return "FAULT";
}

}  // namespace tuner
