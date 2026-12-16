#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

class BrickBreaker {
public:
  enum class Phase { Ready, Playing, Won, Lost, Clearing, LevelCleared };
  enum class Brick { Empty, Normal, Glass, Grow, Shrink };

  static constexpr int kLevelCount = 5;
  static constexpr int kDropsPerLevel = 3;
  static constexpr int kLivesPerLevel = 3;

  struct Events {
    bool paddleHit = false;
    bool brickBroken = false;
    bool glassBroken = false;
    Brick dropped = Brick::Empty;
    Brick caught = Brick::Empty;
  };

  struct Letter {
    int x = 0;
    int y = 0;
    Brick type = Brick::Empty;

    bool operator==(const Letter& other) const {
      return x == other.x && y == other.y && type == other.type;
    }
  };

  struct Frame {
    int paddleX;
    int paddleWidth;
    int ballX;
    int ballY;
    uint64_t bricks;
    int score;
    int lives;
    Phase phase;
    int level;
    std::array<Letter, kDropsPerLevel> letters;
  };

  // Positions are relative to the center of the C152 display.
  static constexpr int kLeft = -156;
  static constexpr int kRight = 156;
  static constexpr int kTop = -110;
  static constexpr int kBottom = 158;
  static constexpr int kPaddleY = 119;
  static constexpr int kPaddleWidth = 76;
  static constexpr int kWidePaddle = 108;
  static constexpr int kNarrowPaddle = 52;
  static constexpr int kPaddleHeight = 10;
  static constexpr int kBallRadius = 6;
  static constexpr int kLetterSize = 24;
  static constexpr int kColumns = 7;
  static constexpr int kRows = 5;
  static constexpr int kBrickWidth = 38;
  static constexpr int kBrickHeight = 13;
  static constexpr int kBrickGap = 5;
  static constexpr int kBricksTop = -96;
  static constexpr int kBrickCount = kColumns * kRows;
  static constexpr int kBricksWidth = kColumns * kBrickWidth + (kColumns - 1) * kBrickGap;
  static constexpr float kButtonSpeed = 270.0f;

  static float tiltSpeed(float rightEdgeDown) {
    constexpr float deadZone = 0.035f;  // sin(2 degrees)
    constexpr float fullSpeedTilt = 0.342f;  // sin(20 degrees)
    constexpr float maxSpeed = 400.0f;
    const float strength = std::clamp((std::fabs(rightEdgeDown) - deadZone) / (fullSpeedTilt - deadZone), 0.0f, 1.0f);
    return std::copysign(maxSpeed * strength, rightEdgeDown);
  }

  static constexpr int brickX(int index) {
    return -kBricksWidth / 2 + (index % kColumns) * (kBrickWidth + kBrickGap);
  }
  static constexpr int brickY(int index) {
    return kBricksTop + (index / kColumns) * (kBrickHeight + kBrickGap);
  }
  static constexpr bool hasBrick(uint64_t bricks, int index) {
    return (bricks & (uint64_t{1} << index)) != 0;
  }

  static constexpr Brick brickAt(int level, int index) {
    switch (kLevels[level][index / kColumns][index % kColumns]) {
      case '#': return Brick::Normal;
      case 'g': return Brick::Glass;
      case 'V': return Brick::Grow;
      case 'M': return Brick::Shrink;
      default: return Brick::Empty;
    }
  }

  static constexpr bool hasLetter(Brick brick) {
    return brick == Brick::Grow || brick == Brick::Shrink;
  }

  BrickBreaker() : BrickBreaker(0, 0) {}

  void reset() { *this = BrickBreaker{}; }
  Phase phase() const { return phase_; }
  bool acceptsAction() const { return phase_ != Phase::Playing && phase_ != Phase::Clearing; }

  Frame frame() const {
    Frame state{static_cast<int>(std::lround(paddleX_)), paddleWidth_, static_cast<int>(std::lround(ballX_)),
                static_cast<int>(std::lround(ballY_)), bricks_, score_, lives_, phase_, level_, {}};
    for (std::size_t i = 0; i < drops_.size(); ++i) {
      const auto& drop = drops_[i];
      state.letters[i] = {drop.x, static_cast<int>(std::lround(drop.y)), drop.type};
    }
    return state;
  }

  Events update(uint32_t elapsedMs, float paddleSpeed, bool pressed, std::optional<int> touchX = std::nullopt) {
    if (phase_ == Phase::Won || phase_ == Phase::Lost) {
      if (pressed) reset();
      return {};
    }
    if (phase_ == Phase::LevelCleared) {
      if (pressed) *this = BrickBreaker(level_ + 1, score_);
      return {};
    }
    if (touchX) {
      movePaddle(static_cast<float>(*touchX));
      if (phase_ == Phase::Ready) ballX_ = paddleX_;
    }
    if (phase_ == Phase::Ready && pressed) {
      phase_ = Phase::Playing;
      velocityX_ = lives_ % 2 ? 85.0f : -85.0f;
      velocityY_ = -176.0f - 7.0f * level_;
    }
    Events events;
    for (auto remaining = std::min<uint32_t>(elapsedMs, 64); remaining != 0;) {
      const auto stepMs = std::min<uint32_t>(remaining, 8);
      remaining -= stepMs;
      const float dt = stepMs * 0.001f;
      movePaddle(touchX ? static_cast<float>(*touchX) : paddleX_ + paddleSpeed * dt);
      if (phase_ == Phase::Ready) {
        ballX_ = paddleX_;
        continue;
      }
      advanceDrops(dt, events);
      if (phase_ == Phase::Playing) advanceBall(dt, events);
      if (phase_ == Phase::Clearing && std::none_of(drops_.begin(), drops_.end(), [](const Drop& drop) {
            return drop.type != Brick::Empty;
          })) {
        phase_ = level_ + 1 == kLevelCount ? Phase::Won : Phase::LevelCleared;
      }
      if (acceptsAction()) break;
    }
    return events;
  }

private:
  static constexpr char kLevels[kLevelCount][kRows][kColumns + 1] = {
    {"##g#g##", "#g###g#", "#######", "#V###M#", "#g#V#g#"},
    {"g#####g", ".V###M.", "..gMg..", ".#####.", "g.....g"},
    {"V#g#g#M", ".#####.", "..gVg..", ".g###g.", "#######"},
    {"g#...#g", "V##.##M", "##g.g##", "###.###", "#g.M.g#"},
    {"##gVg##", "g#ggg#g", "#V###M#", "g##g##g", "##g#g##"},
  };

  struct Drop {
    int x = 0;
    float y = 0.0f;
    Brick type = Brick::Empty;
  };

  BrickBreaker(int level, int score) : score_(score), levelStartScore_(score), level_(level) {
    for (int index = 0; index < kBrickCount; ++index) {
      if (brickAt(level_, index) != Brick::Empty) bricks_ |= uint64_t{1} << index;
    }
  }

  void movePaddle(float x) {
    const float halfWidth = paddleWidth_ / 2.0f;
    paddleX_ = std::clamp(x, kLeft + halfWidth + 1, kRight - halfWidth - 1);
  }

  void advanceDrops(float dt, Events& events) {
    constexpr float dropSpeed = 106.0f;
    constexpr float catchY = kPaddleY - kLetterSize / 2.0f;
    for (auto& drop : drops_) {
      if (drop.type == Brick::Empty) continue;
      const float previousY = drop.y;
      drop.y += dropSpeed * dt;
      if (previousY < catchY && drop.y >= catchY &&
          std::fabs(drop.x - paddleX_) <= (paddleWidth_ + kLetterSize) / 2.0f) {
        events.caught = drop.type;
        paddleWidth_ = drop.type == Brick::Grow ? kWidePaddle : kNarrowPaddle;
        movePaddle(paddleX_);
        drop = {};
      } else if (drop.y + kLetterSize / 2.0f >= kBottom) {
        drop = {};
      }
    }
  }

  void advanceBall(float dt, Events& events) {
    const float previousY = ballY_;
    ballX_ += velocityX_ * dt;
    ballY_ += velocityY_ * dt;
    constexpr float minX = kLeft + kBallRadius + 1;
    constexpr float maxX = kRight - kBallRadius - 1;
    constexpr float minY = kTop + kBallRadius + 1;
    if (ballX_ < minX) {
      ballX_ = minX;
      velocityX_ = std::fabs(velocityX_);
    } else if (ballX_ > maxX) {
      ballX_ = maxX;
      velocityX_ = -std::fabs(velocityX_);
    }
    if (ballY_ < minY) {
      ballY_ = minY;
      velocityY_ = std::fabs(velocityY_);
    }

    constexpr float paddleBounceY = kPaddleY - kBallRadius;
    const float paddleOffset = ballX_ - paddleX_;
    const float halfWidth = paddleWidth_ / 2.0f;
    if (velocityY_ > 0 && previousY <= paddleBounceY && ballY_ >= paddleBounceY &&
        std::fabs(paddleOffset) <= halfWidth + kBallRadius) {
      ballY_ = paddleBounceY;
      const float angle = std::clamp(paddleOffset / halfWidth, -1.0f, 1.0f) * 1.06f;
      const float speed = std::min(290.0f, 195.0f + 8.0f * level_ + (score_ - levelStartScore_) * 0.21f);
      velocityX_ = std::sin(angle) * speed;
      velocityY_ = -std::cos(angle) * speed;
      events.paddleHit = true;
      return;
    }
    if (ballY_ + kBallRadius >= kBottom) {
      phase_ = --lives_ == 0 ? Phase::Lost : Phase::Ready;
      if (phase_ == Phase::Lost) drops_ = {};
      ballX_ = paddleX_;
      ballY_ = paddleBounceY - 2;
      return;
    }
    hitBrick(events);
  }

  void hitBrick(Events& events) {
    for (int index = 0; index < kBrickCount; ++index) {
      if (!hasBrick(bricks_, index)) continue;
      const int left = brickX(index), top = brickY(index);
      const float fromLeft = ballX_ - (left - kBallRadius);
      const float fromRight = left + kBrickWidth + kBallRadius - ballX_;
      const float fromTop = ballY_ - (top - kBallRadius);
      const float fromBottom = top + kBrickHeight + kBallRadius - ballY_;
      if (std::min({fromLeft, fromRight, fromTop, fromBottom}) <= 0.0f) continue;
      // The broad-phase rectangle includes points beyond the radius at a corner.
      const float dx = ballX_ - std::clamp(ballX_, static_cast<float>(left), static_cast<float>(left + kBrickWidth));
      const float dy = ballY_ - std::clamp(ballY_, static_cast<float>(top), static_cast<float>(top + kBrickHeight));
      if (dx * dx + dy * dy > kBallRadius * kBallRadius) continue;

      if (std::min(fromLeft, fromRight) < std::min(fromTop, fromBottom)) {
        if (fromLeft < fromRight) {
          ballX_ = left - kBallRadius;
          velocityX_ = -std::fabs(velocityX_);
        } else {
          ballX_ = left + kBrickWidth + kBallRadius;
          velocityX_ = std::fabs(velocityX_);
        }
      } else if (fromTop < fromBottom) {
        ballY_ = top - kBallRadius;
        velocityY_ = -std::fabs(velocityY_);
      } else {
        ballY_ = top + kBrickHeight + kBallRadius;
        velocityY_ = std::fabs(velocityY_);
      }
      bricks_ &= ~(uint64_t{1} << index);
      score_ += 10;
      const Brick brick = brickAt(level_, index);
      if (brick == Brick::Glass) events.glassBroken = true;
      else events.brickBroken = true;
      if (hasLetter(brick)) {
        for (auto& drop : drops_) {
          if (drop.type != Brick::Empty) continue;
          drop = {left + kBrickWidth / 2, static_cast<float>(top + kBrickHeight / 2), brick};
          events.dropped = brick;
          break;
        }
      }
      if (!bricks_) phase_ = Phase::Clearing;
      return;
    }
  }

  float paddleX_ = 0;
  int paddleWidth_ = kPaddleWidth;
  float ballX_ = 0;
  float ballY_ = kPaddleY - kBallRadius - 2;
  float velocityX_ = 0;
  float velocityY_ = 0;
  uint64_t bricks_ = 0;
  int score_;
  int levelStartScore_;
  int level_;
  int lives_ = kLivesPerLevel;
  std::array<Drop, kDropsPerLevel> drops_{};
  Phase phase_ = Phase::Ready;
};
