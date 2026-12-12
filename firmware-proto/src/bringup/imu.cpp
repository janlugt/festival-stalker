// Bring-up: LSM303 compass.
//
// Scans the I²C bus, then prints accelerometer, magnetometer, tilt and the
// uncalibrated heading of the +X axis five times a second. Lay the board flat
// and point +X north: the heading should be near 0 and grow when turning
// clockwise (east = 90). Uncalibrated it may be off by tens of degrees.
#include <Arduino.h>
#include <Wire.h>

#include "heading.h"
#include "lsm303dlhc.h"

static Lsm303dlhc imu;
static bool ok = false;

void setup() {
  Serial.begin(115200);
  uint32_t start = millis();
  while (!Serial && millis() - start < 3000) {
  }
  Wire.begin();
  Serial.println("I2C scan:");
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) Serial.printf("  found 0x%02X\n", addr);
  }
  ok = imu.begin();
  Serial.println(ok ? "LSM303DLHC ready (expect 0x19 and 0x1E above)"
                    : "LSM303DLHC not found: check wiring and pull-ups");
}

void loop() {
  if (!ok) return;
  stalker::Vec3 a, m;
  if (imu.read(&a, &m)) {
    // Two calls: the SAMD core's printf truncates at 79 characters.
    Serial.printf("acc g %6.3f %6.3f %6.3f | mag G %6.3f %6.3f %6.3f", a.x, a.y, a.z, m.x, m.y, m.z);
    Serial.printf(" | tilt %5.1f | heading %5.1f\n", stalker::tiltDeg(a), stalker::headingDeg(a, m));
  } else {
    Serial.println("read failed");
  }
  delay(200);
}
