// Pins and radio settings for the prototype (Feather M0 RFM95 + GPS wing).
// Must match docs/hardware.md.
#pragma once

#include <stdint.h>

#ifndef TRACKER_ID
#define TRACKER_ID 0
#endif

namespace board {

// Feather M0 RFM95 (fixed on the board)
const uint8_t LORA_CS_PIN = 8;
const uint8_t LORA_RST_PIN = 4;
const uint8_t LORA_IRQ_PIN = 3;
const uint8_t VBAT_PIN = 9;  // A7, battery / 2
const uint8_t LED_PIN = 13;

// Wired by hand
const uint8_t RING_PIN = 6;

// LoRa: 869.525 MHz is in the 869.40–869.65 MHz sub-band (10% duty cycle,
// up to 500 mW ERP).
const long LORA_FREQUENCY_HZ = 869525000L;
const uint8_t LORA_SF = 9;
const long LORA_BW_HZ = 125000L;
const uint8_t LORA_CR_DENOM = 5;
const uint16_t LORA_PREAMBLE = 8;
const uint8_t LORA_SYNC_WORD = 0x12;  // "private"; Meshtastic (0x2B) shares 869.525
const int LORA_TX_POWER_DBM = 17;     // RFM95 PA_BOOST: 2..20

const uint32_t GPS_BAUD = 9600;
const float LOW_BATTERY_V = 3.5f;

}  // namespace board
