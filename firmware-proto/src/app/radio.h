// RFM95 LoRa radio: blocking send, interrupt-driven receive.
#pragma once

#include <stdint.h>

class Radio {
 public:
  bool begin();

  // Blocks for the packet's airtime (~370 ms at SF9), then returns to
  // receive mode.
  bool send(const uint8_t* buf, uint8_t len);

  // Returns true and copies out a received packet, if there is one. `buf`
  // must hold MAX_PACKET_LEN bytes; longer packets are reported with len 0.
  bool poll(uint8_t* buf, uint8_t* len, int16_t* rssi, float* snr);
};
