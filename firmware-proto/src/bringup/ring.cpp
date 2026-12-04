// Bring-up: NeoPixel ring.
//
// Lights LED 0 red, then walks a single LED around the ring, then shows each
// tracker color. Use it to find the physical index of the LED that points
// forward (+X of the LSM303) and the direction indices increase, and set
// DISPLAY_CONFIG in src/app/main.cpp to match.
#include <Adafruit_NeoPixel.h>
#include <Arduino.h>

#include "../app/board.h"
#include "display.h"
#include "stalker_config.h"

static Adafruit_NeoPixel ring(stalker::NUM_LEDS, board::RING_PIN, NEO_GRB + NEO_KHZ800);

void setup() {
  Serial.begin(115200);
  ring.begin();
  ring.setBrightness(40);  // keep it dim: ~1 A at full white
  ring.clear();
  ring.show();
}

void loop() {
  Serial.println("LED 0 (red), then walking clockwise by index");
  ring.clear();
  ring.setPixelColor(0, 255, 0, 0);
  ring.show();
  delay(1500);
  for (uint8_t i = 0; i < stalker::NUM_LEDS; i++) {
    ring.clear();
    ring.setPixelColor(0, 64, 0, 0);
    ring.setPixelColor(i, 255, 255, 255);
    ring.show();
    Serial.printf("  index %u\n", i);
    delay(400);
  }
  Serial.println("Tracker colors");
  for (uint8_t id = 0; id < stalker::MAX_TRACKERS; id++) {
    stalker::Rgb c = stalker::trackerColor(id);
    for (uint8_t i = 0; i < stalker::NUM_LEDS; i++) ring.setPixelColor(i, c.r, c.g, c.b);
    ring.show();
    Serial.printf("  tracker %u\n", id);
    delay(700);
  }
}
