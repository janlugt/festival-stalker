// Radio packet format. This is the contract with the Rust firmware: keep it
// in sync with "Radio protocol" in the top-level README.
//
//   header:  'F' 'S' | version u8 | sender id u8 | flags u8           (5 bytes)
//   entry:   id u8 | lat i32 LE (1e-7°) | lon i32 LE (1e-7°) | age u16 LE (s)
//            × 0..MAX_TRACKERS                                      (11 bytes each)
//
// The sender's own entry, if it has a fix, comes first.
#pragma once

#include <stdint.h>

#include "geo.h"
#include "stalker_config.h"

namespace stalker {

const uint8_t PROTOCOL_MAGIC0 = 'F';
const uint8_t PROTOCOL_MAGIC1 = 'S';
const uint8_t PROTOCOL_VERSION = 1;
const uint8_t HEADER_LEN = 5;
const uint8_t ENTRY_LEN = 11;
const uint8_t MAX_PACKET_LEN = HEADER_LEN + MAX_TRACKERS * ENTRY_LEN;

enum PacketFlags {
  FLAG_VIEWING = 0x01,      // sender is being looked at: peers should send fast
  FLAG_LOW_BATTERY = 0x02,
  FLAG_NO_FIX = 0x04,       // sender has no GPS fix (and no own entry)
};

struct Entry {
  uint8_t id;
  LatLon pos;
  uint16_t age_s;  // seconds since this position was measured
};

struct Packet {
  uint8_t sender;
  uint8_t flags;
  uint8_t count;
  Entry entries[MAX_TRACKERS];
};

// Returns the encoded length, or 0 if `cap` is too small or the packet is
// invalid.
uint8_t encodePacket(const Packet& packet, uint8_t* buf, uint8_t cap);

// Returns false for anything that isn't a valid packet of ours.
bool decodePacket(const uint8_t* buf, uint8_t len, Packet* out);

}  // namespace stalker
