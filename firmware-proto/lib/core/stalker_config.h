// Tunable constants shared by the core logic.
//
// Keep this file free of Arduino dependencies: it is also compiled natively
// for the tests, and mirrors the constants the Rust firmware will use.
#pragma once

#include <stdint.h>

namespace stalker {

// Trackers have IDs 0..MAX_TRACKERS-1. The first batch uses 5.
const uint8_t MAX_TRACKERS = 8;
const uint8_t NUM_LEDS = 16;

// ── Display ────────────────────────────────────────────────────────────────
const float PROXIMITY_BLINK_M = 50.0f;   // a peer closer than this blinks
const float FULL_BRIGHTNESS_M = 50.0f;   // full brightness at or below this
const float DIMMEST_M = 1000.0f;         // dimmest at or beyond this
const float DIMMEST_LEVEL = 0.08f;       // relative brightness at DIMMEST_M
const float STALE_LEVEL = 0.3f;          // brightness factor for stale peers
const uint32_t STALE_AFTER_MS = 5UL * 60 * 1000;
// Our own fix older than this: directions to peers are unreliable, so the
// ring shows the no-fix spinner instead.
const uint32_t OWN_FIX_MAX_AGE_MS = 2UL * 60 * 1000;
const uint32_t FORGET_AFTER_MS = 30UL * 60 * 1000;
const uint32_t BLINK_HALF_PERIOD_MS = 250;
const uint32_t SHARED_LED_SWITCH_MS = 600;  // alternate peers sharing an LED
// A peer whose battery is below LOW_BATTERY_MV flicks off twice every
// LOW_BATTERY_PERIOD_MS, for LOW_BATTERY_GAP_MS each time.
const uint16_t LOW_BATTERY_MV = 3500;
const uint32_t LOW_BATTERY_PERIOD_MS = 2000;
const uint32_t LOW_BATTERY_GAP_MS = 120;

// ── Modes ──────────────────────────────────────────────────────────────────
// Held flat: the ring turns on below VIEW_ENTER and off above VIEW_LEAVE. The
// gap keeps it from flickering when held near the limit.
const float VIEW_ENTER_TILT_DEG = 25.0f;
const float VIEW_LEAVE_TILT_DEG = 30.0f;
const float MOTION_THRESHOLD_G = 0.02f;   // sample-to-sample change = motion
const uint32_t VIEW_NEEDS_MOTION_WITHIN_MS = 60UL * 1000;  // flat on a table is not viewing
const uint32_t STATIONARY_AFTER_MS = 3UL * 60 * 1000;

// ── Radio schedule ─────────────────────────────────────────────────────────
// Every tracker sends in its own slot of a base cycle, timed by GPS (UTC).
// Slower modes send only every Nth base cycle, in the same slot.
const uint32_t BASE_CYCLE_MS = 10000;
const uint32_t SLOT_MS = BASE_CYCLE_MS / MAX_TRACKERS;  // 1250 ms
const uint32_t SLOT_GUARD_MS = 150;  // start this far into the slot
const uint8_t CYCLES_VIEWING = 1;     // every 10 s
const uint8_t CYCLES_CARRIED = 6;     // every 60 s
const uint8_t CYCLES_STATIONARY = 30; // every 5 min
const uint32_t VIEWER_BOOST_MS = 2UL * 60 * 1000;  // send fast while a peer is viewing
// Follow mode: with another tracker between FOLLOW_MIN_M and FOLLOW_MAX_M,
// positions go stale fast relative to the distance, so the GPS stays on and
// the tracker sends every base cycle. Closer than FOLLOW_MIN_M the ring
// blinks anyway; farther than FOLLOW_MAX_M the normal rate is good enough.
// It lasts FOLLOW_HOLD_MS after the last time the condition held, and only
// counts peer positions younger than FOLLOW_PEER_MAX_AGE_MS.
const float FOLLOW_MIN_M = 10.0f;
const float FOLLOW_MAX_M = 50.0f;
const uint32_t FOLLOW_PEER_MAX_AGE_MS = 2UL * 60 * 1000;
const uint32_t FOLLOW_HOLD_MS = 60UL * 1000;
const float DUTY_CYCLE_LIMIT = 0.10f;  // 869.40–869.65 MHz sub-band

}  // namespace stalker
