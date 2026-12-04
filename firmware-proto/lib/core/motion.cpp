#include "motion.h"

#include <math.h>

#include "stalker_config.h"

namespace stalker {

const char* modeName(Mode mode) {
  switch (mode) {
    case MODE_VIEWING: return "viewing";
    case MODE_CARRIED: return "carried";
    case MODE_STATIONARY: return "stationary";
  }
  return "?";
}

MotionTracker::MotionTracker()
    : has_last_(false), last_motion_ms_(0), tilt_(90.0f), flat_(false), mode_(MODE_CARRIED) {
  last_.x = last_.y = last_.z = 0;
}

void MotionTracker::update(Vec3 a, uint32_t now_ms) {
  if (!has_last_) {
    // Treat power-on as motion, so we start out carried rather than
    // stationary.
    has_last_ = true;
    last_motion_ms_ = now_ms;
  } else {
    float dx = a.x - last_.x, dy = a.y - last_.y, dz = a.z - last_.z;
    if (sqrtf(dx * dx + dy * dy + dz * dz) > MOTION_THRESHOLD_G) last_motion_ms_ = now_ms;
  }
  last_ = a;

  tilt_ = tiltDeg(a);
  if (!flat_ && tilt_ < VIEW_ENTER_TILT_DEG) flat_ = true;
  if (flat_ && tilt_ > VIEW_LEAVE_TILT_DEG) flat_ = false;

  uint32_t still = now_ms - last_motion_ms_;
  if (flat_ && still < VIEW_NEEDS_MOTION_WITHIN_MS) {
    mode_ = MODE_VIEWING;
  } else if (still < STATIONARY_AFTER_MS) {
    mode_ = MODE_CARRIED;
  } else {
    mode_ = MODE_STATIONARY;
  }
}

}  // namespace stalker
