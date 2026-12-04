// Radio timing: GPS-synchronised transmit slots, LoRa airtime and the
// duty-cycle budget.
#pragma once

#include <stdint.h>

namespace stalker {

const uint32_t MS_PER_DAY = 86400000UL;

// Milliseconds from `utc_ms_of_day` until tracker `id` may start sending,
// when it sends every `every_n_cycles` base cycles. Returns 0 if a slot
// starts exactly now.
uint32_t msUntilSlot(uint32_t utc_ms_of_day, uint8_t id, uint8_t every_n_cycles);

// Time on air of one LoRa packet (explicit header, CRC on), in milliseconds,
// rounded up. Low data rate optimisation is enabled automatically when a
// symbol is longer than 16 ms, as the SX127x/SX126x datasheets require.
uint32_t loraAirtimeMs(uint8_t payload_len, uint8_t sf, uint32_t bw_hz, uint8_t cr_denom,
                       uint16_t preamble_len);

// Tracks airtime over a rolling hour in one-minute buckets.
class DutyCycleBudget {
 public:
  explicit DutyCycleBudget(float fraction);
  bool allows(uint32_t airtime_ms, uint32_t now_ms);
  void record(uint32_t airtime_ms, uint32_t now_ms);
  uint32_t usedMs(uint32_t now_ms);
  uint32_t limitMs() const { return limit_ms_; }

 private:
  static const uint8_t BUCKETS = 60;
  uint32_t limit_ms_;
  uint32_t minute_[BUCKETS];
  uint32_t used_[BUCKETS];
};

}  // namespace stalker
