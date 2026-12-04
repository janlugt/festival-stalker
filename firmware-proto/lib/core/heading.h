// Tilt-compensated compass heading and magnetometer calibration.
//
// Device frame (as printed on the LSM303): +X is "forward" (the direction
// LED 0 should point), +Y is left, +Z is up out of the board. At rest the
// accelerometer reads +1 g on Z when the board lies flat, chip side up.
#pragma once

#include <stdint.h>

namespace stalker {

struct Vec3 {
  float x, y, z;
};

// Hard-iron offset and per-axis (diagonal soft-iron) scale.
struct MagCalibration {
  Vec3 offset;
  Vec3 scale;
};

MagCalibration identityCalibration();
Vec3 applyCalibration(Vec3 raw, const MagCalibration& cal);

// Angle between the board's Z axis and vertical, in degrees (0 = flat).
float tiltDeg(Vec3 accel);

// Magnetic heading of the +X axis in degrees [0, 360), clockwise from
// magnetic north, compensated for tilt. `accel` may be in any unit; `mag`
// should be calibrated.
float headingDeg(Vec3 accel, Vec3 mag);

// Collects min/max per axis while the device is rotated in all directions.
class MagCalibrator {
 public:
  MagCalibrator();
  void reset();
  void add(Vec3 raw);
  uint32_t samples() const { return n_; }
  // True when enough samples cover all three axes reasonably evenly.
  bool good() const;
  MagCalibration result() const;

 private:
  Vec3 min_, max_;
  uint32_t n_;
};

// Low-pass filter for angles that handles the 359° → 0° wrap.
class AngleFilter {
 public:
  AngleFilter();
  // alpha in (0, 1]: weight of the new sample.
  float update(float deg, float alpha);
  float value() const;

 private:
  float s_, c_;
  bool primed_;
};

}  // namespace stalker
