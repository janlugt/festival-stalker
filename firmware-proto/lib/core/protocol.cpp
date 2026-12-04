#include "protocol.h"

namespace stalker {

namespace {

void put16(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}

void put32(uint8_t* p, int32_t v) {
  uint32_t u = (uint32_t)v;
  for (int i = 0; i < 4; i++) p[i] = (uint8_t)(u >> (8 * i));
}

uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

int32_t get32(const uint8_t* p) {
  uint32_t u = 0;
  for (int i = 0; i < 4; i++) u |= (uint32_t)p[i] << (8 * i);
  return (int32_t)u;
}

bool validPosition(LatLon pos) {
  return pos.lat_e7 >= -900000000 && pos.lat_e7 <= 900000000 &&
         pos.lon_e7 >= -1800000000 && pos.lon_e7 <= 1800000000;
}

}  // namespace

uint8_t encodePacket(const Packet& packet, uint8_t* buf, uint8_t cap) {
  if (packet.count > MAX_TRACKERS || packet.sender >= MAX_TRACKERS) return 0;
  uint16_t len = HEADER_LEN + (uint16_t)packet.count * ENTRY_LEN;
  if (len > cap) return 0;

  buf[0] = PROTOCOL_MAGIC0;
  buf[1] = PROTOCOL_MAGIC1;
  buf[2] = PROTOCOL_VERSION;
  buf[3] = packet.sender;
  buf[4] = packet.flags;
  uint8_t* p = buf + HEADER_LEN;
  for (uint8_t i = 0; i < packet.count; i++) {
    const Entry& e = packet.entries[i];
    p[0] = e.id;
    put32(p + 1, e.pos.lat_e7);
    put32(p + 5, e.pos.lon_e7);
    put16(p + 9, e.age_s);
    p += ENTRY_LEN;
  }
  return (uint8_t)len;
}

bool decodePacket(const uint8_t* buf, uint8_t len, Packet* out) {
  if (len < HEADER_LEN || (len - HEADER_LEN) % ENTRY_LEN != 0) return false;
  if (buf[0] != PROTOCOL_MAGIC0 || buf[1] != PROTOCOL_MAGIC1) return false;
  if (buf[2] != PROTOCOL_VERSION) return false;
  uint8_t count = (len - HEADER_LEN) / ENTRY_LEN;
  if (count > MAX_TRACKERS || buf[3] >= MAX_TRACKERS) return false;

  out->sender = buf[3];
  out->flags = buf[4];
  out->count = count;
  const uint8_t* p = buf + HEADER_LEN;
  for (uint8_t i = 0; i < count; i++) {
    Entry& e = out->entries[i];
    e.id = p[0];
    e.pos.lat_e7 = get32(p + 1);
    e.pos.lon_e7 = get32(p + 5);
    e.age_s = get16(p + 9);
    if (e.id >= MAX_TRACKERS || !validPosition(e.pos)) return false;
    p += ENTRY_LEN;
  }
  return true;
}

}  // namespace stalker
