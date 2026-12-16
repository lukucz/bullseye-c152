#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>

namespace l0 {
constexpr uint32_t kBatteryMs = 8000;
constexpr uint8_t kAddress = 0x6e;
constexpr uint8_t kSource = 0x04, kWake = 0x05, kPower = 0x06, kHold = 0x07;
constexpr uint8_t kGpio = 0x18, kIrq = 0x43, kVbat = 0x22, kVin = 0x24;
constexpr uint8_t kUnknown = 0xff;
enum class Supply : uint8_t { Unknown, Battery, External };
enum class Event : uint8_t { Boot, Unplug, Plug, Off, Failed, Cancelled };

struct Row {
  uint32_t number = 0, ms = 0;
  uint16_t mv = 0, low = 0, high = 0, vin = 0;
  Event event = Event::Boot;
  uint8_t wake = kUnknown, source = kUnknown, power = kUnknown, hold = kUnknown;
  uint8_t gpio = kUnknown, irq = kUnknown, attempt = 0, ready = kUnknown, count = 0;
  uint8_t reset = 0, reserved = 0;
};
static_assert(sizeof(Row) == 28);

// Each slot is committed independently. No global pointer to advance after a cut.
struct History {
  static constexpr unsigned capacity = 24;
  Row rows[capacity]{};
  unsigned size = 0;
  bool saved = true;

  template<class Storage>
  void load(Storage& store) {
    size = 0;
    for (unsigned i = 0; i < capacity; ++i) {
      Row r;
      char key[8];
      std::snprintf(key, sizeof(key), "r%02u", i);
      if (store.isKey(key) && store.getBytesLength(key) == sizeof(r) &&
          store.getBytes(key, &r, sizeof(r)) == sizeof(r) && r.number &&
          r.number % capacity == i && r.event <= Event::Cancelled) rows[size++] = r;
    }
    std::sort(rows, rows + size, [](const Row& a, const Row& b) { return a.number < b.number; });
  }

  template<class Storage>
  void append(Storage& store, Row r) {
    r.number = size ? rows[size-1].number + 1 : 1;
    if (size == capacity) {
      std::move(rows + 1, rows + size, rows);
      --size;
    }
    rows[size++] = r;
    char key[8];
    std::snprintf(key, sizeof(key), "r%02u", unsigned(r.number % capacity));
    if (store.putBytes(key, &r, sizeof(r)) != sizeof(r)) saved = false;
  }
};

inline Supply supply(uint8_t src, uint16_t vin) {
  // VIN includes residual voltage for a short time after unplugging.
  if (vin >= 4000 || (src != kUnknown && (src & 3))) return Supply::External;
  if (src != kUnknown && (src & 4)) return Supply::Battery;
  return Supply::Unknown;
}

template<class Bus, class Storage>
class Probe {
  Bus& bus;
  Storage& store;
  uint32_t since = 0;
  uint8_t wake = kUnknown, reason = 0;
  bool failed = false;

  bool masked(uint8_t address, uint8_t mask, uint8_t value) {
    for (int i = 0; i < 3; ++i) {
      uint8_t current;
      if (!bus.read(address, current)) continue;
      const uint8_t next = (current & ~mask) | (value & mask);
      if (current == next) return true;
      if (bus.write(address, next) && bus.read(address, current) &&
          (current & mask) == (value & mask)) return true;
    }
    return false;
  }

  // Leave the CPU supply and I2C pull-ups on until the final SYS_CMD.
  bool prepare(bool external) {
    bool ok = masked(kGpio, 0x1f, 0);
    ok &= masked(kIrq, 0x11, 0x11);
    ok &= masked(kHold, 0x7f, 0);
    ok &= masked(kPower, 0x09, external ? 1 : 0);
    return ok;
  }

  Supply inputs(Row& r) {
    r.source = kUnknown;
    bus.read(kSource, r.source);
    r.vin = bus.millivolts(kVin);
    return supply(r.source, r.vin);
  }

  void log(Row r, Event event) {
    r.event = event;
    r.ms = bus.now();
    r.wake = wake;
    r.reset = reason;
    bus.read(kPower, r.power);
    bus.read(kHold, r.hold);
    bus.read(kGpio, r.gpio);
    bus.read(kIrq, r.irq);
    if (event != Event::Off) {
      r.low = r.high = r.mv = bus.millivolts(kVbat);
      r.count = r.mv ? 1 : 0;
    }
    history.append(store, r);
  }

  void sample(Row& r) {
    uint16_t data[9];
    for (unsigned i = 0; i < 9; ++i) {
      if (i) bus.wait(40);
      const uint16_t mv = bus.millivolts(kVbat);
      if (mv) data[r.count++] = mv;
    }
    if (r.count) {
      std::sort(data, data + r.count);
      r.low = data[0];
      r.high = data[r.count-1];
      if (r.count >= 5) r.mv = data[r.count/2];
    }
  }

  void cancel() {
    Row current;
    const Supply source = inputs(current);
    if (source == Supply::External) prepare(true);
    log(current, Event::Cancelled);
    state = Supply::Unknown;
    ready = false;
    since = bus.now();
  }

  void shutdown() {
    for (unsigned i = 1; i <= 3; ++i) {
      Row r;
      if (inputs(r) != Supply::Battery) return cancel();
      r.ready = prepare(false);
      r.attempt = i;
      sample(r);
      if (inputs(r) != Supply::Battery) return cancel();
      // Commit the request before the PM1 can remove CPU power.
      if (!failed) log(r, Event::Off);
      Row check;
      if (inputs(check) != Supply::Battery) return cancel();
      bus.write(0x0c, 0xa1);
      bus.wait(600);  // No bus traffic while PM1 is cutting power.
    }
    Row r;
    inputs(r);
    if (!failed) log(r, Event::Failed);
    // Keep retrying without wearing out flash or evicting the first failure.
    failed = true;
    since = bus.now();
  }

public:
  History history;
  Supply state = Supply::Unknown;
  bool ready = false;

  Probe(Bus& b, Storage& s) : bus(b), store(s) {}

  void begin(uint8_t reset) {
    reason = reset;
    history.load(store);
    bus.read(kWake, wake);
    Row r;
    state = inputs(r);
    log(r, Event::Boot);
    if (wake != kUnknown) bus.write(kWake, uint8_t(~wake & 0x7f));
    since = bus.now();
    tick();
  }

  void tick() {
    Row r;
    const Supply source = inputs(r);
    if (source == Supply::Unknown) return;
    const bool changed = source != state;
    if (changed) {
      since = bus.now();
      state = source;
      failed = false;
    }
    if (changed || !ready) ready = prepare(state == Supply::External);
    if (changed) log(r, state == Supply::Battery ? Event::Unplug : Event::Plug);
    if (state == Supply::Battery && bus.now() - since >= kBatteryMs) shutdown();
  }
};
}  // namespace l0
