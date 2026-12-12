#include "peers.h"

#include <string.h>

namespace stalker {

PeerTable::PeerTable(uint8_t self_id)
    : self_(self_id < MAX_TRACKERS ? self_id : 0), viewer_seen_(false), viewer_seen_ms_(0) {
  memset(peers_, 0, sizeof(peers_));
}

void PeerTable::setOwn(LatLon pos, uint32_t fix_ms) {
  Peer& p = peers_[self_];
  p.known = true;
  p.pos = pos;
  p.fix_ms = fix_ms;
}

void PeerTable::setOwnBattery(uint16_t mv, uint32_t now_ms) {
  Peer& p = peers_[self_];
  p.battery_known = true;
  p.battery_mv = mv;
  p.battery_ms = now_ms;
}

uint8_t PeerTable::merge(const Packet& packet, int16_t rssi, uint32_t now_ms) {
  if (packet.sender >= MAX_TRACKERS || packet.sender == self_) return 0;

  Peer& sender = peers_[packet.sender];
  sender.heard = true;
  sender.heard_ms = now_ms;
  sender.rssi = rssi;
  sender.flags = packet.flags;
  if (packet.flags & FLAG_VIEWING) {
    viewer_seen_ = true;
    viewer_seen_ms_ = now_ms;
  }

  uint8_t updated = 0;
  for (uint8_t i = 0; i < packet.count && i < MAX_TRACKERS; i++) {
    const Entry& e = packet.entries[i];
    if (e.id >= MAX_TRACKERS || e.id == self_) continue;
    uint32_t fix_ms = now_ms - (uint32_t)e.age_s * 1000UL;
    Peer& p = peers_[e.id];
    if (!p.known || (int32_t)(fix_ms - p.fix_ms) > 0) {
      p.known = true;
      p.pos = e.pos;
      p.fix_ms = fix_ms;
      updated++;
    }
  }
  for (uint8_t i = 0; i < packet.battery_count && i < MAX_TRACKERS; i++) {
    const BatteryEntry& b = packet.batteries[i];
    if (b.id >= MAX_TRACKERS || b.id == self_) continue;
    uint32_t battery_ms = now_ms - (uint32_t)b.age_s * 1000UL;
    Peer& p = peers_[b.id];
    if (!p.battery_known || (int32_t)(battery_ms - p.battery_ms) > 0) {
      p.battery_known = true;
      p.battery_mv = b.mv;
      p.battery_ms = battery_ms;
    }
  }
  return updated;
}

void PeerTable::expire(uint32_t now_ms) {
  for (uint8_t id = 0; id < MAX_TRACKERS; id++) {
    if (id == self_) continue;
    Peer& p = peers_[id];
    if (p.known && now_ms - p.fix_ms > FORGET_AFTER_MS) p.known = false;
    if (p.battery_known && now_ms - p.battery_ms > FORGET_AFTER_MS) p.battery_known = false;
  }
}

void PeerTable::fillPacket(Packet* out, uint8_t flags, uint32_t now_ms) const {
  out->sender = self_;
  out->flags = flags;
  out->count = 0;
  out->battery_count = 0;
  for (uint8_t k = 0; k < MAX_TRACKERS; k++) {
    // Own entries first, then the others in ID order.
    uint8_t id = (k == 0) ? self_ : (k <= self_ ? k - 1 : k);
    const Peer& p = peers_[id];
    if (p.known) {
      uint32_t age_s = (now_ms - p.fix_ms) / 1000UL;
      if (id == self_ || age_s * 1000UL <= FORGET_AFTER_MS) {
        Entry& e = out->entries[out->count++];
        e.id = id;
        e.pos = p.pos;
        e.age_s = age_s > 0xFFFF ? 0xFFFF : (uint16_t)age_s;
      }
    }
    if (p.battery_known) {
      uint32_t age_s = (now_ms - p.battery_ms) / 1000UL;
      if (id == self_ || age_s * 1000UL <= FORGET_AFTER_MS) {
        BatteryEntry& b = out->batteries[out->battery_count++];
        b.id = id;
        b.mv = p.battery_mv;
        b.age_s = age_s > 0xFFFF ? 0xFFFF : (uint16_t)age_s;
      }
    }
  }
  if (!peers_[self_].known) out->flags |= FLAG_NO_FIX;
}

uint8_t PeerTable::knownOthers() const {
  uint8_t n = 0;
  for (uint8_t id = 0; id < MAX_TRACKERS; id++) {
    if (id != self_ && peers_[id].known) n++;
  }
  return n;
}

bool PeerTable::peerInFollowRange(uint32_t now_ms) const {
  const Peer& self = peers_[self_];
  if (!self.known) return false;
  for (uint8_t id = 0; id < MAX_TRACKERS; id++) {
    const Peer& p = peers_[id];
    if (id == self_ || !p.known || now_ms - p.fix_ms > FOLLOW_PEER_MAX_AGE_MS) continue;
    float d = vectorTo(self.pos, p.pos).distance_m;
    if (d >= FOLLOW_MIN_M && d <= FOLLOW_MAX_M) return true;
  }
  return false;
}

bool PeerTable::viewerActive(uint32_t now_ms) const {
  return viewer_seen_ && now_ms - viewer_seen_ms_ < VIEWER_BOOST_MS;
}

}  // namespace stalker
