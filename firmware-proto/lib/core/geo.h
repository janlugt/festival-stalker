// Positions, bearings and distances at festival scale.
#pragma once

#include <stdint.h>

namespace stalker {

// Latitude/longitude in units of 1e-7 degrees (as sent over the radio).
struct LatLon {
  int32_t lat_e7;
  int32_t lon_e7;
};

struct Vector {
  float distance_m;
  float bearing_deg;  // from true north, clockwise, [0, 360)
};

// Normalises an angle to [0, 360).
float normalizeDeg(float deg);

// Distance and initial bearing from `from` to `to`. Uses an equirectangular
// approximation, accurate to well under 1% for distances of a few km.
Vector vectorTo(LatLon from, LatLon to);

// Maps an angle relative to straight ahead (clockwise, degrees) to a logical
// LED index: 0 is straight ahead, increasing clockwise.
uint8_t ledForAngle(float relative_deg, uint8_t num_leds);

// Relative brightness (0..1] for a peer at this distance: 1 up close, falling
// off logarithmically to DIMMEST_LEVEL at DIMMEST_M and beyond.
float brightnessForDistance(float distance_m);

}  // namespace stalker
