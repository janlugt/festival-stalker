// Bring-up: GPS FeatherWing.
//
// Passes NMEA from the GPS (Serial1) to USB serial, and anything typed on USB
// to the GPS. Single-key commands:
//   s  standby ($PMTK161,0)      w  wake (any byte)
//   r  RMC+GGA only, 1 Hz        a  all sentences
#include <Arduino.h>

static void sendPmtk(const char* body) {
  uint8_t sum = 0;
  for (const char* p = body; *p; p++) sum ^= (uint8_t)*p;
  char buf[96];
  snprintf(buf, sizeof(buf), "$%s*%02X\r\n", body, sum);
  Serial1.print(buf);
  Serial.print("> ");
  Serial.print(buf);
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600);
  uint32_t start = millis();
  while (!Serial && millis() - start < 3000) {
  }
  Serial.println("GPS bring-up. Keys: s=standby w=wake r=RMC+GGA a=all");
}

void loop() {
  while (Serial1.available()) Serial.write(Serial1.read());
  if (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case 's': sendPmtk("PMTK161,0"); break;
      case 'w': Serial1.print("\r\n"); Serial.println("> wake"); break;
      case 'r':
        sendPmtk("PMTK314,0,1,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0");
        sendPmtk("PMTK220,1000");
        break;
      case 'a': sendPmtk("PMTK314,1,1,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0"); break;
      default: break;
    }
  }
}
