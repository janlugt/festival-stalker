#include "lsm303dlhc.h"

namespace {
// Accelerometer registers
const uint8_t CTRL_REG1_A = 0x20;
const uint8_t CTRL_REG4_A = 0x23;
const uint8_t OUT_X_L_A = 0x28;
const uint8_t AUTO_INCREMENT = 0x80;
// Magnetometer registers
const uint8_t CRA_REG_M = 0x00;
const uint8_t CRB_REG_M = 0x01;
const uint8_t MR_REG_M = 0x02;
const uint8_t OUT_X_H_M = 0x03;
}  // namespace

bool Lsm303dlhc::begin(TwoWire& wire) {
  wire_ = &wire;
  wire_->begin();
  return write8(ACCEL_ADDR, CTRL_REG1_A, 0x47)   // 50 Hz, normal mode, X/Y/Z on
         && write8(ACCEL_ADDR, CTRL_REG4_A, 0x08)  // ±2 g, high resolution
         && write8(MAG_ADDR, CRA_REG_M, 0x14)      // 30 Hz
         && write8(MAG_ADDR, CRB_REG_M, 0x20)      // ±1.3 gauss
         && write8(MAG_ADDR, MR_REG_M, 0x00);      // continuous conversion
}

bool Lsm303dlhc::read(stalker::Vec3* accel_g, stalker::Vec3* mag_gauss) {
  uint8_t a[6], m[6];
  if (!readN(ACCEL_ADDR, OUT_X_L_A | AUTO_INCREMENT, a, 6)) return false;
  if (!readN(MAG_ADDR, OUT_X_H_M, m, 6)) return false;

  // Accelerometer: little-endian, 12-bit left-aligned, 1 mg/LSB at ±2 g HR.
  int16_t ax = (int16_t)(a[0] | (a[1] << 8)) >> 4;
  int16_t ay = (int16_t)(a[2] | (a[3] << 8)) >> 4;
  int16_t az = (int16_t)(a[4] | (a[5] << 8)) >> 4;
  accel_g->x = ax * 0.001f;
  accel_g->y = ay * 0.001f;
  accel_g->z = az * 0.001f;

  // Magnetometer: big-endian, order X, Z, Y.
  int16_t mx = (int16_t)((m[0] << 8) | m[1]);
  int16_t mz = (int16_t)((m[2] << 8) | m[3]);
  int16_t my = (int16_t)((m[4] << 8) | m[5]);
  mag_gauss->x = mx / 1100.0f;
  mag_gauss->y = my / 1100.0f;
  mag_gauss->z = mz / 980.0f;
  return true;
}

bool Lsm303dlhc::write8(uint8_t addr, uint8_t reg, uint8_t value) {
  wire_->beginTransmission(addr);
  wire_->write(reg);
  wire_->write(value);
  return wire_->endTransmission() == 0;
}

bool Lsm303dlhc::readN(uint8_t addr, uint8_t reg, uint8_t* buf, uint8_t n) {
  wire_->beginTransmission(addr);
  wire_->write(reg);
  if (wire_->endTransmission(false) != 0) return false;
  if (wire_->requestFrom(addr, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = wire_->read();
  return true;
}
