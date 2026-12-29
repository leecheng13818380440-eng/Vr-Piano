// ESP32 (classic DevKit, USB-UART). Piezo disc under the desk -> GPIO34.
// Wiring is in ../先读我.txt. Never connect a bare piezo to the pin.
#include <Arduino.h>
#include "StrikeDetector.h"

constexpr int kPin = 34;
constexpr uint32_t kPeriodUs = 200;  // 5 kHz

StrikeDetector detector;
uint32_t seq = 0, nextSample = 0, lastLine = 0;

// V1,sequence,start of knock in ms,peak,noise floor. Peak 0 is a heartbeat.
void sendLine(uint32_t ms, unsigned peak, unsigned floor) {
  Serial.printf("V1,%lu,%lu,%u,%u\n", (unsigned long)seq++, (unsigned long)ms, peak, floor);
  lastLine = millis();
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(kPin, ADC_11db);
  nextSample = micros();
}

void loop() {
  uint32_t now = micros();
  if (int32_t(now - nextSample) < 0) return;
  nextSample += kPeriodUs;
  if (int32_t(now - nextSample) > 2000) nextSample = now;  // do not chase a stall
  StrikeDetector::Hit hit;
  if (detector.sample(analogRead(kPin), now, hit)) {
    // millis() and micros() share one clock. Subtract the age of the knock.
    sendLine(millis() - (micros() - hit.us) / 1000, hit.peak, hit.floor);
  } else if (detector.state != StrikeDetector::Peak && millis() - lastLine >= 100) {
    sendLine(millis(), 0, detector.level());
  }
}
