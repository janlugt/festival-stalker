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
  return updated;
}

void PeerTable::expire(uint32_t now_ms) {
  for (uint8_t id = 0; id < MAX_TRACKERS; id++) {
    if (id == self_) continue;
    Peer& p = peers_[id];
    if (p.known && now_ms - p.fix_ms > FORGET_AFTER_MS) p.known = false;
  }
}

void PeerTable::fillPacket(Packet* out, uint8_t flags, uint32_t now_ms) const {
  out->sender = self_;
  out->flags = flags;
  out->count = 0;
  for (uint8_t k = 0; k < MAX_TRACKERS; k++) {
    // Own entry first, then the others in ID order.
    uint8_t id = (k == 0) ? self_ : (k <= self_ ? k - 1 : k);
    const Peer& p = peers_[id];
    if (!p.known) continue;
    uint32_t age_s = (now_ms - p.fix_ms) / 1000UL;
    if (id != self_ && age_s * 1000UL > FORGET_AFTER_MS) continue;
    Entry& e = out->entries[out->count++];
    e.id = id;
    e.pos = p.pos;
    e.age_s = age_s > 0xFFFF ? 0xFFFF : (uint16_t)age_s;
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

bool PeerTable::viewerActive(uint32_t now_ms) const {
  return viewer_seen_ && now_ms - viewer_seen_ms_ < VIEWER_BOOST_MS;
}

}  // namespace stalker
