// Radio packet format. This is the contract with the Rust firmware: keep it
// in sync with "Radio protocol" in the top-level README.
//
//   header:   'F' 'S' | version u8 | sender id u8 | flags u8 | positions u8  (6 bytes)
//   position: id u8 | lat i32 LE (1e-7°) | lon i32 LE (1e-7°) | age u16 LE (s)
//             × positions                                        (11 bytes each)
//   battery:  id u8 | level u8 | age u16 LE (s)
//             × 0..MAX_TRACKERS, to the end of the packet        (4 bytes each)
//
// The sender's own entries, if it has them, come first in each list. Battery
// reports are separate from positions because a tracker without a GPS fix
// still knows its battery voltage. level = (mV - 2500) / 10, so 2.50-5.05 V.
#pragma once

#include <stdint.h>

#include "geo.h"
#include "stalker_config.h"

namespace stalker {

const uint8_t PROTOCOL_MAGIC0 = 'F';
const uint8_t PROTOCOL_MAGIC1 = 'S';
const uint8_t PROTOCOL_VERSION = 2;
const uint8_t HEADER_LEN = 6;
const uint8_t ENTRY_LEN = 11;
const uint8_t BATTERY_LEN = 4;
const uint8_t MAX_PACKET_LEN = HEADER_LEN + MAX_TRACKERS * (ENTRY_LEN + BATTERY_LEN);

enum PacketFlags {
  FLAG_VIEWING = 0x01,      // sender is being looked at (informational)
  FLAG_LOW_BATTERY = 0x02,  // sender's own battery is below LOW_BATTERY_MV
  FLAG_NO_FIX = 0x04,       // sender has no GPS fix (and no own entry)
  FLAG_PRECISE = 0x08,      // sender was shaken: peers within PRECISE_RANGE_M go high accuracy
};

struct Entry {
  uint8_t id;
  LatLon pos;
  uint16_t age_s;  // seconds since this position was measured
};

struct BatteryEntry {
  uint8_t id;
  uint16_t mv;     // battery voltage in mV (sent in 10 mV steps)
  uint16_t age_s;  // seconds since it was measured
};

struct Packet {
  uint8_t sender;
  uint8_t flags;
  uint8_t count;  // position entries
  Entry entries[MAX_TRACKERS];
  uint8_t battery_count;
  BatteryEntry batteries[MAX_TRACKERS];
};

// Returns the encoded length, or 0 if `cap` is too small or the packet is
// invalid.
uint8_t encodePacket(const Packet& packet, uint8_t* buf, uint8_t cap);

// Returns false for anything that isn't a valid packet of ours.
bool decodePacket(const uint8_t* buf, uint8_t len, Packet* out);

}  // namespace stalker
