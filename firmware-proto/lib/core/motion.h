// Operating mode from accelerometer samples (see "Operating modes" in the
// README).
#pragma once

#include <stdint.h>

#include "heading.h"

namespace stalker {

enum Mode {
  MODE_VIEWING,     // held roughly flat in a hand: LEDs on, GPS on
  MODE_CARRIED,     // moving, not flat (lanyard, pocket): LEDs off
  MODE_STATIONARY,  // no motion for a while: LEDs off, rare updates
};

const char* modeName(Mode mode);

class MotionTracker {
 public:
  MotionTracker();

  // Feed accelerometer samples in g at a steady rate (about 20 Hz).
  void update(Vec3 accel_g, uint32_t now_ms);

  Mode mode() const { return mode_; }
  float tilt() const { return tilt_; }
  bool flat() const { return flat_; }
  uint32_t msSinceMotion(uint32_t now_ms) const { return now_ms - last_motion_ms_; }

 private:
  Vec3 last_;
  bool has_last_;
  uint32_t last_motion_ms_;
  float tilt_;
  bool flat_;
  Mode mode_;
};

// Detects a sideways shake of a tracker held flat (see SHAKE_* in
// stalker_config.h).
class ShakeDetector {
 public:
  ShakeDetector();

  // Feed the same samples as MotionTracker. Returns true once per shake.
  bool update(Vec3 accel_g, uint32_t now_ms);

 private:
  uint8_t peaks_;
  float dir_x_, dir_y_;  // direction of the last push
  uint32_t peak_ms_;     // time of the last sample above SHAKE_G
  uint32_t trigger_ms_;
  bool triggered_;
};

}  // namespace stalker
