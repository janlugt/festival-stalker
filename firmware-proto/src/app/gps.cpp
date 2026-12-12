#include "gps.h"

#include <math.h>

#include "board.h"
#include "schedule.h"

namespace {
const float MAX_HDOP = 5.0f;
const uint32_t TIME_SYNC_VALID_MS = 30UL * 60 * 1000;
// Awake, it sends NMEA every second. Silence this long means the wake-up
// byte got lost: send another.
const uint32_t SILENT_NUDGE_MS = 3000;
}  // namespace

void Gps::begin() {
  Serial1.begin(board::GPS_BAUD);
  sendPmtk("PMTK314,0,1,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0");  // RMC + GGA only
  sendPmtk("PMTK220,1000");                                     // 1 Hz
  awake_ = true;
  state_since_ms_ = millis();
}

void Gps::poll(uint32_t now_ms) {
  if (awake_ && now_ms - last_byte_ms_ > SILENT_NUDGE_MS && now_ms - state_since_ms_ > SILENT_NUDGE_MS &&
      now_ms - last_nudge_ms_ > SILENT_NUDGE_MS) {
    Serial1.write('\n');
    last_nudge_ms_ = now_ms;
    nudges_++;
  }
  while (Serial1.available()) {
    last_byte_ms_ = now_ms;
    if (!parser_.encode(Serial1.read())) continue;

    // A sentence (RMC or GGA) just completed.
    bool fix_valid = parser_.location.isValid() && parser_.location.age() < 1500 &&
                     (!parser_.hdop.isValid() || parser_.hdop.hdop() < MAX_HDOP);
    if (fix_valid && parser_.location.isUpdated()) {
      pos_.lat_e7 = (int32_t)lround(parser_.location.lat() * 1e7);
      pos_.lon_e7 = (int32_t)lround(parser_.location.lng() * 1e7);
      fix_ms_ = now_ms;
      new_fix_ = true;
      ever_fixed_ = true;
    }
    if (fix_valid && parser_.time.isUpdated() && parser_.time.isValid()) {
      utc_ms_ = ((parser_.time.hour() * 60UL + parser_.time.minute()) * 60UL +
                 parser_.time.second()) * 1000UL + parser_.time.centisecond() * 10UL;
      utc_stamp_ms_ = now_ms;
      time_valid_ = true;
    }
  }
}

void Gps::wake(uint32_t now_ms) {
  if (awake_) return;
  Serial1.write('\n');
  awake_ = true;
  state_since_ms_ = now_ms;
}

void Gps::standby(uint32_t now_ms) {
  if (!awake_) return;
  sendPmtk("PMTK161,0");
  awake_ = false;
  state_since_ms_ = now_ms;
}

bool Gps::takeFix(stalker::LatLon* pos, uint32_t* fix_ms) {
  if (!new_fix_) return false;
  new_fix_ = false;
  *pos = pos_;
  *fix_ms = fix_ms_;
  return true;
}

bool Gps::timeSynced(uint32_t now_ms) const {
  return time_valid_ && now_ms - utc_stamp_ms_ < TIME_SYNC_VALID_MS;
}

uint32_t Gps::utcMsOfDay(uint32_t now_ms) const {
  return (utc_ms_ + (now_ms - utc_stamp_ms_)) % stalker::MS_PER_DAY;
}

void Gps::sendPmtk(const char* body) {
  uint8_t sum = 0;
  for (const char* p = body; *p; p++) sum ^= (uint8_t)*p;
  char buf[96];
  snprintf(buf, sizeof(buf), "$%s*%02X\r\n", body, sum);
  Serial1.print(buf);
}
