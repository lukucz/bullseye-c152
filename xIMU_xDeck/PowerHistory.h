#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>

#include "C152Power.h"

namespace c152 {
enum class Event : uint8_t {
  Start, BatterySample, UsbIn, UsbOut, Key, OffButton, OffMenu, OffIdle, Failed, Cancelled
};

inline const char* eventName(Event event) {
  switch (event) {
    case Event::Start: return "start";
    case Event::BatterySample: return "battery";
    case Event::UsbIn: return "usb_in";
    case Event::UsbOut: return "usb_out";
    case Event::Key: return "key";
    case Event::OffButton: return "off_button";
    case Event::OffMenu: return "off_menu";
    case Event::OffIdle: return "off_idle";
    case Event::Failed: return "failed";
    case Event::Cancelled: return "cancelled";
  }
  return "unknown";
}

// Each slot is a separate, versioned NVS blob. The sequence number is part of
// the same commit, so a power cut cannot leave a separate head index out of sync.
struct PowerRecord {
  uint32_t number = 0;
  uint32_t uptimeMs = 0;
  uint16_t batteryMv = 0, vinMv = 0;
  Event event = Event::Start;
  uint8_t usb = kUnknown, wake = 0, reset = 0;
  uint8_t config = kUnknown, hold = kUnknown, wakeEnable = kUnknown, irqMask = kUnknown;
  uint8_t attempt = 0, prepared = kUnknown, buttonConfig = kUnknown, buttonConfig2 = kUnknown;
};
static_assert(sizeof(PowerRecord) == 24);

class PowerHistory {
public:
  static constexpr unsigned kCapacity = 30;

  template<class Storage>
  void load(Storage& storage) {
    count_ = 0;
    for (unsigned slot = 0; slot < kCapacity; ++slot) {
      char key[12];
      slotName(key, slot);
      PowerRecord row{};
      if (!storage.isKey(key) || storage.getBytesLength(key) != sizeof(row) ||
          storage.getBytes(key, &row, sizeof(row)) != sizeof(row) ||
          !row.number || row.number % kCapacity != slot || row.event > Event::Cancelled) continue;
      rows_[count_++] = row;
    }
    std::sort(rows_.begin(), rows_.begin() + count_,
              [](const auto& a, const auto& b) { return a.number > b.number; });
  }

  template<class Storage>
  bool append(Storage& storage, PowerRecord row) {
    row.number = count_ ? rows_[0].number + 1 : 1;
    char key[12];
    slotName(key, row.number % kCapacity);
    if (count_ < kCapacity) ++count_;
    for (unsigned i = count_ - 1; i > 0; --i) rows_[i] = rows_[i-1];
    rows_[0] = row;
    return storage.putBytes(key, &row, sizeof(row)) == sizeof(row);
  }

  unsigned size() const { return count_; }
  const PowerRecord& operator[](unsigned index) const { return rows_[index]; }

private:
  static void slotName(char (&key)[12], unsigned slot) {
    std::snprintf(key, sizeof(key), "v1_%02u", slot);
  }
  std::array<PowerRecord, kCapacity> rows_{};
  unsigned count_ = 0;
};
}  // namespace c152
