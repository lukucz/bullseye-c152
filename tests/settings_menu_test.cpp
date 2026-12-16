#include <cassert>
#include <cstdio>

#include "../xIMU_xDeck/SettingsMenu.h"

namespace {
void openBrightness(SettingsMenu& menu, int brightness) {
  menu.brightness = brightness;
  assert(menu.back() == MenuEvent::Navigate);
  assert(menu.touch(true, true, -80, 46) == MenuEvent::None);
  assert(menu.touch(false, false, 0, 0) == MenuEvent::Navigate);
  assert(menu.page == MenuPage::Brightness);
  assert(menu.draft == brightness);
}

void dragFromDisplayEdges() {
  SettingsMenu maximum;
  openBrightness(maximum, 100);
  // The C152 reported this touch at x=468 and y=286 on a 468 px display.
  assert(maximum.touch(true, true, 234, 52) == MenuEvent::None);
  assert(maximum.touch(false, true, 216, 52) == MenuEvent::BrightnessPreview);
  assert(maximum.draft == 95);
  assert(maximum.touch(false, false, 0, 0) == MenuEvent::None);

  SettingsMenu minimum;
  openBrightness(minimum, 0);
  assert(minimum.touch(true, true, -234, menuLayout::kBrightnessThumbY) == MenuEvent::None);
  assert(minimum.touch(false, true, -216, menuLayout::kBrightnessThumbY) == MenuEvent::BrightnessPreview);
  assert(minimum.draft == 5);
}

void grabThumbAndSave() {
  SettingsMenu menu;
  openBrightness(menu, 50);
  const int y = menuLayout::kBrightnessThumbY;
  const int edge = menuLayout::brightnessThumbX(50) + menuLayout::kBrightnessThumbRadius - 1;
  assert(menu.touch(true, true, edge, y) == MenuEvent::None);
  assert(menu.draft == 50);
  assert(menu.touch(false, true, edge + 18, y) == MenuEvent::BrightnessPreview);
  assert(menu.draft == 55);
  assert(menu.touch(false, false, 0, 0) == MenuEvent::None);

  assert(menu.touch(true, true, menuLayout::brightnessThumbX(80), y) == MenuEvent::BrightnessPreview);
  assert(menu.draft == 80);
  assert(menu.touch(false, false, 0, 0) == MenuEvent::None);
  assert(menu.touch(true, true, 0, 129) == MenuEvent::None);
  assert(menu.touch(false, false, 0, 0) == MenuEvent::BrightnessSaved);
  assert(menu.brightness == 80 && menu.page == MenuPage::Target);
}
}

int main() {
  SettingsMenu menu;
  for (auto parent : {MenuPage::Target, MenuPage::Menu}) {
    menu.page = parent;
    assert(menu.openHistory() == MenuEvent::Navigate && menu.page == MenuPage::History);
    menu.touch(true, true, 80, 148);
    assert(menu.touch(false, false, 0, 0) == MenuEvent::Older);
    menu.touch(true, true, -80, 148);
    assert(menu.touch(false, false, 0, 0) == MenuEvent::Newer);
    assert(menu.back() == MenuEvent::Navigate && menu.page == parent);
  }
  menu.showPowerError();
  assert(menu.page == MenuPage::PowerConfirm);
  dragFromDisplayEdges();
  grabThumbAndSave();
  std::puts("Settings menu tests passed.");
}
