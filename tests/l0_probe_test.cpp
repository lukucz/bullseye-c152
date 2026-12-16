#include <cassert>
#include <map>
#include <string>
#include "../diagnostics/C152L0/Probe.h"

namespace {
using namespace l0;
struct Cut {};
struct Memory {
  std::map<std::string, Row> rows;
  bool fail = false;
  bool isKey(const char* key) { return rows.count(key); }
  size_t getBytesLength(const char*) { return sizeof(Row); }
  size_t getBytes(const char* key, Row* r, size_t n) { *r = rows.at(key); return n; }
  size_t putBytes(const char* key, Row* r, size_t n) {
    if (fail) return 0;
    rows[key] = *r;
    return n;
  }
};

struct Bus {
  uint32_t t = 0;
  uint8_t reg[256]{};
  unsigned cuts = 0, cutAt = 1, vbatReads = 0, reconnectAt = 0;
  bool badAdc = false, stuckHold = false;
  Bus() {
    reg[kWake] = 4;
    reg[kPower] = 0x1f;
    reg[kHold] = 0x7f;
    reg[kGpio] = 0x1f;
    reg[kIrq] = 4;
    reg[kSource] = 4;
  }
  uint32_t now() const { return t; }
  void wait(uint32_t delta) { t += delta; }
  bool read(uint8_t addr, uint8_t& value) {
    value = reg[addr];
    return true;
  }
  bool write(uint8_t addr, uint8_t value) {
    if (addr == 0x0c) {
      assert(value == 0xa1 && reg[kSource] == 4);
      if (++cuts == cutAt) throw Cut{};
    } else if (addr == kWake) reg[addr] &= value;
    else if (addr != kHold || !stuckHold) reg[addr] = value;
    return true;
  }
  uint16_t millivolts(uint8_t addr) {
    if (addr == kVin) return (reg[kSource] & 1) ? 5100 : 0;
    assert(addr == kVbat);
    if (++vbatReads == reconnectAt) reg[kSource] = 5;
    return badAdc ? 0 : (vbatReads % 3 == 0 ? 4160 : 4000);
  }
};
using Test = Probe<Bus, Memory>;

void unplugAndRestart() {
  Memory store;
  Bus b;
  b.reg[kSource] = 5;
  Test p(b, store);
  p.begin(1);
  b.t = UINT32_MAX-4000;
  p.tick();
  assert(b.cuts == 0 && b.reg[kPower] == 0x17);
  b.reg[kSource] = 4;
  p.tick();
  assert(b.reg[kPower] == 0x16 && b.reg[kHold] == 0 && b.reg[kGpio] == 0 && b.reg[kIrq] == 0x15);
  b.wait(kBatteryMs-1);
  p.tick();
  assert(!b.cuts);
  b.wait(1);
  try { p.tick(); assert(false); } catch (Cut&) {}
  assert(b.cuts == 1);
  Bus second;
  Test again(second, store);
  again.begin(1);
  assert(again.history.size == 4);
  auto* rows = again.history.rows;
  assert(rows[1].event == Event::Unplug && rows[2].event == Event::Off && rows[3].event == Event::Boot);
  assert(rows[2].ready == 1 && rows[2].count == 9 && rows[2].mv == 4000 && rows[2].high == 4160);
  assert(rows[3].wake == 4 && second.reg[kWake] == 0);
  second.wait(kBatteryMs);
  try { again.tick(); assert(false); } catch (Cut&) {}
  assert(second.cuts == 1);
}

void reconnectDuringSample() {
  Memory store;
  Bus b;
  Test p(b, store);
  p.begin(1);
  b.reconnectAt = 4;
  b.wait(kBatteryMs);
  p.tick();
  assert(b.cuts == 0 && b.reg[kPower] == 0x17);
  assert(p.history.rows[1].event == Event::Cancelled);
}

void failureAndRetention() {
  Memory store;
  Bus b;
  b.cutAt = 0;
  b.badAdc = b.stuckHold = true;
  Test p(b, store);
  p.begin(1);
  b.wait(kBatteryMs);
  p.tick();
  assert(b.cuts == 3 && p.history.rows[4].event == Event::Failed);
  assert(p.history.rows[1].ready == 0 && p.history.rows[1].mv == 0);
  b.wait(kBatteryMs);
  p.tick();
  assert(b.cuts == 6 && p.history.size == 5);
  for (int i = 0; i < 30; ++i) p.history.append(store, {});
  History restored;
  restored.load(store);
  assert(restored.size == 24 && restored.rows[0].number == 12 && restored.rows[23].number == 35);
  store.fail = true;
  restored.append(store, {});
  assert(!restored.saved);
}
}  // namespace

int main() {
  unplugAndRestart();
  reconnectDuringSample();
  failureAndRetention();
  std::puts("C152 standalone L0 tests passed.");
}
