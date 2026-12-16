#pragma once

#include <M5Unified.h>
#include <Preferences.h>
#include <esp_system.h>
#include <utility/M5IOE1_Class.hpp>

#include "PowerHistory.h"

namespace c152 {
class PowerManager {
public:
  void begin() {
    // Capture VBAT before enabling the charger or starting the audio amplifier.
    const uint16_t firstMv = batteryMv();
    const auto usb = readUsb();
    if (storage_.begin("ximu-power", false)) history.load(storage_);
    record(Event::Start, usb, firstMv);
    if (available()) pmic().clearWakeSource();  // getWakeSource() keeps the boot snapshot
    updateSupply(millis(), usb);
    buttonReady_ = available() && button_.configure(pmic());
  }

  bool usbPowered(uint32_t now) const { return usb_.inhibitsIdle(now); }
  bool buttonBusy(uint32_t now) const { return button_.busy(now); }

  void recordGateFailure() {
    // Do not touch the shared bus if the IMU task did not release it.
    PowerRecord row{};
    row.uptimeMs = millis();
    row.event = Event::Failed;
    row.prepared = 0;
    if (!history.append(storage_, row)) saved = false;
  }

  bool poll(uint32_t now) {
    serviceSerial();
    if (now - lastCheck_ >= 250) {
      lastCheck_ = now;
      updateSupply(now, readUsb());
      if (!buttonReady_ && available()) buttonReady_ = button_.configure(pmic());
    }
    if (buttonReady_ && now - lastKey_ >= PowerButton::kPollMs) {
      lastKey_ = now;
      uint8_t status;
      if (pmic().readRegister(kButtonStatus, &status, 1)) {
        const auto action = button_.update(now, status);
        if (action == PowerButton::Event::Released) {
          // A hardware double-click may cut power before the next poll.
          const auto usb = readUsb();
          updateSupply(now, usb);
          record(Event::Key, usb, batteryMv());
        }
        if (action == PowerButton::Event::Shutdown) return true;
      }
    }
    return false;
  }

  // Called with the IMU task parked. Returns only on cancellation or failure.
  bool shutdown(Event reason) {
    const auto usb = readUsb();
    const bool automatic = reason == Event::OffIdle;
    if (automatic && usb.value_or(usbPowered(millis()))) return false;
    const uint16_t before = batteryMv();
    const auto brightness = M5.Display.getBrightness();
    const bool speakerWasRunning = M5.Speaker.isRunning();
    M5.Display.setBrightness(0);
    M5.Speaker.end();
    bool cancelled = false;
    for (int attempt = 1; attempt <= kAttempts; ++attempt) {
      const auto source = readUsb();
      if (automatic && source.value_or(usb.value_or(false))) {
        cancelled = true;
        break;
      }
      const bool peripherals = stopFeedback();
      const bool prepared = available() && prepareL0(pmic(), source);
      record(reason, source, before, attempt, peripherals && prepared);
      // Check VIN again after NVS commit. Reconnecting USB cancels auto-off.
      if (automatic && readUsb().value_or(false)) {
        cancelled = true;
        break;
      }
      if (available()) pmic().powerOff();
      // Even if the last I2C byte was not acknowledged, give PM1 time to cut
      // power. No peripheral access or logging during this interval.
      delay(500);
    }
    configured_ = false;
    const auto current = readUsb();
    updateSupply(millis(), current);
    M5.Display.setBrightness(brightness);
    if (speakerWasRunning) M5.Speaker.begin();
    record(cancelled ? Event::Cancelled : Event::Failed, current, batteryMv());
    return !cancelled;
  }

  PowerHistory history;
  bool saved = true;

private:
  static m5::M5PM1_Class& pmic() { return M5.Power.M5pm1; }

  static bool available() {
    return M5.Power.getType() == m5::Power_Class::pmic_t::pmic_m5pm1 && pmic().begin();
  }

  static uint16_t batteryMv() {
    uint16_t mv = 0;
    if (available()) {
      for (int i = 0; i < kAttempts; ++i) {
        if (pmic().getBatteryVoltage(&mv) && mv != 0) return mv;
      }
    }
    return 0;
  }

  static std::optional<bool> readUsb() {
    if (!available()) return std::nullopt;
    for (int i = 0; i < kAttempts; ++i) {
      m5::M5PM1_Class::pwr_src_t sources;
      if (pmic().getPowerSource(&sources) && sources != m5::M5PM1_Class::none) {
        return (sources & m5::M5PM1_Class::vin) != 0;
      }
    }
    // A successful raw VIN read distinguishes an unplugged cable from an I2C failure.
    uint8_t vin[2];
    if (!pmic().readRegister(0x24, vin, 2)) return std::nullopt;
    return (vin[0] | (vin[1] << 8)) >= 4000;
  }

  void updateSupply(uint32_t now, std::optional<bool> usb) {
    usb_.sample(now, usb);
    if (!usb) return;
    const bool changed = source_ != usb;
    if (changed || !configured_) {
      // Set up the hardware path while awake too. A native double-click can
      // turn off the board without ever reaching shutdown().
      configured_ = prepareL0(pmic(), usb);
    }
    if (changed) {
      if (source_) record(*usb ? Event::UsbIn : Event::UsbOut, usb, batteryMv());
      source_ = usb;
      sourceSince_ = now;
      sampled_ = false;
    }
    if (!*usb && !sampled_ && now - sourceSince_ >= 8000) {
      record(Event::BatterySample, usb, batteryMv());
      sampled_ = true;
    }
  }

  static bool stopFeedback() {
    auto& io = M5.getIOExpander(0);
    // IOE1 numbers its outputs from 1. OUT_H bit 1 is the amplifier, OUT_L
    // bit 2 is the codec. PWM1 high byte bit 7 enables the vibration motor.
    bool ok = false;
    for (int attempt = 0; attempt < kAttempts && !ok; ++attempt) {
      ok = M5.Power.setVibration(0) && (readByte(io, 0x1c) & 0x80) == 0;
    }
    ok &= setBits(io, 0x06, 0x02, 0);
    ok &= setBits(io, 0x05, 0x04, 0);
    return ok;
  }

  void record(Event event, std::optional<bool> usb, uint16_t mv,
              uint8_t attempt = 0, uint8_t prepared = kUnknown) {
    PowerRecord row{};
    row.uptimeMs = millis();
    row.event = event;
    row.batteryMv = mv;
    row.usb = usb ? static_cast<uint8_t>(*usb) : kUnknown;
    row.reset = static_cast<uint8_t>(esp_reset_reason());
    row.attempt = attempt;
    row.prepared = prepared;
    if (available()) {
      auto& pm = pmic();
      row.vinMv = pm.getVBUSVoltage();
      row.wake = pm.getWakeSource();
      row.config = readByte(pm, kPowerConfig);
      row.hold = readByte(pm, kHoldConfig);
      row.wakeEnable = readByte(pm, kWakeEnable);
      row.irqMask = readByte(pm, kGpioIrqMask);
      row.buttonConfig = readByte(pm, kButtonConfig);
      row.buttonConfig2 = readByte(pm, kButtonConfig2);
    }
    if (!history.append(storage_, row)) saved = false;
  }

  void serviceSerial() {
    // '?' requests the log. Drain one record per pass without blocking the UI.
    for (int i = 0; i < 16 && Serial.available() > 0; ++i) {
      if (Serial.read() == '?') {
        dumpCount_ = history.size();
        dump_ = history;
      }
    }
    if (dumpCount_ && Serial.availableForWrite() >= 192) {
      const auto& r = dump_[dumpCount_ - 1];
      char line[192];
      const int n = snprintf(line, sizeof(line),
          "POWERLOG n=%lu event=%s mv=%u vin=%u usb=%u ms=%lu wake=%02x reset=%u pwr=%02x hold=%02x gpio=%02x irq=%02x key=%02x/%02x try=%u ok=%u\n",
          static_cast<unsigned long>(r.number), eventName(r.event), r.batteryMv, r.vinMv, r.usb,
          static_cast<unsigned long>(r.uptimeMs), r.wake, r.reset, r.config, r.hold,
          r.wakeEnable, r.irqMask, r.buttonConfig, r.buttonConfig2, r.attempt, r.prepared);
      if (n > 0 && n < static_cast<int>(sizeof(line)) &&
          Serial.write(reinterpret_cast<const uint8_t*>(line), n) == static_cast<size_t>(n)) --dumpCount_;
    }
    if (!dumpCount_ && millis() - lastReport_ >= 2000 && Serial.availableForWrite() >= 150) {
      lastReport_ = millis();
      Serial.printf("BATDIAG mv=%u usb_mv=%u charging=%d pwr=%02x ready=%d key=%d saved=%d records=%u uptime_ms=%lu\n",
                    batteryMv(), pmic().getVBUSVoltage(), M5.Power.isCharging(), readByte(pmic(), kPowerConfig),
                    configured_, buttonReady_, saved, history.size(), static_cast<unsigned long>(lastReport_));
    }
  }

  Preferences storage_;
  PowerHistory dump_;
  unsigned dumpCount_ = 0;
  uint32_t lastReport_ = 0, lastKey_ = 0, lastCheck_ = 0, sourceSince_ = 0;
  PowerButton button_;
  UsbMonitor usb_;
  std::optional<bool> source_;
  bool buttonReady_ = false, configured_ = false, sampled_ = false;
};
}  // namespace c152
