#pragma once

#include <cstdint>

namespace bullseyeIcons {

// Ikony se sestaví při překladu. drawBitmap čte řádky od nejvyššího bitu
// a očekává, že každý řádek začne na novém bajtu.
template <int Size>
struct Bitmap {
  static constexpr int stride = (Size + 7) / 8;
  uint8_t bits[Size * stride]{};

  constexpr operator const uint8_t*() const { return bits; }

  constexpr void pixel(int x, int y, bool ink = true) {
    if (x < 0 || y < 0 || x >= Size || y >= Size) return;
    auto& byte = bits[y * stride + x / 8];
    const uint8_t mask = 0x80 >> (x % 8);
    if (ink) byte |= mask;
    else byte &= ~mask;
  }

  constexpr void clear(int left, int top, int right, int bottom) {
    for (int y = top; y <= bottom; ++y)
      for (int x = left; x <= right; ++x) pixel(x, y, false);
  }

  constexpr void circle(int cx, int cy, int outer, int inner = 0) {
    for (int y = -outer; y <= outer; ++y) {
      for (int x = -outer; x <= outer; ++x) {
        const int d2 = x * x + y * y;
        if (d2 >= inner * inner && d2 <= outer * outer) pixel(cx + x, cy + y);
      }
    }
  }

  // Úsečka s kulatými konci. Poloměr pera 2 dává čáru širokou 5 pixelů.
  constexpr void line(int x0, int y0, int x1, int y1, int radius = 2) {
    const int dx = x0 < x1 ? x1 - x0 : x0 - x1;
    const int dy = y0 < y1 ? y1 - y0 : y0 - y1;
    const int steps = dx > dy ? dx : dy;
    if (!steps) return circle(x0, y0, radius);
    for (int i = 0; i <= steps; ++i) {
      const int x = (x0 * (steps - i) + x1 * i + steps / 2) / steps;
      const int y = (y0 * (steps - i) + y1 * i + steps / 2) / steps;
      circle(x, y, radius);
    }
  }
};

}  // namespace bullseyeIcons

constexpr int kControlIconSize = 32;
constexpr int kResetIconSize = 46;

constexpr auto kResetIcon = [] {
  bullseyeIcons::Bitmap<kResetIconSize> icon;
  icon.circle(23, 23, 19, 14);
  icon.clear(0, 17, 12, 27);
  icon.line(6, 6, 6, 17);
  icon.line(6, 17, 17, 17);
  icon.circle(23, 23, 3);
  return icon;
}();

constexpr auto kMenuIcon = [] {
  bullseyeIcons::Bitmap<kControlIconSize> icon;
  for (int y = 6; y <= 26; y += 10) icon.line(4, y, 27, y);
  return icon;
}();

constexpr auto kBackIcon = [] {
  bullseyeIcons::Bitmap<kControlIconSize> icon;
  icon.line(4, 16, 27, 16);
  icon.line(4, 16, 15, 5);
  icon.line(4, 16, 15, 27);
  return icon;
}();
