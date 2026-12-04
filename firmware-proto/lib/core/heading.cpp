#include "heading.h"

#include <math.h>

#include "geo.h"

namespace stalker {

namespace {
const float RAD2DEG = 57.29577951308232f;
const float DEG2RAD = 0.017453292519943295f;

Vec3 cross(Vec3 a, Vec3 b) {
  Vec3 r = {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
  return r;
}

float norm(Vec3 v) { return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); }
}  // namespace

MagCalibration identityCalibration() {
  MagCalibration c = {{0, 0, 0}, {1, 1, 1}};
  return c;
}

Vec3 applyCalibration(Vec3 raw, const MagCalibration& cal) {
  Vec3 r = {(raw.x - cal.offset.x) * cal.scale.x, (raw.y - cal.offset.y) * cal.scale.y,
            (raw.z - cal.offset.z) * cal.scale.z};
  return r;
}

float tiltDeg(Vec3 accel) {
  float n = norm(accel);
  if (n <= 0.0f) return 0.0f;
  float c = accel.z / n;
  if (c > 1.0f) c = 1.0f;
  if (c < -1.0f) c = -1.0f;
  return acosf(c) * RAD2DEG;
}

float headingDeg(Vec3 accel, Vec3 mag) {
  // `accel` points up. East = mag × up, north = up × east; both horizontal.
  // The heading of the +X axis is atan2(X·east, X·north), with north scaled
  // back by |up| so both have the same length.
  Vec3 east = cross(mag, accel);
  Vec3 north = cross(accel, east);
  float up = norm(accel);
  return normalizeDeg(atan2f(east.x * up, north.x) * RAD2DEG);
}

MagCalibrator::MagCalibrator() { reset(); }

void MagCalibrator::reset() {
  min_.x = min_.y = min_.z = 1e9f;
  max_.x = max_.y = max_.z = -1e9f;
  n_ = 0;
}

void MagCalibrator::add(Vec3 v) {
  if (v.x < min_.x) min_.x = v.x;
  if (v.y < min_.y) min_.y = v.y;
  if (v.z < min_.z) min_.z = v.z;
  if (v.x > max_.x) max_.x = v.x;
  if (v.y > max_.y) max_.y = v.y;
  if (v.z > max_.z) max_.z = v.z;
  n_++;
}

bool MagCalibrator::good() const {
  if (n_ < 200) return false;
  float sx = max_.x - min_.x, sy = max_.y - min_.y, sz = max_.z - min_.z;
  float lo = fminf(sx, fminf(sy, sz)), hi = fmaxf(sx, fmaxf(sy, sz));
  // All axes must have swung through a decent part of the field, and no axis
  // much less than the others (that would mean it wasn't rotated enough).
  return lo > 0.0f && lo > hi * 0.6f;
}

MagCalibration MagCalibrator::result() const {
  MagCalibration c;
  c.offset.x = (max_.x + min_.x) / 2;
  c.offset.y = (max_.y + min_.y) / 2;
  c.offset.z = (max_.z + min_.z) / 2;
  float rx = (max_.x - min_.x) / 2, ry = (max_.y - min_.y) / 2, rz = (max_.z - min_.z) / 2;
  float avg = (rx + ry + rz) / 3;
  c.scale.x = rx > 0 ? avg / rx : 1;
  c.scale.y = ry > 0 ? avg / ry : 1;
  c.scale.z = rz > 0 ? avg / rz : 1;
  return c;
}

AngleFilter::AngleFilter() : s_(0), c_(1), primed_(false) {}

float AngleFilter::update(float deg, float alpha) {
  float s = sinf(deg * DEG2RAD), c = cosf(deg * DEG2RAD);
  if (!primed_) {
    s_ = s;
    c_ = c;
    primed_ = true;
  } else {
    s_ += alpha * (s - s_);
    c_ += alpha * (c - c_);
  }
  return value();
}

float AngleFilter::value() const { return normalizeDeg(atan2f(s_, c_) * RAD2DEG); }

}  // namespace stalker
