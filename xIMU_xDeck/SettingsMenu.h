#pragma once

#include <algorithm>
#include <cstdlib>
#include <initializer_list>

enum class MenuPage { Target, Menu, PowerConfirm, Brightness, AngleAxes, VerticalAngle, HorizontalAngle, BrickBreaker, History };
enum class SoundMode { Confirmation, Guidance, Mute };
enum class TolerancePreset { Fine, Medium, Wide };
enum class MenuEvent { None, Navigate, Sound, Vibration, Tolerance, BrightnessPreview, BrightnessSaved, AnglePreview, AngleStep, AngleSaved, PowerYes, PowerNo, Older, Newer };

struct ToleranceProfile {
  float degrees;
  int readoutStepTenths;
};

constexpr ToleranceProfile kToleranceProfiles[] = {{0.6f, 1}, {1.0f, 2}, {1.5f, 5}};
constexpr unsigned kTolerancePresetCount = sizeof(kToleranceProfiles) / sizeof(kToleranceProfiles[0]);

namespace menuLayout {
// Coordinates are relative to the center of the round display.
struct Rect {
  int x, y, width, height;

  bool contains(int px, int py) const {
    return px >= x && px < x + width && py >= y && py < y + height;
  }

  int distanceSquared(int px, int py) const {
    const int dx = px - std::clamp(px, x, x + width - 1);
    const int dy = py - std::clamp(py, y, y + height - 1);
    return dx * dx + dy * dy;
  }
};

constexpr Rect sound{-154, -91, 96, 82};
constexpr Rect vibration{-48, -91, 96, 82};
constexpr Rect power{58, -91, 96, 82};
constexpr Rect brightness{-154, 5, 148, 82};
constexpr Rect angle{6, 5, 148, 82};
constexpr Rect tolerance{-82, 100, 164, 62};
constexpr Rect luku{-64, 183, 128, 34};
constexpr Rect yes{-154, -16, 148, 80};
constexpr Rect no{6, -16, 148, 80};
constexpr Rect battery{-53, -224, 106, 79};
constexpr Rect newer{-118, 119, 72, 58};
constexpr Rect older{46, 119, 72, 58};
constexpr Rect vertical{-159, -88, 318, 88};
constexpr Rect horizontal{-159, 12, 318, 88};
constexpr Rect ok{-77, 99, 154, 61};
constexpr Rect brightnessTrack{-190, 22, 380, 18};
constexpr int kBrightnessThumbRadius = 13;
constexpr int kBrightnessThumbY = brightnessTrack.y + brightnessTrack.height / 2;
constexpr int kBrightnessStartX = brightnessTrack.x + brightnessTrack.height / 2;
constexpr int kBrightnessTravel = brightnessTrack.width - brightnessTrack.height;

constexpr int brightnessThumbX(int percent) {
  return kBrightnessStartX + (kBrightnessTravel * percent + 50) / 100;
}

constexpr Rect angleMinus{-220, -43, 78, 86};
constexpr Rect anglePlus{142, -43, 78, 86};
constexpr Rect angleTouch{-128, -88, 256, 179};
constexpr Rect angleValue{-83, -60, 166, 120};
}  // namespace menuLayout

struct SettingsMenu {
  MenuPage page = MenuPage::Target;
  SoundMode sound = SoundMode::Guidance;
  TolerancePreset tolerance = TolerancePreset::Medium;
  bool vibration = true;
  int brightness = 80;
  int horizontalDegrees = 0;
  int verticalDegrees = 0;
  bool horizontalTargetSet = false;
  bool verticalTargetSet = false;
  int draft = 0;

  MenuEvent openHistory() {
    historyParent_ = page;
    return go(MenuPage::History);
  }

  void showPowerError() { go(MenuPage::PowerConfirm); }

  static int snapBrightness(int percent) {
    return ((std::clamp(percent, 0, 100) + kBrightnessStep / 2) / kBrightnessStep) * kBrightnessStep;
  }

  const ToleranceProfile& toleranceProfile() const {
    return kToleranceProfiles[static_cast<unsigned>(tolerance)];
  }

  void clearAngles() {
    horizontalDegrees = 0;
    verticalDegrees = 0;
    horizontalTargetSet = false;
    verticalTargetSet = false;
  }

  MenuEvent back() {
    switch (page) {
      case MenuPage::Target: return go(MenuPage::Menu);
      case MenuPage::Menu: return go(MenuPage::Target);
      case MenuPage::History: return go(historyParent_);
      case MenuPage::VerticalAngle:
      case MenuPage::HorizontalAngle: return go(MenuPage::AngleAxes);
      case MenuPage::PowerConfirm:
      case MenuPage::Brightness:
      case MenuPage::BrickBreaker:
      case MenuPage::AngleAxes: return go(MenuPage::Menu);
    }
    return MenuEvent::None;
  }

  MenuEvent touch(bool started, bool down, int x, int y) {
    if (!down) {
      dragging_ = false;
      const Button button = tapPending_ ? tapButton_ : Button::None;
      tapPending_ = false;
      return activate(button);
    }
    if (started) {
      tapPending_ = false;
      dragging_ = false;
      constexpr int brightnessTouchHalfHeight = 31;
      if (page == MenuPage::Brightness && std::abs(y - menuLayout::kBrightnessThumbY) <= brightnessTouchHalfHeight) {
        dragging_ = true;
        using namespace menuLayout;
        const int trackX = std::clamp(x, kBrightnessStartX, kBrightnessStartX + kBrightnessTravel);
        const int thumbX = brightnessThumbX(draft);
        // Preserve the grab position, including touches beyond the ends of the track.
        const int grabX = std::abs(trackX - thumbX) <= kBrightnessThumbRadius ? thumbX : trackX;
        brightnessDragOffsetX_ = x - grabX;
        return previewBrightness(grabX);
      }
      if (isAngleEditor() && menuLayout::angleTouch.contains(x, y)) {
        dragging_ = true;
        dragOriginX_ = x;
        dragOriginY_ = y;
        dragAxis_ = DragAxis::Undecided;
        dragValue_ = draft;
        return MenuEvent::None;
      }
      tapPending_ = true;
      tapStartX_ = x;
      tapStartY_ = y;
      tapButton_ = buttonAt(x, y);
      return MenuEvent::None;
    }
    if (dragging_) {
      if (page == MenuPage::Brightness) return previewBrightness(x - brightnessDragOffsetX_);
      constexpr int pixelsPerDegree = 8;
      const int dx = x - dragOriginX_;
      const int dy = dragOriginY_ - y;
      if (dragAxis_ == DragAxis::Undecided) {
        if (std::max(std::abs(dx), std::abs(dy)) < pixelsPerDegree) return MenuEvent::None;
        dragAxis_ = std::abs(dx) >= std::abs(dy) ? DragAxis::Horizontal : DragAxis::Vertical;
      }
      const int distance = dragAxis_ == DragAxis::Horizontal ? dx : dy;
      const int value = limitAngle(dragValue_ + distance / pixelsPerDegree);
      if (value != draft) {
        draft = value;
        return MenuEvent::AnglePreview;
      }
    }
    if (tapPending_) {
      const int dx = x - tapStartX_;
      const int dy = y - tapStartY_;
      const Button button = buttonAt(x, y);
      if (dx * dx + dy * dy > 24 * 24 ||
          (button != Button::None && tapButton_ != Button::None && button != tapButton_)) {
        tapPending_ = false;
      } else if (tapButton_ == Button::None) {
        tapButton_ = button;
      }
    }
    return MenuEvent::None;
  }

private:
  MenuPage historyParent_ = MenuPage::Target;
  static constexpr int kBrightnessStep = 5;
  enum class DragAxis { Undecided, Horizontal, Vertical };
  enum class Button { None, Sound, Vibration, Tolerance, BrickBreaker, Power, Brightness, Angle, Yes, No, Vertical, Horizontal, Minus, Plus, Ok, Older, Newer };
  struct ButtonArea {
    Button button;
    const menuLayout::Rect& rect;
  };

  MenuEvent go(MenuPage next, MenuEvent event = MenuEvent::Navigate) {
    dragging_ = false;
    tapPending_ = false;
    page = next;
    return event;
  }

  MenuEvent previewBrightness(int x) {
    using namespace menuLayout;
    const int offset = std::clamp(x - kBrightnessStartX, 0, kBrightnessTravel);
    const int step = (offset * (100 / kBrightnessStep) + kBrightnessTravel / 2) / kBrightnessTravel;
    const int value = step * kBrightnessStep;
    if (value == draft) return MenuEvent::None;
    draft = value;
    return MenuEvent::BrightnessPreview;
  }

  bool isAngleEditor() const {
    return page == MenuPage::VerticalAngle || page == MenuPage::HorizontalAngle;
  }

  static int limitAngle(int degrees) { return std::clamp(degrees, -45, 45); }

  static Button closestButton(int x, int y, std::initializer_list<ButtonArea> areas) {
    constexpr int touchPadding = 18;
    int bestDistance = touchPadding * touchPadding + 1;
    Button best = Button::None;
    for (const auto& area : areas) {
      const int distance = area.rect.distanceSquared(x, y);
      if (distance < bestDistance) {
        bestDistance = distance;
        best = area.button;
      } else if (distance == bestDistance) {
        best = Button::None;
      }
    }
    return best;
  }

  Button buttonAt(int x, int y) const {
    using namespace menuLayout;
    switch (page) {
      case MenuPage::Menu:
        return closestButton(x, y, {{Button::Sound, menuLayout::sound}, {Button::Vibration, menuLayout::vibration},
                                    {Button::Power, power}, {Button::Brightness, menuLayout::brightness},
                                    {Button::Angle, angle}, {Button::Tolerance, menuLayout::tolerance},
                                    {Button::BrickBreaker, luku}});
      case MenuPage::PowerConfirm:
        // Keep the gap between Yes and No inactive.
        if (x >= yes.x + yes.width && x < no.x) return Button::None;
        return closestButton(x, y, {{Button::Yes, yes}, {Button::No, no}});
      case MenuPage::AngleAxes:
        return closestButton(x, y, {{Button::Vertical, vertical}, {Button::Horizontal, horizontal}});
      case MenuPage::Brightness:
        if (y < ok.y - 6) return Button::None;
        return closestButton(x, y, {{Button::Ok, ok}});
      case MenuPage::VerticalAngle:
      case MenuPage::HorizontalAngle:
        return closestButton(x, y, {{Button::Minus, angleMinus}, {Button::Plus, anglePlus}, {Button::Ok, ok}});
      case MenuPage::History:
        return closestButton(x, y, {{Button::Newer, newer}, {Button::Older, older}});
      case MenuPage::Target:
      case MenuPage::BrickBreaker:
        break;
    }
    return Button::None;
  }

  MenuEvent activate(Button button) {
    switch (button) {
      case Button::Older: return MenuEvent::Older;
      case Button::Newer: return MenuEvent::Newer;
      case Button::Sound:
        sound = static_cast<SoundMode>((static_cast<unsigned>(sound) + 1) % 3);
        return MenuEvent::Sound;
      case Button::Vibration:
        vibration = !vibration;
        return MenuEvent::Vibration;
      case Button::Tolerance:
        tolerance = static_cast<TolerancePreset>((static_cast<unsigned>(tolerance) + 1) % kTolerancePresetCount);
        return MenuEvent::Tolerance;
      case Button::BrickBreaker: return go(MenuPage::BrickBreaker);
      case Button::Power: return go(MenuPage::PowerConfirm);
      case Button::Brightness:
        draft = brightness;
        return go(MenuPage::Brightness);
      case Button::Angle: return go(MenuPage::AngleAxes);
      case Button::Yes: return MenuEvent::PowerYes;
      case Button::No: return go(MenuPage::Menu, MenuEvent::PowerNo);
      case Button::Vertical:
        draft = verticalDegrees;
        return go(MenuPage::VerticalAngle);
      case Button::Horizontal:
        draft = horizontalDegrees;
        return go(MenuPage::HorizontalAngle);
      case Button::Minus:
      case Button::Plus:
        draft = limitAngle(draft + (button == Button::Plus ? 1 : -1));
        return MenuEvent::AngleStep;
      case Button::Ok:
        if (page == MenuPage::Brightness) {
          brightness = draft;
          return go(MenuPage::Target, MenuEvent::BrightnessSaved);
        }
        if (page == MenuPage::VerticalAngle) {
          verticalDegrees = draft;
          verticalTargetSet = true;
        } else {
          horizontalDegrees = draft;
          horizontalTargetSet = true;
        }
        return go(MenuPage::Target, MenuEvent::AngleSaved);
      case Button::None: return MenuEvent::None;
    }
    return MenuEvent::None;
  }

  bool dragging_ = false;
  DragAxis dragAxis_ = DragAxis::Undecided;
  int dragOriginX_ = 0;
  int dragOriginY_ = 0;
  int dragValue_ = 0;
  int brightnessDragOffsetX_ = 0;
  bool tapPending_ = false;
  Button tapButton_ = Button::None;
  int tapStartX_ = 0;
  int tapStartY_ = 0;
};
