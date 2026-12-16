#pragma once

#include "ControlIcons.h"

constexpr int kMenuIconSize = 40;
constexpr int kLargeMenuIconSize = 56;
constexpr int kAngleStatusIconSize = 24;

constexpr auto kPowerOffIcon = [] {
  bullseyeIcons::Bitmap<kLargeMenuIconSize> icon;
  icon.circle(28, 30, 21, 16);
  icon.clear(20, 0, 36, 20);
  icon.line(28, 5, 28, 26);
  return icon;
}();

constexpr auto kVibrationIcon = [] {
  bullseyeIcons::Bitmap<kLargeMenuIconSize> icon;
  icon.line(17, 9, 38, 9);
  icon.line(17, 46, 38, 46);
  icon.line(17, 9, 17, 46);
  icon.line(38, 9, 38, 46);
  icon.line(25, 39, 30, 39, 1);
  for (int side = 0; side < 2; ++side) {
    const int x = side ? 46 : 9;
    const int tip = side ? 51 : 4;
    icon.line(x, 15, tip, 23);
    icon.line(tip, 23, x, 32);
    icon.line(x, 32, tip, 40);
  }
  return icon;
}();

constexpr auto kBrightnessIcon = [] {
  bullseyeIcons::Bitmap<kMenuIconSize> icon;
  icon.circle(20, 20, 10, 6);
  for (int sign = -1; sign <= 1; sign += 2) {
    icon.line(20, 20 + sign * 14, 20, 20 + sign * 18, 1);
    icon.line(20 + sign * 14, 20, 20 + sign * 18, 20, 1);
    icon.line(20 + sign * 10, 10, 20 + sign * 13, 7, 1);
    icon.line(20 + sign * 10, 30, 20 + sign * 13, 33, 1);
  }
  return icon;
}();

constexpr auto kAngleIcon = [] {
  bullseyeIcons::Bitmap<kLargeMenuIconSize> icon;
  icon.circle(7, 46, 25, 21);
  icon.clear(0, 0, 19, 55);
  icon.clear(0, 46, 55, 55);
  icon.line(7, 46, 49, 46);
  icon.line(7, 46, 33, 7);
  return icon;
}();

namespace bullseyeIcons {

constexpr auto speaker(int waves) {
  Bitmap<kMenuIconSize> icon;
  if (waves > 0) {
    icon.circle(17, 20, 13, 9);
    if (waves == 2) icon.circle(17, 20, 21, 17);
    icon.clear(0, 0, 23, 39);
    icon.clear(24, 0, 29, 9);
    icon.clear(24, 31, 29, 39);
  } else {
    icon.line(25, 14, 36, 26, 1);
    icon.line(25, 26, 36, 14, 1);
  }
  for (int x = 2; x <= 19; ++x) {
    const int height = x <= 8 ? 6 : x - 2;
    icon.line(x, 20 - height, x, 20 + height, 0);
  }
  return icon;
}

constexpr auto gauge(int direction) {
  Bitmap<kMenuIconSize> icon;
  icon.circle(20, 24, 18, 14);
  icon.clear(0, 30, 39, 39);
  icon.circle(20, 24, 4);
  icon.line(20, 24, 20 + 7 * direction, direction ? 17 : 14);
  return icon;
}

template <int Size>
constexpr auto axis(bool vertical) {
  Bitmap<Size> icon;
  const int mid = Size / 2;
  const int start = Size / 10;
  const int end = Size - 1 - start;
  const int head = Size / 5;
  const int radius = Size / 24;
  auto line = [&](int x, int y, int x2, int y2) {
    if (vertical) icon.line(y, x, y2, x2, radius);
    else icon.line(x, y, x2, y2, radius);
  };
  line(start, mid, end, mid);
  line(start, mid, start + head, mid - head);
  line(start, mid, start + head, mid + head);
  line(end, mid, end - head, mid - head);
  line(end, mid, end - head, mid + head);
  return icon;
}

}  // namespace bullseyeIcons

constexpr auto kSoundConfirmationIcon = bullseyeIcons::speaker(1);
constexpr auto kSoundGuidanceIcon = bullseyeIcons::speaker(2);
constexpr auto kSoundMuteIcon = bullseyeIcons::speaker(0);
constexpr auto kDialMinIcon = bullseyeIcons::gauge(-1);
constexpr auto kDialMedIcon = bullseyeIcons::gauge(0);
constexpr auto kDialMaxIcon = bullseyeIcons::gauge(1);
constexpr auto kVerticalIcon = bullseyeIcons::axis<kLargeMenuIconSize>(true);
constexpr auto kHorizontalIcon = bullseyeIcons::axis<kLargeMenuIconSize>(false);
constexpr auto kVerticalStatusIcon = bullseyeIcons::axis<kAngleStatusIconSize>(true);
constexpr auto kHorizontalStatusIcon = bullseyeIcons::axis<kAngleStatusIconSize>(false);
