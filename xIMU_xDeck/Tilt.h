#pragma once

#include <algorithm>
#include <array>
#include <cmath>

struct Vec3 {
  float x, y, z;

  Vec3 operator+(Vec3 other) const { return {x + other.x, y + other.y, z + other.z}; }
  Vec3 operator-(Vec3 other) const { return {x - other.x, y - other.y, z - other.z}; }
  Vec3 operator*(float scale) const { return {x * scale, y * scale, z * scale}; }
  float dot(Vec3 other) const { return x * other.x + y * other.y + z * other.z; }
  Vec3 cross(Vec3 other) const {
    return {y * other.z - z * other.y, z * other.x - x * other.z, x * other.y - y * other.x};
  }
  float lengthSquared() const { return x * x + y * y + z * z; }
  float length() const { return std::sqrt(lengthSquared()); }
};

struct Quaternion {
  float w = 1.0f;
  Vec3 v = {};

  Quaternion normalized() const {
    const float scale = 1.0f / std::sqrt(w * w + v.x * v.x + v.y * v.y + v.z * v.z);
    return {w * scale, v * scale};
  }

  Vec3 rotate(Vec3 point) const {
    const Vec3 twiceCross = v.cross(point) * 2.0f;
    return point + twiceCross * w + v.cross(twiceCross);
  }
  Vec3 inverseRotate(Vec3 point) const { return Quaternion{w, v * -1.0f}.rotate(point); }
};

struct TiltReading {
  float angle;
  float x;
  float y;
};

class AngleReadout {
public:
  void reset() { step_ = 0; }

  int update(float degrees, int stepTenths) {
    const float tenths = degrees * 10.0f;
    // Keep the displayed value beyond the rounding boundary to avoid flicker.
    if (stepTenths > 1 && std::fabs(tenths) <= 0.5f * stepTenths) {
      shown_ = 0;
    } else if (stepTenths == 1 || step_ != stepTenths || std::fabs(tenths - shown_) > 0.75f * stepTenths) {
      shown_ = static_cast<int>(std::lround(tenths / stepTenths)) * stepTenths;
    }
    step_ = stepTenths;
    return shown_;
  }

private:
  int shown_ = 0;
  int step_ = 0;
};

class Tilt {
public:
  bool initialized() const { return initialized_; }
  bool hasSurfaceZero() const { return surfaceZero_; }
  Quaternion orientation() const { return orientation_; }
  Vec3 gravityUp() const { return orientation_.inverseRotate(kUp); }

  bool update(Vec3 accel, Vec3 gyro, float dt, bool accelerationFresh = true) {
    const float acceleration = accelerationFresh ? accel.length() : 0.0f;
    const float gyroLength = gyro.length();
    if (!std::isfinite(acceleration) || !std::isfinite(gyroLength) ||
        (initialized_ && !(dt > 0.0f && dt <= 0.1f))) {
      referenceCount_ = 0;
      stillSeconds_ = 0.0f;
      return false;
    }
    if (!initialized_) {
      if (std::fabs(acceleration - 1.0f) > 0.15f) return false;
      const Vec3 up = accel * (1.0f / acceleration);
      // Start with the measured gravity direction and an arbitrary heading.
      orientation_ = up.z < -0.999999f
          ? Quaternion{0.0f, {1.0f, 0.0f, 0.0f}}
          : Quaternion{1.0f + up.z, up.cross(kUp)}.normalized();
      initialized_ = true;
      if (targetOffsetActive()) setLevelReference();
      return true;
    }

    const bool nearlyStationary = gyroLength < 1.0f && std::fabs(acceleration - 1.0f) < 0.05f;
    if (nearlyStationary) {
      if (stillSeconds_ == 0.0f || (accel - stillAcceleration_).lengthSquared() > kStillAccelerationSpanSquared) {
        stillAcceleration_ = accel;
        stillSeconds_ = 0.0f;
      }
      stillSeconds_ += dt;
      if (stillSeconds_ >= kSettledSeconds) {
        gyroBias_ = gyroBias_ + (gyro - gyroBias_) * (dt / (2.0f + dt));
      }
    } else {
      stillSeconds_ = 0.0f;
    }

    Vec3 angularVelocity = (gyro - gyroBias_) * kRadiansPerDegree;
    bool referenceStill = false;
    const float magnitudeWeight = 1.0f - std::fabs(acceleration - 1.0f) / 0.15f;
    if (magnitudeWeight > 0.0f) {
      const Vec3 measuredUp = accel * (1.0f / acceleration);
      const Vec3 estimatedUp = gravityUp();
      // Predict gravity in the sensor frame so real rotation does not look like a shove.
      const Vec3 predictedUp = estimatedUp + estimatedUp.cross(angularVelocity) * dt;
      const float disagreement = (measuredUp - predictedUp).lengthSquared();
      const bool settled = stillSeconds_ >= kSettledSeconds;
      const float directionWeight = settled ? 1.0f : std::clamp(
          (kGravityRejectionSquared - disagreement) / (kGravityRejectionSquared - kGravityAgreementSquared),
          0.0f, 1.0f);
      const float gain = settled ? 2.0f : 0.65f;
      Vec3 correction = measuredUp.cross(predictedUp);
      if (settled && disagreement > 3.99999f) {
        // Antiparallel gravity vectors have a zero cross product. Start recovery on a perpendicular axis.
        const Vec3 axis = std::fabs(estimatedUp.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        correction = estimatedUp.cross(axis);
      }
      angularVelocity = angularVelocity + correction * (gain * magnitudeWeight * directionWeight);
      referenceStill = stillSeconds_ >= 0.05f && disagreement <= kGravityAgreementSquared;
    }

    const Vec3 halfStep = angularVelocity * (0.5f * dt);
    const auto& q = orientation_;
    const float dot = q.v.x * halfStep.x + q.v.y * halfStep.y + q.v.z * halfStep.z;
    orientation_ = Quaternion{q.w - dot, q.v + halfStep * q.w + q.v.cross(halfStep)}.normalized();

    referenceHistory_[referenceNext_] = {orientation_.rotate(kUp), referenceStill};
    referenceNext_ = (referenceNext_ + 1) % referenceHistory_.size();
    if (referenceCount_ < referenceHistory_.size()) ++referenceCount_;
    return true;
  }

  unsigned zeroAtStartup() {
    constexpr float stillTime = 0.55f;
    constexpr float minLevelZ = 0.9986295f;  // cos(3 degrees)
    const auto latest = (referenceNext_ + referenceHistory_.size() - 1) % referenceHistory_.size();
    if (!initialized_ || surfaceZero_ || targetOffsetActive() || stillSeconds_ < stillTime ||
        referenceCount_ == 0 || !referenceHistory_[latest].still ||
        std::fabs(orientation_.rotate(kUp).z) < minLevelZ) {
      return 0;
    }
    return zeroSurface();
  }

  unsigned zeroSurface() {
    const Vec3 currentNormal = orientation_.rotate(kUp);
    Vec3 sum{};
    unsigned used = 0;
    auto index = referenceNext_;
    for (std::size_t i = 0; i < referenceCount_; ++i) {
      index = (index + referenceHistory_.size() - 1) % referenceHistory_.size();
      const auto& sample = referenceHistory_[index];
      // Stop when the history reaches a different pose. A button tap can
      // briefly unsettle the IMU without actually changing the surface normal.
      if ((sample.normal - currentNormal).lengthSquared() > kReferenceMaxOffsetSquared) break;
      if (sample.still) {
        sum = sum + sample.normal;
        ++used;
      }
    }
    horizontalSlope_ = 0.0f;
    verticalSlope_ = 0.0f;
    setReference(used == 0 ? currentNormal : sum * (1.0f / sum.length()));
    surfaceZero_ = true;
    return used == 0 ? 1 : used;
  }

  void setTargetAngles(float horizontalDegrees, float verticalDegrees) {
    const bool hadOffset = targetOffsetActive();
    horizontalSlope_ = std::tan(horizontalDegrees * kRadiansPerDegree);
    verticalSlope_ = std::tan(verticalDegrees * kRadiansPerDegree);
    if (!initialized_) return;
    if (!surfaceZero_ && !hadOffset && targetOffsetActive()) setLevelReference();
    else updateTargetNormal();
  }

  TiltReading reading() const {
    const bool fixedTarget = surfaceZero_ || targetOffsetActive();
    Vec3 target = orientation_.inverseRotate(fixedTarget ? targetNormal_ : kUp);
    if (!fixedTarget && target.z < 0.0f) target = target * -1.0f;
    const float lateral = std::hypot(target.x, target.y);
    const float angle = std::atan2(lateral, target.z) / kRadiansPerDegree;
    if (lateral < 0.00001f) return {angle, angle, 0.0f};
    return {angle, angle * target.x / lateral, angle * target.y / lateral};
  }

private:
  bool targetOffsetActive() const { return horizontalSlope_ != 0.0f || verticalSlope_ != 0.0f; }

  void setLevelReference() {
    setReference(orientation_.rotate(kUp).z < 0.0f ? kUp * -1.0f : kUp);
  }

  void setReference(Vec3 normal) {
    referenceNormal_ = normal;
    // Align the surface coordinates to the C152 screen. Use screen up to
    // recover screen right if the device is on edge when setting a level target.
    const Vec3 screenRight = orientation_.rotate({0.0f, 1.0f, 0.0f});
    const Vec3 screenUp = orientation_.rotate({-1.0f, 0.0f, 0.0f});
    const Vec3 projectedRight = screenRight - normal * screenRight.dot(normal);
    const Vec3 right = projectedRight.lengthSquared() > 0.25f ? projectedRight : screenUp.cross(normal);
    referenceRight_ = right * (1.0f / right.length());
    updateTargetNormal();
  }

  void updateTargetNormal() {
    const Vec3 up = referenceNormal_.cross(referenceRight_);
    const Vec3 normal = referenceNormal_ + referenceRight_ * horizontalSlope_ + up * verticalSlope_;
    targetNormal_ = normal * (1.0f / normal.length());
  }

  static constexpr float kRadiansPerDegree = 0.01745329252f;
  static constexpr Vec3 kUp = {0.0f, 0.0f, 1.0f};
  static constexpr float kSettledSeconds = 0.8f;
  static constexpr float kStillAccelerationSpanSquared = 0.025f * 0.025f;
  static constexpr float kGravityAgreementSquared = 0.026f * 0.026f;  // About 1.5 degrees.
  static constexpr float kGravityRejectionSquared = 0.105f * 0.105f;  // About 6 degrees.
  static constexpr float kReferenceMaxOffset = 0.25f * kRadiansPerDegree;
  static constexpr float kReferenceMaxOffsetSquared = kReferenceMaxOffset * kReferenceMaxOffset;
  struct ReferenceSample {
    Vec3 normal;
    bool still;
  };

  Quaternion orientation_;
  Vec3 referenceNormal_ = kUp;
  Vec3 referenceRight_ = {0.0f, 1.0f, 0.0f};
  Vec3 targetNormal_ = kUp;
  float horizontalSlope_ = 0.0f;
  float verticalSlope_ = 0.0f;
  Vec3 gyroBias_ = {};
  Vec3 stillAcceleration_ = {};
  std::array<ReferenceSample, 100> referenceHistory_{};
  std::size_t referenceNext_ = 0;
  std::size_t referenceCount_ = 0;
  float stillSeconds_ = 0.0f;
  bool initialized_ = false;
  bool surfaceZero_ = false;
};
