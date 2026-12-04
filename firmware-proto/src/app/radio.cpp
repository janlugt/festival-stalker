#include "radio.h"

#include <Arduino.h>
#include <LoRa.h>

#include "board.h"
#include "protocol.h"

namespace {
volatile bool rx_ready = false;
uint8_t rx_buf[256];
volatile uint8_t rx_len = 0;
volatile int16_t rx_rssi = 0;
volatile float rx_snr = 0;

// Runs in interrupt context (DIO0). Drops packets while the previous one
// hasn't been picked up yet.
void onReceive(int size) {
  if (rx_ready) return;
  uint16_t n = 0;
  while (LoRa.available() && n < sizeof(rx_buf)) rx_buf[n++] = (uint8_t)LoRa.read();
  rx_len = (uint8_t)n;
  rx_rssi = (int16_t)LoRa.packetRssi();
  rx_snr = LoRa.packetSnr();
  rx_ready = true;
}
}  // namespace

bool Radio::begin() {
  LoRa.setPins(board::LORA_CS_PIN, board::LORA_RST_PIN, board::LORA_IRQ_PIN);
  if (!LoRa.begin(board::LORA_FREQUENCY_HZ)) return false;
  LoRa.setSpreadingFactor(board::LORA_SF);
  LoRa.setSignalBandwidth(board::LORA_BW_HZ);
  LoRa.setCodingRate4(board::LORA_CR_DENOM);
  LoRa.setPreambleLength(board::LORA_PREAMBLE);
  LoRa.setSyncWord(board::LORA_SYNC_WORD);
  LoRa.enableCrc();
  LoRa.setTxPower(board::LORA_TX_POWER_DBM);
  LoRa.onReceive(onReceive);
  LoRa.receive();
  return true;
}

bool Radio::send(const uint8_t* buf, uint8_t len) {
  LoRa.beginPacket();
  LoRa.write(buf, len);
  bool ok = LoRa.endPacket() == 1;
  LoRa.receive();
  return ok;
}

bool Radio::poll(uint8_t* buf, uint8_t* len, int16_t* rssi, float* snr) {
  if (!rx_ready) return false;
  noInterrupts();
  // Anything longer than our largest packet isn't ours: report length 0.
  uint8_t n = rx_len <= stalker::MAX_PACKET_LEN ? rx_len : 0;
  for (uint8_t i = 0; i < n; i++) buf[i] = rx_buf[i];
  *len = n;
  *rssi = rx_rssi;
  *snr = rx_snr;
  rx_ready = false;
  interrupts();
  return true;
}
