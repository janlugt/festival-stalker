// Bring-up: LoRa ping between two trackers.
//
// Flash bringup-lora0 on one tracker and bringup-lora1 on the other. Each
// sends a short packet every 3 s (offset by ID) and prints what it receives
// with RSSI and SNR. Walk one away to get a first feel for the range.
#include <Arduino.h>
#include <LoRa.h>

#include "../app/board.h"

static uint32_t counter = 0;
static uint32_t next_tx = 0;

void setup() {
  Serial.begin(115200);
  uint32_t start = millis();
  while (!Serial && millis() - start < 3000) {
  }
  LoRa.setPins(board::LORA_CS_PIN, board::LORA_RST_PIN, board::LORA_IRQ_PIN);
  if (!LoRa.begin(board::LORA_FREQUENCY_HZ)) {
    Serial.println("LoRa init failed");
    while (true) {
    }
  }
  LoRa.setSpreadingFactor(board::LORA_SF);
  LoRa.setSignalBandwidth(board::LORA_BW_HZ);
  LoRa.setCodingRate4(board::LORA_CR_DENOM);
  LoRa.setPreambleLength(board::LORA_PREAMBLE);
  LoRa.setSyncWord(board::LORA_SYNC_WORD);
  LoRa.enableCrc();
  LoRa.setTxPower(board::LORA_TX_POWER_DBM);
  Serial.printf("LoRa ping, tracker %d, %.3f MHz SF%u\n", TRACKER_ID,
                board::LORA_FREQUENCY_HZ / 1e6, board::LORA_SF);
  next_tx = millis() + 1500UL * TRACKER_ID;
  pinMode(board::LED_PIN, OUTPUT);
}

void loop() {
  int size = LoRa.parsePacket();
  if (size) {
    char buf[64];
    int n = 0;
    while (LoRa.available() && n < (int)sizeof(buf) - 1) buf[n++] = (char)LoRa.read();
    buf[n] = 0;
    Serial.printf("rx \"%s\" rssi %d dBm snr %.1f dB\n", buf, LoRa.packetRssi(), LoRa.packetSnr());
    digitalWrite(board::LED_PIN, HIGH);
    delay(50);
    digitalWrite(board::LED_PIN, LOW);
  }
  if ((int32_t)(millis() - next_tx) >= 0) {
    next_tx += 3000;
    char msg[32];
    snprintf(msg, sizeof(msg), "ping %d #%lu", TRACKER_ID, (unsigned long)counter++);
    LoRa.beginPacket();
    LoRa.print(msg);
    LoRa.endPacket();
    Serial.printf("tx \"%s\"\n", msg);
  }
}
