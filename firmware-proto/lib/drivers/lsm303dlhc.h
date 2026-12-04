// Minimal register-level driver for the LSM303DLHC (FLORA LSM303 v1.0).
//
// Accelerometer: I²C 0x19, 50 Hz, ±2 g, high resolution (1 mg/LSB).
// Magnetometer:  I²C 0x1E, 30 Hz, ±1.3 gauss (1100 LSB/G on X/Y, 980 on Z).
// Note the magnetometer's register order is X, Z, Y, big-endian.
#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "heading.h"

class Lsm303dlhc {
 public:
  static const uint8_t ACCEL_ADDR = 0x19;
  static const uint8_t MAG_ADDR = 0x1E;

  // Returns false if either chip doesn't answer.
  bool begin(TwoWire& wire = Wire);

  // Accelerometer in g, magnetometer in gauss (uncalibrated).
  bool read(stalker::Vec3* accel_g, stalker::Vec3* mag_gauss);

 private:
  bool write8(uint8_t addr, uint8_t reg, uint8_t value);
  bool readN(uint8_t addr, uint8_t reg, uint8_t* buf, uint8_t n);

  TwoWire* wire_ = nullptr;
};
