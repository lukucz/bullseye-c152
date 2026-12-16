#pragma once

#include <cmath>
#include <cstdint>

#include "Tilt.h"

class IdleShutdown {
public:
  static constexpr int kInactive = -1;
  static constexpr int kWarning = -2;
  static constexpr uint32_t kShutdownDelayMs = 3 * 60 * 1000;
  static constexpr uint32_t kCountdownMs = 10 * 1000;
  static constexpr uint32_t kWarningMs = 650;

  void reset() { tracking_ = false; }

  int update(uint32_t now, const Quaternion* orientation, bool interaction, bool usbConnected = false) {
    if (usbConnected) {
      reset();
      return kInactive;
    }
    // Missing samples cannot establish motion. Keep counting even with a failed IMU.
    if (!tracking_ || interaction || (orientation && havePose_ && moved(now, *orientation))) {
      lastActivity_ = now;
      tracking_ = true;
      havePose_ = false;
    }
    if (orientation && !havePose_) {
      gravity_ = orientation->inverseRotate({0, 0, 1});
      recent_ = previous_ = *orientation;
      windowStart_ = now;
      havePose_ = true;
    }
    const uint32_t elapsed = now - lastActivity_;
    if (elapsed >= kShutdownDelayMs) return 0;
    const uint32_t remaining = kShutdownDelayMs - elapsed;
    if (remaining > kCountdownMs) return remaining <= kCountdownMs + kWarningMs ? kWarning : kInactive;
    return static_cast<int>((remaining + 999) / 1000);
  }

private:
  static bool turned(const Quaternion& reference, const Quaternion& orientation) {
    constexpr float minAlignment = 0.9996573f;  // cos(3 degrees / 2)
    const float alignment = reference.w * orientation.w + reference.v.dot(orientation.v);
    // A quaternion and its negation describe the same orientation.
    return std::fabs(alignment) < minAlignment;
  }

  bool moved(uint32_t now, const Quaternion& orientation) {
    // Always count a tilt relative to gravity. Check rotation about gravity over
    // overlapping short windows so a slow yaw drift cannot keep restarting the timer.
    if (gravity_.dot(orientation.inverseRotate({0, 0, 1})) < 0.9986295f ||
        turned(previous_, orientation) || turned(recent_, orientation)) return true;
    if (now - windowStart_ >= 5000) {
      previous_ = recent_;
      recent_ = orientation;
      windowStart_ = now;
    }
    return false;
  }

  Vec3 gravity_{};
  Quaternion recent_{}, previous_{};
  uint32_t windowStart_ = 0;
  bool havePose_ = false;
  uint32_t lastActivity_ = 0;
  bool tracking_ = false;
};
