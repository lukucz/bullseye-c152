#pragma once

#include <cstdint>
#include <optional>

namespace c152 {
// M5PM1 registers, not the separate M5IOE1 peripheral expander.
constexpr uint8_t kPowerConfig = 0x06;
constexpr uint8_t kHoldConfig = 0x07;
constexpr uint8_t kWakeEnable = 0x18;
constexpr uint8_t kGpioIrqMask = 0x43;
constexpr uint8_t kButtonStatus = 0x48;
constexpr uint8_t kButtonConfig = 0x49;
constexpr uint8_t kButtonConfig2 = 0x4A;
constexpr uint8_t kUnknown = 0xff;
constexpr int kAttempts = 3;

template<class Pmic>
uint8_t readByte(Pmic& pmic, uint8_t reg) {
  uint8_t value;
  return pmic.readRegister(reg, &value, 1) ? value : kUnknown;
}

// Preserve the unrelated bits, especially the CPU and I2C pull-up supplies.
template<class Pmic>
bool setBits(Pmic& pmic, uint8_t reg, uint8_t mask, uint8_t value) {
  for (int attempt = 0; attempt < kAttempts; ++attempt) {
    uint8_t before;
    if (!pmic.readRegister(reg, &before, 1)) continue;
    const uint8_t desired = (before & ~mask) | (value & mask);
    if (before == desired) return true;
    if (!pmic.writeRegister8(reg, desired)) continue;
    uint8_t actual;
    if (pmic.readRegister(reg, &actual, 1) && (actual & mask) == (value & mask)) return true;
  }
  return false;
}

template<class Pmic>
bool prepareL0(Pmic& pmic, std::optional<bool> usb) {
  // Match M5StopWatch-PowerDemo prepare_l0(), including the GPIO0/4 IRQ masks.
  // Try every step even if one register is temporarily unreachable.
  bool ok = setBits(pmic, kWakeEnable, 0x1f, 0);
  ok &= setBits(pmic, kGpioIrqMask, 0x11, 0x11);
  ok &= setBits(pmic, kPowerConfig, usb.has_value() ? 0x09 : 0x08, usb.value_or(false) ? 1 : 0);
  ok &= setBits(pmic, kHoldConfig, 0x7f, 0);
  return ok && usb.has_value();
}

class PowerButton {
public:
  enum class Event { None, Released, Shutdown };
  static constexpr uint32_t kPollMs = 20;
  static constexpr uint32_t kDownloadMs = 4000;
  // 0b10 in DBL_DLY = 500 ms. Allow for polling and PM1 processing after it.
  static constexpr uint32_t kWaitMs = 500 + 3 * kPollMs;

  template<class Pmic>
  bool configure(Pmic& pmic) {
    // Keep hardware double-off available if the ESP32 hangs. Preserve DL_LOCK.
    return setBits(pmic, kButtonConfig2, 0x01, 0) &&
           setBits(pmic, kButtonConfig, 0x79, 0x40 | 0x18 | 0x01);
  }

  Event update(uint32_t now, uint8_t status) {
    const bool down = (status & 1) != 0;
    if (!armed_) {
      armed_ = !down;  // Ignore the key that started the board.
      return Event::None;
    }
    if (down) {
      if (!held_) pressedAt_ = now;
      held_ = true;
      pending_ = false;
    } else if (held_ || (status & 0x80)) {
      // The sticky bit catches a complete press between polls.
      pending_ = !held_ || now - pressedAt_ < kDownloadMs - kPollMs;
      held_ = false;
      releasedAt_ = now;
      if (pending_) return Event::Released;
    } else if (pending_ && now - releasedAt_ >= kWaitMs) {
      pending_ = false;
      return Event::Shutdown;
    }
    return Event::None;
  }

  bool busy(uint32_t now) const {
    // A vanished PM1 after a press must not keep cancelling idle shutdown.
    return (held_ && now - pressedAt_ <= kDownloadMs) ||
           (pending_ && now - releasedAt_ <= kWaitMs + 2 * kPollMs);
  }

private:
  bool armed_ = false, held_ = false, pending_ = false;
  uint32_t pressedAt_ = 0, releasedAt_ = 0;
};

class UsbMonitor {
public:
  void sample(uint32_t now, std::optional<bool> usb) {
    if (!usb) return;
    lastValid_ = now;
    present_ = *usb;
  }
  // Brief bus errors should not start a countdown. A stale VIN flag must expire.
  bool inhibitsIdle(uint32_t now) const { return present_ && now - lastValid_ < 5000; }
private:
  bool present_ = true;
  uint32_t lastValid_ = 0;
};

class TouchActivity {
public:
  bool update(bool down, int x, int y) {
    const int dx = x - x_, dy = y - y_;
    if (down == down_ && (!down || dx * dx + dy * dy < 100)) return false;
    down_ = down;
    x_ = x;
    y_ = y;
    return true;
  }
private:
  bool down_ = false;
  int x_ = 0, y_ = 0;
};
}  // namespace c152
