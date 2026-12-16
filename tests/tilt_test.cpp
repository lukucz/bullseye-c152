#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

#include "../xIMU_xDeck/Tilt.h"

namespace {
constexpr float kRadiansPerDegree = 0.01745329252f;
constexpr float kSampleSeconds = 0.005f;
constexpr Vec3 kLevelGravity{0.0f, 0.0f, 1.0f};

Vec3 gravityAtRoll(float degrees) {
  return {0.0f, std::sin(degrees * kRadiansPerDegree), std::cos(degrees * kRadiansPerDegree)};
}

float estimatedRoll(const Tilt& tilt) {
  const auto gravity = tilt.gravityUp();
  return std::atan2(gravity.y, gravity.z) / kRadiansPerDegree;
}

void sidewaysAcceleration() {
  Tilt tilt;
  assert(tilt.update(kLevelGravity, {}, kSampleSeconds));
  for (int sample = 0; sample < 60; ++sample) {
    // A sideways acceleration can have the same magnitude as gravity.
    assert(tilt.update({0.2f, 0.0f, std::sqrt(0.96f)}, {}, kSampleSeconds));
    assert(tilt.reading().angle < 0.05f);
  }
  for (int sample = 0; sample < 60; ++sample) {
    assert(tilt.update({0.08f, 0.0f, 1.0f}, {}, kSampleSeconds));
    assert(tilt.reading().angle < 0.6f);
  }
}

void rotationWithVibration() {
  Tilt tilt;
  assert(tilt.update(kLevelGravity, {}, kSampleSeconds));
  float roll = 0.0f;
  for (const float rate : {120.0f, -120.0f}) {
    for (int sample = 0; sample < 80; ++sample) {
      roll += rate * kSampleSeconds;
      auto acceleration = gravityAtRoll(roll);
      acceleration.x = sample % 2 == 0 ? 0.17f : -0.17f;
      assert(tilt.update(acceleration, {rate, 0.0f, 0.0f}, kSampleSeconds));
      assert(std::fabs(estimatedRoll(tilt) - roll) < 0.2f);
    }
  }
  assert(tilt.reading().angle < 0.2f);

  for (int sample = 0; sample < 180; ++sample) {
    const float shake = sample % 2 == 0 ? 0.2f : -0.2f;
    assert(tilt.update({shake, 0.0f, 1.0f}, {}, kSampleSeconds));
    assert(tilt.zeroAtStartup() == 0);
  }
  for (int sample = 0; sample < 120; ++sample) {
    assert(tilt.update(kLevelGravity, {}, kSampleSeconds));
  }
  assert(tilt.zeroAtStartup() > 0);
}

void invalidSamplesAndRecovery() {
  Tilt tilt;
  const float nan = std::numeric_limits<float>::quiet_NaN();
  assert(!tilt.update({nan, 0.0f, 1.0f}, {}, kSampleSeconds));
  assert(!tilt.update(kLevelGravity, {}, kSampleSeconds, false));
  assert(!tilt.initialized());
  assert(tilt.update(kLevelGravity, {}, kSampleSeconds));
  assert(!tilt.update(kLevelGravity, {0.0f, nan, 0.0f}, kSampleSeconds));
  assert(!tilt.update(kLevelGravity, {}, nan));

  const auto newGravity = gravityAtRoll(25.0f);
  assert(!tilt.update(newGravity, {}, 0.15f));
  for (int sample = 0; sample < 60; ++sample) {
    assert(tilt.update(newGravity, {}, kSampleSeconds, false));
  }
  assert(std::fabs(estimatedRoll(tilt)) < 0.05f);
  for (int sample = 0; sample < 640; ++sample) {
    assert(tilt.update(newGravity, {}, kSampleSeconds));
    assert(tilt.zeroAtStartup() == 0);
  }
  assert(std::fabs(estimatedRoll(tilt) - 25.0f) < 0.5f);
  assert(tilt.zeroSurface() > 0 && tilt.reading().angle < 0.3f);
}

void upsideDownRecovery() {
  Tilt tilt;
  assert(tilt.update(kLevelGravity, {}, kSampleSeconds));
  const Vec3 invertedGravity{0.0f, 0.0f, -1.0f};
  assert(!tilt.update(invertedGravity, {}, 0.15f));
  for (int sample = 0; sample < 1400; ++sample) {
    assert(tilt.update(invertedGravity, {}, kSampleSeconds));
  }
  assert(tilt.gravityUp().z < -0.999f);
}
}  // namespace

int main() {
  sidewaysAcceleration();
  rotationWithVibration();
  invalidSamplesAndRecovery();
  upsideDownRecovery();
  std::puts("Tilt tests passed.");
}
