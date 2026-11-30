#pragma once

#include <stddef.h>
#include <stdint.h>

namespace tuner {

constexpr size_t kSampleCount = 2048;
constexpr unsigned kSampleRate = 8000;
constexpr size_t kMaxLag = 124;
constexpr unsigned kStringCount = 6;

struct GuitarString {
  const char* name;
  unsigned number;
  float frequency;
};
extern const GuitarString kStrings[kStringCount];

enum class Signal { Good, Quiet, Clipped, Unclear };
struct Pitch {
  Signal signal;
  float frequency;
  float confidence;
};

class PitchDetector {
 public:
  Pitch detect(const uint16_t* samples);

 private:
  float difference_[kMaxLag + 1];
};

float centsBetween(float frequency, float target);

enum class Mode { Disarmed, Armed, Tuned, Fault };
enum class Fault { None, Timeout, NoSignal, WrongString, TravelLimit, NotImproving };

struct Adjustment {
  int direction;  // +1 raises pitch; -1 lowers it.
  unsigned steps;
};

class Controller {
 public:
  void select(unsigned index);
  bool arm(uint32_t now);
  void stop();
  void tick(uint32_t now);
  Adjustment accept(const Pitch& pitch, uint32_t now);
  Mode mode() const { return mode_; }
  Fault fault() const { return fault_; }
  unsigned selected() const { return selected_; }
  unsigned travel() const { return travel_; }

 private:
  void fail(Fault reason);
  unsigned selected_ = 0;
  Mode mode_ = Mode::Disarmed;
  Fault fault_ = Fault::None;
  uint32_t started_ = 0;
  uint32_t lastSignal_ = 0;
  unsigned travel_ = 0;
  float readings_[3] = {};
  unsigned count_ = 0;
  float previousError_ = 0;
  bool awaitingProgress_ = false;
  unsigned worsening_ = 0;
};

const char* faultText(Fault fault);

}  // namespace tuner
