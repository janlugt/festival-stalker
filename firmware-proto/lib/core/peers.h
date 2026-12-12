// Table of known tracker positions, merged from received packets (gossip).
//
// Times are local milliseconds (millis()); all comparisons are wrap-safe.
#pragma once

#include <stdint.h>

#include "geo.h"
#include "protocol.h"
#include "stalker_config.h"

namespace stalker {

struct Peer {
  bool known;        // we have a position for this tracker
  LatLon pos;
  uint32_t fix_ms;   // local time at which `pos` was measured
  bool heard;        // we have heard this tracker directly
  uint32_t heard_ms; // local time of the last packet it sent us
  int16_t rssi;      // of that packet
  uint8_t flags;     // of that packet
  bool battery_known;
  uint16_t battery_mv;
  uint32_t battery_ms;  // local time at which `battery_mv` was measured
};

class PeerTable {
 public:
  explicit PeerTable(uint8_t self_id);

  uint8_t selfId() const { return self_; }

  // Records our own GPS position, measured at local time `fix_ms`.
  void setOwn(LatLon pos, uint32_t fix_ms);
  bool ownKnown() const { return peers_[self_].known; }
  // Our own fix is known and younger than OWN_FIX_MAX_AGE_MS.
  bool ownFresh(uint32_t now_ms) const {
    return ownKnown() && now_ms - peers_[self_].fix_ms <= OWN_FIX_MAX_AGE_MS;
  }
  // Records our own battery voltage, measured at local time `now_ms`.
  void setOwnBattery(uint16_t mv, uint32_t now_ms);

  // Merges a received packet: every position or battery entry newer than
  // what we have replaces it. Entries about ourselves are ignored. Returns
  // the number of position entries that were updated.
  uint8_t merge(const Packet& packet, int16_t rssi, uint32_t now_ms);

  // Forgets other trackers' positions and battery reports older than
  // FORGET_AFTER_MS.
  void expire(uint32_t now_ms);

  // Fills `out` with our own position and battery (if known) followed by
  // those of all other known trackers.
  void fillPacket(Packet* out, uint8_t flags, uint32_t now_ms) const;

  const Peer& peer(uint8_t id) const { return peers_[id]; }
  uint32_t ageMs(uint8_t id, uint32_t now_ms) const { return now_ms - peers_[id].fix_ms; }
  uint32_t batteryAgeMs(uint8_t id, uint32_t now_ms) const { return now_ms - peers_[id].battery_ms; }
  bool batteryLow(uint8_t id) const {
    return peers_[id].battery_known && peers_[id].battery_mv < LOW_BATTERY_MV;
  }
  uint8_t knownOthers() const;

  // True if a tracker that is being looked at has sent a packet within
  // VIEWER_BOOST_MS.
  bool viewerActive(uint32_t now_ms) const;

  // True if another tracker, with a position younger than
  // FOLLOW_PEER_MAX_AGE_MS, is between FOLLOW_MIN_M and FOLLOW_MAX_M from our
  // own (known) position.
  bool peerInFollowRange(uint32_t now_ms) const;

 private:
  uint8_t self_;
  Peer peers_[MAX_TRACKERS];
  bool viewer_seen_;
  uint32_t viewer_seen_ms_;
};

}  // namespace stalker
