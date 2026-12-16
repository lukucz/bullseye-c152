// Standalone M5Stack StopWatch C152 battery experiment. No M5 libraries.
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <esp_system.h>
#include "Probe.h"

namespace {
struct Pm1 {
  uint32_t now() const { return millis(); }
  void wait(uint32_t ms) { delay(ms); }

  bool fetch(uint8_t reg, uint8_t* data, size_t count) {
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
      if (attempt) delay(3);
      Wire.beginTransmission(l0::kAddress);
      Wire.write(reg);
      if (Wire.endTransmission(false)) continue;
      delayMicroseconds(500);
      if (Wire.requestFrom(l0::kAddress, count) != count) continue;
      for (size_t i = 0; i < count; ++i) data[i] = Wire.read();
      return true;
    }
    return false;
  }
  bool read(uint8_t reg, uint8_t& value) { return fetch(reg, &value, 1); }
  bool write(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(l0::kAddress);
    Wire.write(reg);
    Wire.write(value);
    const bool ok = Wire.endTransmission() == 0;
    delayMicroseconds(500);
    return ok;
  }
  uint16_t millivolts(uint8_t reg) {
    uint8_t bytes[2];
    return fetch(reg, bytes, 2) ? uint16_t(bytes[0] | (bytes[1] << 8)) : 0;
  }
};

Pm1 pm;
Preferences storage;
l0::Probe<Pm1, Preferences> probe(pm, storage);
uint8_t hw = 0, sw = 0;
bool running = false;
uint32_t lastReport = 0;
unsigned nextRow = 0;

void report() {
  uint8_t source = 0xff, power = 0xff;
  if (running) {
    pm.read(l0::kSource, source);
    pm.read(l0::kPower, power);
  }
  Serial.printf("L0DIAG v=1 hw=%02x sw=%02x src=%02x vin=%u mv=%u pwr=%02x ready=%d saved=%d records=%u ms=%lu\n",
                hw, sw, source, running ? pm.millivolts(l0::kVin) : 0,
                running ? pm.millivolts(l0::kVbat) : 0, power, probe.ready,
                probe.history.saved && running, probe.history.size, (unsigned long)millis());
}

void serviceUsb() {
  while (Serial.available() > 0) {
    if (Serial.read() == '?') {
      nextRow = 0;
      lastReport = millis() - 2000;
    }
  }
  if (Serial.availableForWrite() < 192) return;
  if (nextRow < probe.history.size) {
    constexpr const char* names[] = {"boot","unplug","plug","off","failed","cancelled"};
    const auto& r = probe.history.rows[nextRow++];
    Serial.printf("L0LOG n=%lu event=%s ms=%lu mv=%u min=%u max=%u samples=%u vin=%u src=%02x wake=%02x reset=%u pwr=%02x hold=%02x gpio=%02x irq=%02x try=%u ok=%u\n",
                  (unsigned long)r.number, names[unsigned(r.event)], (unsigned long)r.ms,
                  r.mv, r.low, r.high, r.count, r.vin, r.source, r.wake, r.reset,
                  r.power, r.hold, r.gpio, r.irq, r.attempt, r.ready);
  } else if (millis() - lastReport >= 2000) {
    lastReport = millis();
    report();
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  delay(150);
  Wire.begin(47, 48, 100000);
  Wire.setTimeOut(30);
}

void loop() {
  if (!running) {
    // Restrict writes to the PM1 revision previously read on this specific C152.
    if (pm.read(0x02, hw) && pm.read(0x03, sw) && hw == 0x05 && sw == 0x54) {
      running = true;
      probe.history.saved = storage.begin("l0diag-v1", false);
      probe.begin(uint8_t(esp_reset_reason()));
    }
  } else {
    probe.tick();
  }
  serviceUsb();
  delay(running ? 60 : 500);
}
