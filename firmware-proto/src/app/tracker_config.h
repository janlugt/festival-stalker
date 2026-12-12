// Per-tracker settings, shared by the tracker firmware and the bring-up
// sketches that need them. Each prototype is glued together by hand, so the
// ring orientation and compass calibration are measured per tracker.
#pragma once

#include "display.h"
#include "heading.h"

#ifndef TRACKER_ID
#error "TRACKER_ID must be defined (see platformio.ini)"
#endif

namespace tracker_config {

// Ring orientation, found with the bringup-ring sketch: the physical index of
// the LED that points along the LSM303's +X axis, and whether indices
// increase clockwise when looking at the LEDs.
static const stalker::DisplayConfig DISPLAY_CONFIGS[] = {
    {4, false, 60},  // tracker 0: glued the same way as tracker 1
    {4, false, 60},  // tracker 1: measured 2026-12-12
};
static_assert(TRACKER_ID < sizeof(DISPLAY_CONFIGS) / sizeof(DISPLAY_CONFIGS[0]),
              "add a DISPLAY_CONFIGS entry for this TRACKER_ID");
static const stalker::DisplayConfig& DISPLAY_CONFIG = DISPLAY_CONFIGS[TRACKER_ID];

// Compass calibration, used when flash holds none. A calibration with 'c' is
// saved in flash, but every USB upload erases the whole flash, so copy the
// "Calibration saved" values here to keep them across uploads.
static const stalker::MagCalibration BUILTIN_CALS[] = {
    {{0, 0, 0}, {1, 1, 1}},                                  // tracker 0: not calibrated yet
    {{0.117f, -0.248f, -0.328f}, {0.984f, 1.137f, 0.906f}},  // tracker 1: 2026-12-12
};
static_assert(TRACKER_ID < sizeof(BUILTIN_CALS) / sizeof(BUILTIN_CALS[0]),
              "add a BUILTIN_CALS entry for this TRACKER_ID");
static const stalker::MagCalibration& BUILTIN_CAL = BUILTIN_CALS[TRACKER_ID];

// Magnetic declination (east positive). About +2.5° in the Netherlands in
// 2026; look it up for other places.
static const float MAG_DECLINATION_DEG = 2.5f;

}  // namespace tracker_config
