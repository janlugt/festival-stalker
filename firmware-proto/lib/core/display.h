// Renders what the LED ring shows.
#pragma once

#include <stdint.h>

#include "peers.h"
#include "stalker_config.h"

namespace stalker {

struct Rgb {
  uint8_t r, g, b;
};

struct DisplayConfig {
  uint8_t led_offset;  // physical index of the LED that points along +X (forward)
  bool clockwise;      // physical indices increase clockwise (seen from the LED side)
  uint8_t max_level;   // overall brightness cap, 0..255
};

// The color of a tracker, matching its case.
Rgb trackerColor(uint8_t id);

// Converts a logical index (0 = forward, clockwise) to a physical LED index.
uint8_t physicalLed(uint8_t logical, const DisplayConfig& cfg);

// Shows every known peer in its direction relative to `true_heading_deg`
// (the heading of the forward axis, from true north). Requires our own
// position to be known.
void renderPeers(const PeerTable& peers, float true_heading_deg, uint32_t now_ms,
                 const DisplayConfig& cfg, Rgb out[NUM_LEDS]);

// A slow spinner while we have no GPS fix of our own.
void renderNoFix(uint32_t now_ms, const DisplayConfig& cfg, Rgb out[NUM_LEDS]);

// A fast rainbow spinner while the compass is being calibrated.
void renderCalibrating(uint32_t now_ms, const DisplayConfig& cfg, Rgb out[NUM_LEDS]);

void clearFrame(Rgb out[NUM_LEDS]);

}  // namespace stalker
