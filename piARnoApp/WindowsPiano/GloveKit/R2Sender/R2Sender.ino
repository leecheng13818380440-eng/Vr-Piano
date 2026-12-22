// ESP32 / Arduino. Read-only right index telemetry. No motor control.
// Merge sendR2() and pollR2() into your existing firmware if preferred.
#include <Arduino.h>

bool readRightIndex(uint16_t &raw) {
  // Replace with the existing encoder read. Return true ONLY for a valid
  // fresh 14-bit angle (not the whole SSI message). Initialize it in setup().
  // Example: return yourDriver.readValidatedRightIndex(raw);
  raw = 0;
  return false; // Without a driver the PC will stay silent.
}

void sendR2(uint32_t timestamp, uint16_t raw, bool valid) {
  static uint32_t seq = 0;
  valid = valid && raw < 16384;
  Serial.printf("R2,%lu,%lu,%u,%u\n", (unsigned long)seq++,
                (unsigned long)timestamp, valid ? (unsigned)raw : 0u, valid ? 1u : 0u);
}

void pollR2() {
  static uint32_t last = 0;
  const uint32_t now = millis();
  if ((uint32_t)(now - last) < 10) return;
  last = now;
  uint16_t raw = 0;
  bool valid = readRightIndex(raw);
  sendR2(now, raw, valid);
}

void setup() {
  Serial.begin(115200);
  // Initialize the existing encoder here. Keep the actuator disabled.
}

void loop() {
  pollR2();
  delay(1);
}
