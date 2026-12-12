// Bring-up: compass needle on the ring.
//
// Lights the LED that points to true north, using the tracker's ring
// orientation, built-in compass calibration and declination from
// src/app/tracker_config.h, the same values the tracker firmware uses. The
// LED pointing along +X (forward) glows dim blue. Turn the board: the north
// LED should stay pointing north. Prints tilt and heading twice a second.
#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <Wire.h>

#include "../app/board.h"
#include "../app/tracker_config.h"
#include "display.h"
#include "geo.h"
#include "heading.h"
#include "lsm303dlhc.h"
#include "stalker_config.h"

using namespace stalker;

static Adafruit_NeoPixel ring(NUM_LEDS, board::RING_PIN, NEO_GRB + NEO_KHZ800);
static Lsm303dlhc imu;
static AngleFilter heading_filter;
static bool ok = false;
static uint32_t last_print = 0;

void setup() {
  Serial.begin(115200);
  ring.begin();
  ring.setBrightness(tracker_config::DISPLAY_CONFIG.max_level);
  ring.clear();
  ring.show();
  Wire.begin();
  ok = imu.begin();
}

void loop() {
  if (!ok) {
    Serial.println("LSM303DLHC not found");
    delay(1000);
    return;
  }
  Vec3 a, m;
  if (!imu.read(&a, &m)) return;
  float heading = heading_filter.update(headingDeg(a, applyCalibration(m, tracker_config::BUILTIN_CAL)), 0.25f);
  float true_heading = normalizeDeg(heading + tracker_config::MAG_DECLINATION_DEG);
  // North, relative to straight ahead (clockwise).
  uint8_t north = physicalLed(ledForAngle(normalizeDeg(-true_heading), NUM_LEDS), tracker_config::DISPLAY_CONFIG);
  uint8_t ahead = physicalLed(0, tracker_config::DISPLAY_CONFIG);
  ring.clear();
  ring.setPixelColor(ahead, 0, 0, 40);
  ring.setPixelColor(north, 255, 0, 0);
  ring.show();
  if (millis() - last_print > 500) {
    last_print = millis();
    Serial.printf("tilt %4.1f | heading %5.1f true | north LED %u, ahead LED %u\n", tiltDeg(a), true_heading,
                  north, ahead);
  }
  delay(50);
}
