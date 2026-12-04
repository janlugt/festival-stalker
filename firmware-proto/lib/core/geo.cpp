#include "geo.h"

#include <math.h>

#include "stalker_config.h"

namespace stalker {

namespace {
const float EARTH_RADIUS_M = 6371000.0f;
const float DEG2RAD = 0.017453292519943295f;
const float RAD2DEG = 57.29577951308232f;
const int64_t FULL_CIRCLE_E7 = 3600000000LL;
}  // namespace

float normalizeDeg(float deg) {
  deg = fmodf(deg, 360.0f);
  if (deg < 0.0f) deg += 360.0f;
  if (deg >= 360.0f) deg -= 360.0f;
  return deg;
}

Vector vectorTo(LatLon from, LatLon to) {
  int64_t dlat_e7 = (int64_t)to.lat_e7 - from.lat_e7;
  int64_t dlon_e7 = (int64_t)to.lon_e7 - from.lon_e7;
  // Take the short way around across the antimeridian.
  if (dlon_e7 > FULL_CIRCLE_E7 / 2) dlon_e7 -= FULL_CIRCLE_E7;
  if (dlon_e7 < -FULL_CIRCLE_E7 / 2) dlon_e7 += FULL_CIRCLE_E7;

  float mean_lat = (float)(((int64_t)from.lat_e7 + to.lat_e7) / 2) * 1e-7f * DEG2RAD;
  float north = (float)dlat_e7 * 1e-7f * DEG2RAD * EARTH_RADIUS_M;
  float east = (float)dlon_e7 * 1e-7f * DEG2RAD * EARTH_RADIUS_M * cosf(mean_lat);

  Vector v;
  v.distance_m = sqrtf(north * north + east * east);
  v.bearing_deg = normalizeDeg(atan2f(east, north) * RAD2DEG);
  return v;
}

uint8_t ledForAngle(float relative_deg, uint8_t num_leds) {
  float step = 360.0f / num_leds;
  int idx = (int)floorf(normalizeDeg(relative_deg + step / 2.0f) / step);
  return (uint8_t)(idx % num_leds);
}

float brightnessForDistance(float distance_m) {
  if (distance_m <= FULL_BRIGHTNESS_M) return 1.0f;
  if (distance_m >= DIMMEST_M) return DIMMEST_LEVEL;
  float t = logf(distance_m / FULL_BRIGHTNESS_M) / logf(DIMMEST_M / FULL_BRIGHTNESS_M);
  return 1.0f - t * (1.0f - DIMMEST_LEVEL);
}

}  // namespace stalker
