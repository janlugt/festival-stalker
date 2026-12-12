#include "display.h"

#include "geo.h"

namespace stalker {

namespace {

const Rgb PALETTE[MAX_TRACKERS] = {
    {255, 0, 0},     // 0 red
    {0, 255, 0},     // 1 green
    {0, 0, 255},     // 2 blue
    {255, 180, 0},   // 3 yellow
    {255, 0, 255},   // 4 magenta
    {0, 255, 255},   // 5 cyan
    {255, 80, 0},    // 6 orange
    {255, 255, 255}, // 7 white
};

Rgb scale(Rgb c, float level, uint8_t max_level) {
  float f = level * (float)max_level / 255.0f;
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  Rgb r = {(uint8_t)(c.r * f + 0.5f), (uint8_t)(c.g * f + 0.5f), (uint8_t)(c.b * f + 0.5f)};
  return r;
}

}  // namespace

Rgb trackerColor(uint8_t id) { return PALETTE[id % MAX_TRACKERS]; }

uint8_t physicalLed(uint8_t logical, const DisplayConfig& cfg) {
  uint8_t l = logical % NUM_LEDS;
  uint8_t steps = cfg.clockwise ? l : (uint8_t)((NUM_LEDS - l) % NUM_LEDS);
  return (uint8_t)((cfg.led_offset + steps) % NUM_LEDS);
}

void clearFrame(Rgb out[NUM_LEDS]) {
  for (uint8_t i = 0; i < NUM_LEDS; i++) out[i].r = out[i].g = out[i].b = 0;
}

void renderPeers(const PeerTable& peers, float true_heading_deg, uint32_t now_ms,
                 const DisplayConfig& cfg, Rgb out[NUM_LEDS]) {
  clearFrame(out);
  const Peer& self = peers.peer(peers.selfId());
  if (!self.known) return;

  // Collect the peers that land on each logical LED.
  uint8_t count[NUM_LEDS] = {0};
  uint8_t ids[NUM_LEDS][MAX_TRACKERS];
  float levels[NUM_LEDS][MAX_TRACKERS];

  for (uint8_t id = 0; id < MAX_TRACKERS; id++) {
    if (id == peers.selfId()) continue;
    const Peer& p = peers.peer(id);
    if (!p.known) continue;
    uint32_t age = peers.ageMs(id, now_ms);
    if (age > FORGET_AFTER_MS) continue;

    Vector v = vectorTo(self.pos, p.pos);
    uint8_t led = ledForAngle(v.bearing_deg - true_heading_deg, NUM_LEDS);
    float level = brightnessForDistance(v.distance_m);
    if (age > STALE_AFTER_MS) level *= STALE_LEVEL;
    if (v.distance_m < PROXIMITY_BLINK_M && (now_ms / BLINK_HALF_PERIOD_MS) % 2) level = 0;
    if (peers.batteryLow(id)) {
      // Two short gaps at the start of every period.
      uint32_t t = now_ms % LOW_BATTERY_PERIOD_MS;
      if (t < LOW_BATTERY_GAP_MS || (t >= 2 * LOW_BATTERY_GAP_MS && t < 3 * LOW_BATTERY_GAP_MS)) level = 0;
    }

    ids[led][count[led]] = id;
    levels[led][count[led]] = level;
    count[led]++;
  }

  // Peers sharing an LED take turns.
  for (uint8_t led = 0; led < NUM_LEDS; led++) {
    if (count[led] == 0) continue;
    uint8_t k = (uint8_t)((now_ms / SHARED_LED_SWITCH_MS) % count[led]);
    out[physicalLed(led, cfg)] = scale(trackerColor(ids[led][k]), levels[led][k], cfg.max_level);
  }
}

void renderNoFix(uint32_t now_ms, const DisplayConfig& cfg, Rgb out[NUM_LEDS]) {
  clearFrame(out);
  Rgb white = {255, 255, 255};
  uint8_t led = (uint8_t)((now_ms / 150) % NUM_LEDS);
  out[physicalLed(led, cfg)] = scale(white, 0.15f, cfg.max_level);
}

void renderCalibrating(uint32_t now_ms, const DisplayConfig& cfg, Rgb out[NUM_LEDS]) {
  clearFrame(out);
  uint8_t head = (uint8_t)((now_ms / 60) % NUM_LEDS);
  for (uint8_t i = 0; i < 4; i++) {
    uint8_t led = (uint8_t)((head + NUM_LEDS - i) % NUM_LEDS);
    out[physicalLed(led, cfg)] = scale(trackerColor((uint8_t)((now_ms / 1000 + i) % 6)),
                                       1.0f - 0.25f * i, cfg.max_level);
  }
}

}  // namespace stalker
