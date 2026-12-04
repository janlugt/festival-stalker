#include "schedule.h"

#include <math.h>
#include <string.h>

#include "stalker_config.h"

namespace stalker {

uint32_t msUntilSlot(uint32_t utc_ms_of_day, uint8_t id, uint8_t every_n_cycles) {
  if (every_n_cycles == 0) every_n_cycles = 1;
  uint32_t period = BASE_CYCLE_MS * every_n_cycles;  // divides a day for 1, 6 and 30
  uint32_t offset = (uint32_t)(id % MAX_TRACKERS) * SLOT_MS + SLOT_GUARD_MS;
  uint32_t phase = utc_ms_of_day % period;
  return (offset + period - phase) % period;
}

uint32_t loraAirtimeMs(uint8_t payload_len, uint8_t sf, uint32_t bw_hz, uint8_t cr_denom,
                       uint16_t preamble_len) {
  float t_sym_ms = (float)(1UL << sf) * 1000.0f / (float)bw_hz;
  int de = t_sym_ms > 16.0f ? 1 : 0;
  int cr = cr_denom - 4;
  // Semtech AN1200.13 / SX1276 datasheet, explicit header (IH = 0), CRC on.
  int num = 8 * payload_len - 4 * sf + 28 + 16;
  int den = 4 * (sf - 2 * de);
  int blocks = num > 0 ? (num + den - 1) / den : 0;
  float symbols = (preamble_len + 4.25f) + 8 + blocks * (cr + 4);
  return (uint32_t)ceilf(symbols * t_sym_ms);
}

DutyCycleBudget::DutyCycleBudget(float fraction)
    : limit_ms_((uint32_t)(fraction * 3600000.0f)) {
  memset(minute_, 0xFF, sizeof(minute_));
  memset(used_, 0, sizeof(used_));
}

uint32_t DutyCycleBudget::usedMs(uint32_t now_ms) {
  uint32_t now_min = now_ms / 60000UL;
  uint32_t total = 0;
  for (uint8_t i = 0; i < BUCKETS; i++) {
    if (minute_[i] != 0xFFFFFFFFUL && now_min - minute_[i] < BUCKETS) total += used_[i];
  }
  return total;
}

bool DutyCycleBudget::allows(uint32_t airtime_ms, uint32_t now_ms) {
  return usedMs(now_ms) + airtime_ms <= limit_ms_;
}

void DutyCycleBudget::record(uint32_t airtime_ms, uint32_t now_ms) {
  uint32_t now_min = now_ms / 60000UL;
  uint8_t i = now_min % BUCKETS;
  if (minute_[i] != now_min) {
    minute_[i] = now_min;
    used_[i] = 0;
  }
  used_[i] += airtime_ms;
}

}  // namespace stalker
