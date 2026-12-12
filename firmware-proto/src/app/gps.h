// GPS FeatherWing (MTK3333) on Serial1: fixes, UTC time and standby.
#pragma once

#include <Arduino.h>
#include <TinyGPS++.h>

#include "geo.h"

class Gps {
 public:
  void begin();

  // Feeds NMEA from Serial1. Call often.
  void poll(uint32_t now_ms);

  // Standby keeps the receiver's RAM (time, ephemeris), so the next fix is
  // a hot start. Any byte on the UART wakes it.
  void wake(uint32_t now_ms);
  void standby(uint32_t now_ms);
  bool awake() const { return awake_; }
  // Times the receiver stayed silent while awake and was woken again.
  uint32_t nudges() const { return nudges_; }
  uint32_t stateSinceMs() const { return state_since_ms_; }

  // Returns true once for every new valid fix.
  bool takeFix(stalker::LatLon* pos, uint32_t* fix_ms);
  bool everFixed() const { return ever_fixed_; }
  uint32_t lastFixMs() const { return fix_ms_; }
  bool hasFixSince(uint32_t since_ms) const {
    return ever_fixed_ && (int32_t)(fix_ms_ - since_ms) >= 0;
  }

  // UTC time of day, extrapolated with millis() from the last fix. Synced
  // means we had a fix with valid time in the last 30 minutes.
  bool timeSynced(uint32_t now_ms) const;
  uint32_t utcMsOfDay(uint32_t now_ms) const;

  uint32_t satellites() { return parser_.satellites.value(); }
  float hdop() { return parser_.hdop.hdop(); }

 private:
  void sendPmtk(const char* body);

  TinyGPSPlus parser_;
  bool awake_ = true;
  uint32_t last_byte_ms_ = 0;
  uint32_t last_nudge_ms_ = 0;
  uint32_t nudges_ = 0;
  uint32_t state_since_ms_ = 0;

  bool new_fix_ = false;
  bool ever_fixed_ = false;
  stalker::LatLon pos_ = {0, 0};
  uint32_t fix_ms_ = 0;

  bool time_valid_ = false;
  uint32_t utc_ms_ = 0;        // UTC ms of day at utc_stamp_ms_
  uint32_t utc_stamp_ms_ = 0;  // millis() when utc_ms_ was received
};
