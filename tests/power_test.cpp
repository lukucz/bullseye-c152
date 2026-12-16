#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../xIMU_xDeck/PowerHistory.h"

namespace {
using namespace c152;

struct FakeChip {
  uint8_t regs[256]{};
  int droppedWrites = 0, writeCount = 0, missedReads = 0;
  bool readRegister(uint8_t reg, uint8_t* result, int) {
    if (missedReads > 0) { --missedReads; return false; }
    *result = regs[reg];
    return true;
  }
  bool writeRegister8(uint8_t reg, uint8_t value) {
    ++writeCount;
    if (droppedWrites > 0) --droppedWrites;
    else regs[reg] = value;
    return true;  // Acknowledged, possibly ignored.
  }
};

struct FakeStorage {
  std::map<std::string, std::vector<uint8_t>> data;
  bool fail = false;
  bool isKey(const char* key) { return data.count(key); }
  size_t getBytesLength(const char* key) { return data.at(key).size(); }
  size_t getBytes(const char* key, void* dest, size_t size) {
    std::memcpy(dest, data.at(key).data(), size);
    return size;
  }
  size_t putBytes(const char* key, const void* src, size_t size) {
    if (fail) return 0;
    const auto* start = static_cast<const uint8_t*>(src);
    data[key].assign(start, start + size);
    return size;
  }
};

void prepareAndVerify() {
  FakeChip chip;
  chip.regs[kPowerConfig] = 0x1f;
  chip.regs[kHoldConfig] = 0x7f;
  chip.regs[kWakeEnable] = 0x1f;
  chip.regs[kGpioIrqMask] = 0x04;
  chip.droppedWrites = 2;
  assert(prepareL0(chip, false));
  assert(chip.regs[kPowerConfig] == 0x16 && chip.regs[kHoldConfig] == 0);
  assert(chip.regs[kWakeEnable] == 0 && chip.regs[kGpioIrqMask] == 0x15);
  assert(chip.writeCount == 6);
  chip.missedReads = 2;
  assert(prepareL0(chip, true) && chip.regs[kPowerConfig] == 0x17);
  assert(!prepareL0(chip, std::nullopt) && chip.regs[kPowerConfig] == 0x17);
  chip.droppedWrites = 3;
  chip.regs[kHoldConfig] = 0x60;
  assert(!prepareL0(chip, false));
  assert(chip.regs[kPowerConfig] == 0x17 && chip.regs[kHoldConfig] == 0);
  chip.regs[kButtonConfig] = 0xaa;
  chip.regs[kButtonConfig2] = 1;
  assert(PowerButton{}.configure(chip));
  assert(chip.regs[kButtonConfig] == 0xdb && chip.regs[kButtonConfig2] == 0);
}

void buttonTiming() {
  using Key = PowerButton::Event;
  PowerButton key;
  assert(key.update(0, 0x81) == Key::None);
  assert(key.update(20, 0x80) == Key::None);
  assert(key.update(50, 0x81) == Key::None);
  assert(key.update(100, 0) == Key::Released);
  assert(key.update(599, 0) == Key::None);
  assert(key.update(600, 0x81) == Key::None);
  assert(key.update(680, 1) == Key::None);
  assert(key.update(700, 0) == Key::Released);
  assert(key.update(700 + key.kWaitMs - 1, 0) == Key::None);
  assert(key.update(700 + key.kWaitMs, 0) == Key::Shutdown);
  assert(key.update(1300, 0) == Key::None);
  key.update(1400, 1);
  assert(key.update(5400, 0) == Key::None);
  assert(!key.busy(5400));
  assert(key.update(UINT32_MAX - 100, 0x80) == Key::Released);
  assert(key.update(460, 0) == Key::Shutdown);
  key.update(600, 1);
  assert(!key.busy(5000));
}

void staleInputs() {
  UsbMonitor usb;
  usb.sample(100, true);
  usb.sample(200, std::nullopt);
  assert(usb.inhibitsIdle(5099));
  assert(!usb.inhibitsIdle(5100));
  usb.sample(5500, false);
  assert(!usb.inhibitsIdle(5501));
  usb.sample(UINT32_MAX - 10, true);
  assert(usb.inhibitsIdle(100));
  TouchActivity touch;
  assert(touch.update(true, 10, 10));
  assert(!touch.update(true, 11, 12));
  assert(touch.update(true, 20, 10));
  assert(touch.update(false, 0, 0));
  assert(!touch.update(false, 0, 0));
}

void persistence() {
  FakeStorage storage;
  PowerHistory log;
  log.load(storage);
  for (unsigned i = 1; i <= 42; ++i) {
    PowerRecord row{};
    row.event = i % 2 ? Event::Start : Event::OffMenu;
    row.batteryMv = 4100 - i;
    assert(log.append(storage, row));
  }
  assert(storage.data.size() == log.kCapacity);
  PowerHistory restored;
  restored.load(storage);
  assert(restored.size() == log.kCapacity);
  for (unsigned i = 0; i < restored.size(); ++i) {
    assert(restored[i].number == 42 - i && restored[i].batteryMv == 4058 + i);
  }
  storage.fail = true;
  assert(!restored.append(storage, {}));
  assert(restored[0].number == 43);
  restored.load(storage);
  assert(restored[0].number == 42);
  storage.data["v1_12"].resize(3);
  restored.load(storage);
  assert(restored.size() == log.kCapacity - 1 && restored[0].number == 41);
}
}

int main() {
  prepareAndVerify();
  buttonTiming();
  staleInputs();
  persistence();
  std::puts("Power tests passed.");
}
