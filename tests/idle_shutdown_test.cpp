#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

#include "../xIMU_xDeck/IdleShutdown.h"

namespace {
constexpr Quaternion kStill{};

Quaternion turn(float degrees) {
  const float halfRadians = degrees * 0.00872664626f;
  return {std::cos(halfRadians), {0.0f, 0.0f, std::sin(halfRadians)}};
}

void countdownTiming() {
  IdleShutdown shutdown;
  constexpr auto warningStart = IdleShutdown::kShutdownDelayMs - IdleShutdown::kCountdownMs - IdleShutdown::kWarningMs;
  assert(shutdown.update(0, &kStill, false) == IdleShutdown::kInactive);
  assert(shutdown.update(warningStart - 1, &kStill, false) == IdleShutdown::kInactive);
  assert(shutdown.update(warningStart, &kStill, false) == IdleShutdown::kWarning);
  assert(shutdown.update(169999, &kStill, false) == IdleShutdown::kWarning);
  for (int seconds = 10; seconds >= 1; --seconds) {
    const uint32_t start = IdleShutdown::kShutdownDelayMs - seconds * 1000;
    assert(shutdown.update(start, &kStill, false) == seconds);
    assert(shutdown.update(start + 999, &kStill, false) == seconds);
  }
  assert(shutdown.update(180000, &kStill, false) == 0);
  shutdown.reset();
  assert(shutdown.update(181000, &kStill, false) == IdleShutdown::kInactive);
}

void movementAndInteraction() {
  IdleShutdown shutdown;
  const auto smallTurn = turn(2.9f);
  const auto largerTurn = turn(3.1f);
  const Quaternion negated{-smallTurn.w, smallTurn.v * -1.0f};
  shutdown.update(0, &kStill, false);
  assert(shutdown.update(170000, &smallTurn, false) == 10);
  assert(shutdown.update(171000, &negated, false) == 9);
  assert(shutdown.update(172000, &largerTurn, false) == IdleShutdown::kInactive);
  assert(shutdown.update(342000, &largerTurn, false) == 10);
  assert(shutdown.update(343000, &largerTurn, true) == IdleShutdown::kInactive);
  assert(shutdown.update(512999, &largerTurn, false) == IdleShutdown::kWarning);
  assert(shutdown.update(513000, &largerTurn, false) == 10);
  assert(shutdown.update(523000, &largerTurn, true) == IdleShutdown::kInactive);
  assert(shutdown.update(523005, &largerTurn, true) == IdleShutdown::kInactive);
  assert(shutdown.update(693005, &largerTurn, false) == 10);
}

void warningCancellation() {
  IdleShutdown shutdown;
  const auto moved = turn(4.0f);
  shutdown.update(0, &kStill, false);
  assert(shutdown.update(169500, &kStill, false) == IdleShutdown::kWarning);
  assert(shutdown.update(169600, &moved, false) == IdleShutdown::kInactive);
  assert(shutdown.update(170000, &moved, false) == IdleShutdown::kInactive);
  assert(shutdown.update(339100, &moved, false) == IdleShutdown::kWarning);
  assert(shutdown.update(339200, &moved, true) == IdleShutdown::kInactive);
  assert(shutdown.update(339600, &moved, false) == IdleShutdown::kInactive);
}

void rolloverAndMissingMeasurements() {
  IdleShutdown shutdown;
  constexpr uint32_t start = std::numeric_limits<uint32_t>::max() - 150000;
  shutdown.update(start, &kStill, false);
  assert(shutdown.update(start + 170000u, &kStill, false) == 10);
  assert(shutdown.update(start + 179000u, &kStill, false) == 1);
  assert(shutdown.update(start + 179500u, nullptr, false) == 1);
  assert(shutdown.update(start + 180000u, nullptr, false) == 0);
  shutdown.reset();
  assert(shutdown.update(0, nullptr, false) == IdleShutdown::kInactive);
  assert(shutdown.update(170000, nullptr, false) == 10);
  assert(shutdown.update(171000, &kStill, false) == 9);
  assert(shutdown.update(172000, nullptr, true) == IdleShutdown::kInactive);
  assert(shutdown.update(352000, nullptr, false) == 0);
}

void driftAndSensorRecovery() {
  IdleShutdown shutdown;
  for (uint32_t t = 0; t <= 180000; t += 100) {
    const auto pose = turn(t * 0.0001f);  // 0.1 deg/s drift, with intermittent dropouts.
    const int step = shutdown.update(t, t % 30000 < 600 ? nullptr : &pose, false);
    if (t == 180000) assert(step == 0);
  }
  shutdown.reset();
  shutdown.update(0, &kStill, false);
  assert(shutdown.update(170000, nullptr, false) == 10);
  const auto moved = turn(5.0f);
  assert(shutdown.update(171000, &moved, false) == IdleShutdown::kInactive);
  // A gradual real tilt is still detected even if it takes longer than the yaw window.
  shutdown.reset();
  for (uint32_t t = 0; t <= 180000; t += 100) {
    auto pose = turn(t * 0.00002f);
    pose.v.x = pose.v.z;
    pose.v.z = 0;
    assert(shutdown.update(t, &pose, false) == IdleShutdown::kInactive);
  }
}

void usbInhibitsAndRestartsCountdown() {
  IdleShutdown shutdown;
  constexpr auto delay = IdleShutdown::kShutdownDelayMs;
  assert(shutdown.update(0, &kStill, false, true) == IdleShutdown::kInactive);
  assert(shutdown.update(delay, &kStill, false, true) == IdleShutdown::kInactive);

  constexpr auto unplugged = delay + 1000;
  assert(shutdown.update(unplugged, &kStill, false, false) == IdleShutdown::kInactive);
  assert(shutdown.update(unplugged + delay - 10000, &kStill, false, false) == 10);
  assert(shutdown.update(unplugged + delay - 1000, &kStill, false, true) == IdleShutdown::kInactive);

  constexpr auto unpluggedAgain = unplugged + delay;
  assert(shutdown.update(unpluggedAgain, &kStill, false, false) == IdleShutdown::kInactive);
  assert(shutdown.update(unpluggedAgain + delay - 1000, &kStill, false, false) == 1);
  assert(shutdown.update(unpluggedAgain + delay, &kStill, false, false) == 0);
}
}  // namespace

int main() {
  countdownTiming();
  movementAndInteraction();
  warningCancellation();
  rolloverAndMissingMeasurements();
  driftAndSensorRecovery();
  usbInhibitsAndRestartsCountdown();
  std::puts("Idle shutdown tests passed.");
}
