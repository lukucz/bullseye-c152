#include <M5Unified.h>
#include <Preferences.h>
#include <utility/M5IOE1_Class.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <limits>
#include <optional>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "BrickBreaker.h"
#include "ControlIcons.h"
#include "IdleShutdown.h"
#include "MenuIcons.h"
#include "PowerManager.h"
#include "SettingsMenu.h"
#include "StartupMelody.h"
#include "Tilt.h"

namespace {
constexpr uint32_t kDisplayIntervalMs = 66;
constexpr uint32_t kGameDisplayIntervalMs = 20;
constexpr uint32_t kImuPollIntervalMs = 2;
constexpr uint32_t kAccelerationMaxAgeMicros = 100000;
constexpr uint32_t kImuTimeoutMs = 500;
constexpr uint32_t kStartupZeroWindowMs = 2200;
constexpr uint32_t kBatteryIntervalMs = 2000;
constexpr int kRangeDegrees = 15;
constexpr int kDotRadius = 22;
constexpr int kTargetInset = 10;
constexpr int kHaloHalfAngle = 13;
constexpr int kHaloDepth = 30;
constexpr int kAxisValueWidth = 156;
constexpr int kAxisValueHeight = 44;
constexpr float kAxisValueTextSize = 1.25f;
constexpr int kNoTargetAngle = std::numeric_limits<int>::max();
constexpr int kAngleStatusRowHeight = 40;
constexpr int kAngleStatusGap = 5;
constexpr int kBatteryTop = 20;
constexpr int kBatteryWidth = 72;
constexpr int kBatteryHeight = 56;
constexpr int kImuNoticeTop = kBatteryTop + kBatteryHeight + 2;
constexpr int kImuNoticeHeight = 24;
constexpr int kRimIconInset = 33;
constexpr int kResetAngle = 224;
constexpr int kMenuAngle = 316;
constexpr float kRadiansPerDegree = 0.01745329252f;
constexpr int kSoundChannel = 0;
constexpr int kStartupSoundChannel = 1;
constexpr int kBrickSoundChannel = 2;
constexpr int kGlassSoundChannel = 3;
constexpr uint32_t kBrickPopSampleRate = 16000;
constexpr int triangleSample(int phase) {
  return phase < 64 ? phase : phase < 192 ? 128 - phase : phase - 256;
}
constexpr auto kBrickPop = [] {
  constexpr int sampleCount = kBrickPopSampleRate * 24 / 1000;
  std::array<int16_t, sampleCount> sound{};
  int phase = 0;
  for (int i = 0; i < sampleCount; ++i) {
    // A fast downward sweep and a short decay give the brick impact a pop.
    const int remaining = sampleCount - i;
    const int envelope = 325 * remaining * remaining / (sampleCount * sampleCount);
    sound[i] = triangleSample(phase) * envelope;
    phase = (phase + 28 - 19 * i / sampleCount) & 255;
  }
  return sound;
}();
constexpr auto kGlassChime = [] {
  constexpr int sampleCount = kBrickPopSampleRate * 68 / 1000;
  std::array<int16_t, sampleCount> sound{};
  for (int i = 0; i < sampleCount; ++i) {
    const int remaining = sampleCount - i;
    const int ring = 180 * remaining * remaining / (sampleCount * sampleCount);
    const int shimmer = 112 * std::max(0, sampleCount - 2 * i) / sampleCount;
    sound[i] = triangleSample((39 * i) & 255) * ring + triangleSample((53 * i) & 255) * shimmer;
  }
  return sound;
}();
constexpr uint8_t kMasterVolume = 144;
// Preserve the previous feedback gain: 144 * 170 == 96 * 255.
constexpr uint8_t kFeedbackChannelVolume = 170;
constexpr uint32_t kVibrationSettleMs = 60;
constexpr uint32_t kShutdownToneMs = 700;
constexpr uint32_t kShutdownWarningSampleRate = 8000;
constexpr auto kShutdownWarning = [] {
  constexpr int toneSamples = kShutdownWarningSampleRate / 10;
  constexpr int fadeSamples = kShutdownWarningSampleRate / 500;
  std::array<int8_t, 5 * toneSamples> samples{};
  for (int beep = 0; beep < 3; ++beep) {
    for (int sample = 0; sample < toneSamples; ++sample) {
      const int fade = std::min({sample, toneSamples - 1 - sample, fadeSamples});
      const int wave = triangleSample((sample * 64) & 255);
      samples[2 * beep * toneSamples + sample] = wave * 3 * fade / (2 * fadeSamples);
    }
  }
  return samples;
}();
static_assert(kShutdownWarning.size() * 1000 / kShutdownWarningSampleRate < IdleShutdown::kWarningMs);
constexpr uint16_t kGridColor = 0x4208;
constexpr uint16_t kDimText = 0xB596;
constexpr uint8_t kMinDisplayBrightness = 16;
constexpr uint16_t kMenuButton = 0x1AEB;
constexpr uint16_t kMenuInactive = 0x39E7;
constexpr uint16_t kMenuGreen = 0x23A9;
constexpr uint16_t kMenuRed = 0x8967;
constexpr uint16_t kMenuAccent = 0x4CD9;

Tilt tilt;
AngleReadout xReadout;
AngleReadout yReadout;
SettingsMenu menu;
BrickBreaker brickBreaker;
Preferences menuPreferences;
c152::PowerManager powerManager;
constexpr unsigned kHistoryRows = 5;
unsigned historyPage = 0;
StaticSemaphore_t imuGateStorage;
SemaphoreHandle_t imuGate = nullptr;
StaticSemaphore_t imuMutexStorage;
SemaphoreHandle_t imuMutex = nullptr;
M5Canvas canvas(&M5.Display);
uint32_t lastSampleMs = 0;
uint32_t maxSampleGapMicros = 0;
unsigned long samples = 0;
bool imuTaskReady = false;
bool canvasReady = false;
int batteryPercent = -1;
bool menuPreferencesReady = false;
bool powerOffFailed = false;
bool startupSoundActive = false;

void logStatus(const char* format, ...) {
  char line[192];
  va_list args;
  va_start(args, format);
  const int length = vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  if (length > 0 && length < static_cast<int>(sizeof(line)) && Serial.availableForWrite() >= length) {
    Serial.write(reinterpret_cast<const uint8_t*>(line), length);
  }
}

bool updateStartupSound(uint32_t now, bool interrupted) {
  constexpr uint32_t speakerSettlingMs = 500;
  static const uint32_t readyAt = now;
  static bool queued = false;

  if (!startupSoundActive) return false;
  if (interrupted || menu.sound == SoundMode::Mute) {
    if (queued) M5.Speaker.stop(kStartupSoundChannel);
    startupSoundActive = false;
    return false;
  }
  if (!queued) {
    if (now - readyAt < speakerSettlingMs) return true;
    queued = M5.Speaker.playRaw(kStartupMelody, sizeof(kStartupMelody), kStartupMelodySampleRate,
                                false, 1, kStartupSoundChannel, true);
    if (!queued) {
      startupSoundActive = false;
      logStatus("BULLSEYE startup_sound=unavailable\n");
    }
    return queued;
  }
  if (M5.Speaker.isPlaying(kStartupSoundChannel)) return true;
  startupSoundActive = false;
  logStatus("BULLSEYE startup_sound=played notes=4\n");
  return false;
}

void applyBrightness(int percent) {
  const uint8_t brightness = kMinDisplayBrightness + ((255 - kMinDisplayBrightness) * percent + 50) / 100;
  if (brightness != M5.Display.getBrightness()) M5.Display.setBrightness(brightness);
}

void loadMenuPreferences() {
  menuPreferencesReady = menuPreferences.begin("bullseye-menu", false);
  if (menuPreferencesReady) {
    const auto brightness = menuPreferences.getUChar("brightness", static_cast<uint8_t>(menu.brightness));
    if (brightness <= 100) menu.brightness = SettingsMenu::snapBrightness(brightness);
    const auto sound = menuPreferences.getUChar("sound", static_cast<uint8_t>(menu.sound));
    if (sound <= static_cast<uint8_t>(SoundMode::Mute)) menu.sound = static_cast<SoundMode>(sound);
    const auto vibration = menuPreferences.getUChar("vibration", menu.vibration);
    if (vibration <= 1) menu.vibration = vibration != 0;
    const unsigned tolerance = menuPreferences.getUChar("tolerance", static_cast<uint8_t>(menu.tolerance));
    if (tolerance < kTolerancePresetCount) menu.tolerance = static_cast<TolerancePreset>(tolerance);
  }
  applyBrightness(menu.brightness);
  logStatus("BULLSEYE settings brightness=%d sound=%d vibration=%d tolerance=%.1f\n",
            menu.brightness, static_cast<int>(menu.sound), menu.vibration, menu.toleranceProfile().degrees);
}

void saveMenuSetting(const char* key, uint8_t value) {
  if (!menuPreferencesReady || menuPreferences.putUChar(key, value) != sizeof(value)) {
    logStatus("BULLSEYE settings_write_failed key=%s\n", key);
  }
}

struct ScreenState {
  int xTenths;
  int yTenths;
  int targetXDegrees;
  int targetYDegrees;
  int dotX;
  int dotY;
  int haloAngle;
  int batteryPercent;
  bool live;
  bool dotVisible;
  bool onTarget;

  bool operator==(const ScreenState& other) const {
    return xTenths == other.xTenths && yTenths == other.yTenths
        && targetXDegrees == other.targetXDegrees && targetYDegrees == other.targetYDegrees
        && dotX == other.dotX && dotY == other.dotY
        && haloAngle == other.haloAngle && batteryPercent == other.batteryPercent
        && live == other.live && dotVisible == other.dotVisible && onTarget == other.onTarget;
  }
};

void pollImu() {
  static uint32_t lastGyroMicros = 0;
  static uint32_t lastAccelerationMicros = 0;
  static bool hasAcceleration = false;
  const auto updated = M5.Imu.update();
  if (!updated) return;
  const auto& data = M5.Imu.getImuData();
  if (updated & m5::IMU_Class::sensor_mask_accel) {
    lastAccelerationMicros = data.usec;
    hasAcceleration = true;
  }
  if (!(updated & m5::IMU_Class::sensor_mask_gyro)) return;

  const uint32_t gapMicros = data.usec - lastGyroMicros;
  lastGyroMicros = data.usec;
  const bool accelerationFresh = hasAcceleration && data.usec - lastAccelerationMicros <= kAccelerationMaxAgeMicros;
  xSemaphoreTake(imuMutex, portMAX_DELAY);
  if (samples != 0) maxSampleGapMicros = std::max(maxSampleGapMicros, gapMicros);
  if (tilt.update({data.accel.x, data.accel.y, data.accel.z},
                  {data.gyro.x, data.gyro.y, data.gyro.z}, gapMicros * 0.000001f, accelerationFresh)) {
    if (accelerationFresh) lastSampleMs = millis();
    ++samples;
  }
  xSemaphoreGive(imuMutex);
}

void runImu(void*) {
  for (;;) {
    xSemaphoreTake(imuGate, portMAX_DELAY);
    pollImu();
    xSemaphoreGive(imuGate);
    vTaskDelay(pdMS_TO_TICKS(kImuPollIntervalMs));
  }
}

struct ImuSnapshot {
  TiltReading reading;
  Quaternion orientation;
  float rightEdgeDown;
  unsigned long samples;
  uint32_t maxGapMicros;
  unsigned zeroSamples;
  bool live;
  bool surfaceZero;
};

ImuSnapshot snapshotImu(bool zeroRequested, bool startupZeroPending) {
  xSemaphoreTake(imuMutex, portMAX_DELAY);
  const bool live = tilt.initialized() && millis() - lastSampleMs < kImuTimeoutMs;
  unsigned zeroSamples = 0;
  if (zeroRequested) {
    if (live) zeroSamples = tilt.zeroSurface();
    else tilt.setTargetAngles(0, 0);
  } else if (live && startupZeroPending) {
    zeroSamples = tilt.zeroAtStartup();
  }
  // BMI270 +Y points toward the right edge. Gravity up projects negatively when that edge goes down.
  const ImuSnapshot snapshot{tilt.reading(), tilt.orientation(), -tilt.gravityUp().y, samples, maxSampleGapMicros,
                             zeroSamples, live, tilt.hasSurfaceZero()};
  xSemaphoreGive(imuMutex);
  return snapshot;
}

TiltReading screenReading(TiltReading body) {
  // C152 in rotation 0: BMI270 +Y points right and +X points down.
  return {body.angle, body.y, -body.x};
}

void updateFeedback(uint32_t now, bool live, float angle, const char* pressedButton, bool paddleHit) {
  static bool centerCueArmed = false;
  static bool alerting = false;
  static uint32_t lastBeep = 0;
  static uint32_t cueStarted = 0;
  static uint32_t cueDuration = 0;
  static bool vibrating = false;

  const uint32_t cueElapsed = now - cueStarted;
  if (vibrating && (!menu.vibration || cueElapsed >= cueDuration)) {
    vibrating = !M5.Power.setVibration(0);
  }
  const bool bounceCue = paddleHit && menu.vibration && !vibrating;
  if (!pressedButton && !bounceCue) {
    // Ignore IMU readings during the cue and while the motor settles.
    if (cueDuration != 0 && cueElapsed < cueDuration + kVibrationSettleMs) return;
    cueDuration = 0;
  }

  const float tolerance = menu.toleranceProfile().degrees;
  const bool onTarget = angle <= tolerance;
  const bool enteredTarget = live && onTarget && centerCueArmed;
  centerCueArmed = live && !onTarget;
  if (pressedButton || enteredTarget || bounceCue) {
    if (alerting) M5.Speaker.stop(kSoundChannel);
    alerting = false;
    const uint32_t duration = pressedButton ? 75 : enteredTarget ? 190 : 42;
    const bool toneQueued = (pressedButton || enteredTarget) && menu.sound != SoundMode::Mute &&
        M5.Speaker.tone(pressedButton ? 3150.0f : 1700.0f, duration, kSoundChannel);
    const bool motorStarted = menu.vibration && M5.Power.setVibration(!pressedButton && enteredTarget ? 185 : 150);
    vibrating = motorStarted || vibrating;
    cueStarted = millis();
    cueDuration = toneQueued || motorStarted ? duration : 0;
    logStatus("BULLSEYE feedback=%s tone=%d vibration=%d duration_ms=%u\n",
              pressedButton ? pressedButton : enteredTarget ? "center" : "paddle_bounce",
              toneQueued, motorStarted, static_cast<unsigned>(cueDuration));
    return;
  }
  if (menu.sound != SoundMode::Guidance || !live || onTarget) {
    if (alerting) M5.Speaker.stop(kSoundChannel);
    alerting = false;
    return;
  }

  const float distance = std::fmin(1.0f, (angle - tolerance) / (kRangeDegrees - tolerance));
  const uint32_t interval = static_cast<uint32_t>(150.0f + 650.0f * distance);
  if (!alerting || now - lastBeep >= interval) {
    M5.Speaker.tone(2400.0f, 65, kSoundChannel);
    lastBeep = now;
    alerting = true;
  }
}

void playBrickBreakerEffects(const BrickBreaker::Events& events) {
  if (events.brickBroken && menu.sound != SoundMode::Mute) {
    const bool queued = M5.Speaker.playRaw(kBrickPop.data(), kBrickPop.size(), kBrickPopSampleRate,
                                           false, 1, kBrickSoundChannel, true);
    logStatus("BULLSEYE brick_pop queued=%d\n", queued);
  }
  if (events.glassBroken && menu.sound != SoundMode::Mute) {
    const bool queued = M5.Speaker.playRaw(kGlassChime.data(), kGlassChime.size(), kBrickPopSampleRate,
                                           false, 1, kGlassSoundChannel, true);
    logStatus("BULLSEYE glass_chime queued=%d\n", queued);
  }
  if (events.dropped != BrickBreaker::Brick::Empty) {
    logStatus("BULLSEYE brick_letter dropped=%c\n", events.dropped == BrickBreaker::Brick::Grow ? 'V' : 'M');
  }
  if (events.caught != BrickBreaker::Brick::Empty) {
    logStatus("BULLSEYE brick_letter caught=%c width=%d\n",
              events.caught == BrickBreaker::Brick::Grow ? 'V' : 'M', brickBreaker.frame().paddleWidth);
  }
}

const char* applyMenuEvent(MenuEvent event, MenuPage previousPage) {
  switch (event) {
    case MenuEvent::Navigate:
      powerOffFailed = false;
      if (menu.page == MenuPage::BrickBreaker) {
        brickBreaker.reset();
        return "game_open";
      }
      if (previousPage == MenuPage::BrickBreaker) {
        M5.Speaker.stop(kBrickSoundChannel);
        M5.Speaker.stop(kGlassSoundChannel);
        return "game_close";
      }
      if (previousPage == MenuPage::Target) return "menu_open";
      return menu.page == MenuPage::Target ? "menu_close" : "menu_page";
    case MenuEvent::Sound:
      if (menu.sound == SoundMode::Mute) M5.Speaker.stop(kSoundChannel);
      saveMenuSetting("sound", static_cast<uint8_t>(menu.sound));
      return "sound";
    case MenuEvent::Vibration:
      saveMenuSetting("vibration", menu.vibration);
      return "vibration";
    case MenuEvent::Tolerance:
      saveMenuSetting("tolerance", static_cast<uint8_t>(menu.tolerance));
      logStatus("BULLSEYE tolerance=%.1f readout_step_tenths=%d\n",
                menu.toleranceProfile().degrees, menu.toleranceProfile().readoutStepTenths);
      return "tolerance";
    case MenuEvent::BrightnessPreview:
      applyBrightness(menu.draft);
      return nullptr;
    case MenuEvent::BrightnessSaved:
      saveMenuSetting("brightness", static_cast<uint8_t>(menu.brightness));
      logStatus("BULLSEYE brightness=%d\n", menu.brightness);
      return "brightness_ok";
    case MenuEvent::AngleStep:
      logStatus("BULLSEYE angle_draft=%d\n", menu.draft);
      return "angle_step";
    case MenuEvent::AngleSaved:
      xSemaphoreTake(imuMutex, portMAX_DELAY);
      tilt.setTargetAngles(menu.horizontalDegrees, menu.verticalDegrees);
      xSemaphoreGive(imuMutex);
      logStatus("BULLSEYE target_angles x=%d y=%d\n", menu.horizontalDegrees, menu.verticalDegrees);
      return "angle_ok";
    case MenuEvent::Older:
      if ((historyPage + 1) * kHistoryRows >= powerManager.history.size()) return nullptr;
      ++historyPage;
      return "older";
    case MenuEvent::Newer:
      if (historyPage == 0) return nullptr;
      --historyPage;
      return "newer";
    case MenuEvent::PowerYes: return "power_yes";
    case MenuEvent::PowerNo: return "power_no";
    case MenuEvent::AnglePreview:
    case MenuEvent::None: return nullptr;
  }
  return nullptr;
}

void drawAxisValue(int x, int y, int tenths, bool live) {
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.setTextSize(kAxisValueTextSize);
  canvas.setTextColor(TFT_WHITE);
  const int magnitude = std::abs(tenths);
  char value[16];
  snprintf(value, sizeof(value), "%c%d.%d", tenths < 0 ? '-' : '+', magnitude / 10, magnitude % 10);
  const char* label = live ? value : "--";
  const int textWidth = canvas.textWidth(label);
  const int labelWidth = textWidth + (live ? 14 : 0);
  const int left = x - labelWidth / 2;
  constexpr int backdropHeight = 38;
  canvas.fillRect(left - 4, y - backdropHeight / 2, labelWidth + 8, backdropHeight, TFT_BLACK);
  canvas.setTextDatum(middle_left);
  canvas.drawString(label, left, y);
  if (live) canvas.drawCircle(left + textWidth + 6, y - 11, 4, TFT_WHITE);
  canvas.setTextDatum(middle_center);
  canvas.setTextSize(1.0f);
}

int drawTargetAngle(int left, int top, const uint8_t* icon, int degrees) {
  constexpr int padding = 9;
  constexpr int iconGap = 7;
  constexpr int degreeGap = 3;
  constexpr int degreeRadius = 4;
  char label[12];
  snprintf(label, sizeof(label), degrees == 0 ? "%d" : "%+d", degrees);
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.setTextSize(1.0f);
  const int middleY = top + kAngleStatusRowHeight / 2;
  const int textLeft = left + padding + kAngleStatusIconSize + iconGap;
  const int degreeX = textLeft + canvas.textWidth(label) + degreeGap + degreeRadius;
  const int width = degreeX + degreeRadius + 1 + padding - left;
  canvas.fillRoundRect(left, top, width, kAngleStatusRowHeight, 9, kMenuButton);
  canvas.drawBitmap(left + padding, middleY - kAngleStatusIconSize / 2,
                    icon, kAngleStatusIconSize, kAngleStatusIconSize, kMenuAccent);
  canvas.setTextColor(TFT_WHITE);
  canvas.setTextDatum(middle_left);
  canvas.drawString(label, textLeft, middleY);
  canvas.drawCircle(degreeX, middleY - 11, degreeRadius, TFT_WHITE);
  return width;
}

struct ScreenPoint { int x, y; };

ScreenPoint pointOnCircle(int radius, int angle) {
  return {canvas.width() / 2 + static_cast<int>(lroundf(radius * cosf(angle * kRadiansPerDegree))),
          canvas.height() / 2 + static_cast<int>(lroundf(radius * sinf(angle * kRadiansPerDegree)))};
}

ScreenPoint rimIconCenter(int angle) {
  const int radius = std::min(canvas.width(), canvas.height()) / 2 - kTargetInset - kRimIconInset;
  return pointOnCircle(radius, angle);
}

void drawRimIcon(int angle, const uint8_t* bitmap, int size = kControlIconSize) {
  const ScreenPoint center = rimIconCenter(angle);
  canvas.drawBitmap(center.x - size / 2, center.y - size / 2, bitmap, size, size, TFT_WHITE);
}

bool rimIconHit(int x, int y, int angle, int size) {
  const ScreenPoint center = rimIconCenter(angle);
  const int halfTouchArea = size / 2 + 10;
  return std::abs(x - center.x) <= halfTouchArea && std::abs(y - center.y) <= halfTouchArea;
}

void drawBatteryStatus() {
  constexpr int iconWidth = 44;
  constexpr int iconHeight = 22;
  constexpr int terminalWidth = 5;
  constexpr int labelGap = 5;
  const int centerX = canvas.width() / 2;
  const int left = centerX - (iconWidth + terminalWidth) / 2;
  const int top = kBatteryTop + 4;
  const bool known = batteryPercent >= 0 && batteryPercent <= 100;
  char label[12] = "--%";
  if (known) snprintf(label, sizeof(label), "%d%%", batteryPercent);

  canvas.fillRect(centerX - kBatteryWidth / 2, kBatteryTop, kBatteryWidth, kBatteryHeight, TFT_BLACK);
  canvas.fillRoundRect(left, top, iconWidth, iconHeight, 4, TFT_WHITE);
  canvas.fillRoundRect(left + 2, top + 2, iconWidth - 4, iconHeight - 4, 2, TFT_BLACK);
  canvas.fillRoundRect(left + iconWidth, top + (iconHeight - 8) / 2, terminalWidth, 8, 1, TFT_WHITE);
  if (known && batteryPercent > 0) {
    const int fillWidth = std::max(1, ((iconWidth - 6) * batteryPercent + 50) / 100);
    const uint16_t fillColor = batteryPercent <= 20 ? TFT_RED : batteryPercent <= 50 ? TFT_ORANGE : TFT_GREEN;
    canvas.fillRect(left + 3, top + 3, fillWidth, iconHeight - 6, fillColor);
  }
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(label, centerX, top + iconHeight + labelGap + canvas.fontHeight() / 2);
}

void pushRegion(int x, int y, int width, int height) {
  const int left = std::max(0, x);
  const int top = std::max(0, y);
  const int right = std::min<int>(canvas.width(), x + width);
  const int bottom = std::min<int>(canvas.height(), y + height);
  if (left >= right || top >= bottom) return;
  M5.Display.setClipRect(left, top, right - left, bottom - top);
  canvas.pushSprite(0, 0);
  M5.Display.clearClipRect();
}

void pushBatteryStatus() {
  pushRegion(canvas.width() / 2 - kBatteryWidth / 2, kBatteryTop, kBatteryWidth, kBatteryHeight);
}

void drawShutdownCountdown(int seconds) {
  const int cx = canvas.width() / 2;
  const int cy = canvas.height() / 2;
  canvas.fillScreen(TFT_BLACK);
  canvas.setTextDatum(middle_center);
  canvas.setTextSize(1.0f);
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.setTextColor(kDimText);
  canvas.drawString("SLEEP IN", cx, cy - 48);
  canvas.setFont(&fonts::FreeSansBold24pt7b);
  canvas.setTextSize(2.0f);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawNumber(seconds, cx, cy + 23);
  canvas.setTextSize(1.0f);
  canvas.pushSprite(0, 0);
}

const char* pageTitle(MenuPage page) {
  switch (page) {
    case MenuPage::Target: return "target";
    case MenuPage::Menu: return "Menu";
    case MenuPage::PowerConfirm: return "Power off?";
    case MenuPage::History: return "Power log";
    case MenuPage::Brightness: return "Brightness";
    case MenuPage::AngleAxes: return "Angle";
    case MenuPage::VerticalAngle: return "Vertical";
    case MenuPage::HorizontalAngle: return "Horizontal";
    case MenuPage::BrickBreaker: return "Brick Breaker";
  }
  return "";
}

void drawSettingsButton(const menuLayout::Rect& rect, uint16_t background,
                        const uint8_t* icon, const char* label = nullptr, int iconSize = kMenuIconSize,
                        bool plusMinus = false) {
  const int left = canvas.width() / 2 + rect.x;
  const int top = canvas.height() / 2 + rect.y;
  const int middleY = top + rect.height / 2;
  canvas.fillRoundRect(left, top, rect.width, rect.height, 18, background);
  canvas.setTextSize(1.0f);
  canvas.setTextColor(TFT_WHITE);
  if (!icon && label) {
    const auto& font = fonts::FreeSansBold18pt7b;
    auto inkLeft = std::numeric_limits<int>::max();
    auto inkTop = std::numeric_limits<int>::max();
    auto inkRight = std::numeric_limits<int>::min();
    auto inkBottom = std::numeric_limits<int>::min();
    int advance = 0;
    for (const char* letter = label; *letter; ++letter) {
      const auto character = static_cast<unsigned char>(*letter);
      if (character < font.first || character > font.last) continue;
      const auto& glyph = font.glyph[character - font.first];
      if (glyph.width && glyph.height) {
        inkLeft = std::min(inkLeft, advance + glyph.xOffset);
        inkRight = std::max(inkRight, advance + glyph.xOffset + glyph.width);
        inkTop = std::min<int>(inkTop, glyph.yOffset);
        inkBottom = std::max(inkBottom, glyph.yOffset + glyph.height);
      }
      advance += glyph.xAdvance;
    }
    if (inkLeft <= inkRight) {
      canvas.setFont(&font);
      canvas.setTextDatum(baseline_left);
      canvas.drawString(label, left + rect.width / 2 - (inkLeft + inkRight) / 2,
                        middleY - (inkTop + inkBottom) / 2);
    }
    return;
  }
  canvas.setTextDatum(middle_left);
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  const int markerWidth = plusMinus ? 17 : 0;
  const int labelWidth = label ? canvas.textWidth(label) + markerWidth : 0;
  const int iconSpace = icon ? iconSize + (label ? 10 : 0) : 0;
  const int contentLeft = left + (rect.width - iconSpace - labelWidth) / 2;
  if (icon) {
    canvas.drawBitmap(contentLeft, middleY - iconSize / 2, icon, iconSize, iconSize, TFT_WHITE);
  }
  if (label) {
    const int labelLeft = contentLeft + iconSpace;
    if (plusMinus) {
      canvas.fillRect(labelLeft, middleY - 4, 12, 2, TFT_WHITE);
      canvas.fillRect(labelLeft + 5, middleY - 9, 2, 12, TFT_WHITE);
      canvas.fillRect(labelLeft, middleY + 6, 12, 2, TFT_WHITE);
    }
    canvas.drawString(label, labelLeft + markerWidth, middleY);
  }
}

void drawAngleStep(const menuLayout::Rect& rect, bool increase) {
  const int left = canvas.width() / 2 + rect.x;
  const int top = canvas.height() / 2 + rect.y;
  const int cx = left + rect.width / 2;
  const int cy = top + rect.height / 2;
  canvas.fillRoundRect(left, top, rect.width, rect.height, 18, kMenuButton);
  canvas.fillRect(cx - 15, cy - 3, 30, 6, TFT_WHITE);
  if (increase) canvas.fillRect(cx - 3, cy - 15, 6, 30, TFT_WHITE);
}

void drawEditorValue() {
  const int cx = canvas.width() / 2;
  const int cy = canvas.height() / 2;
  canvas.setTextColor(TFT_WHITE);
  canvas.setFont(&fonts::FreeSansBold24pt7b);
  canvas.setTextSize(1.55f);
  char label[12];
  if (menu.page == MenuPage::Brightness) {
    canvas.fillRect(0, cy - 94, canvas.width(), 182, TFT_BLACK);
    snprintf(label, sizeof(label), "%d", menu.draft);
    canvas.setTextDatum(middle_center);
    canvas.drawString(label, cx, cy - 27);
    const auto& track = menuLayout::brightnessTrack;
    const int left = cx + track.x;
    const int top = cy + track.y;
    const int radius = track.height / 2;
    const int thumbX = menuLayout::brightnessThumbX(menu.draft);
    const int filled = thumbX - menuLayout::kBrightnessStartX;
    canvas.fillRoundRect(left, top, track.width, track.height, radius, kMenuInactive);
    canvas.fillRoundRect(left, top, filled + 2 * radius, track.height, radius, kMenuAccent);
    canvas.fillCircle(cx + thumbX, cy + menuLayout::kBrightnessThumbY, menuLayout::kBrightnessThumbRadius, TFT_WHITE);
  } else {
    const auto& area = menuLayout::angleValue;
    canvas.fillRect(cx + area.x, cy + area.y, area.width, area.height, TFT_BLACK);
    snprintf(label, sizeof(label), menu.draft == 0 ? "%d" : "%+d", menu.draft);
    const int textWidth = canvas.textWidth(label);
    const int left = cx - (textWidth + 22) / 2;
    canvas.setTextDatum(middle_left);
    canvas.drawString(label, left, cy - 4);
    canvas.drawCircle(left + textWidth + 11, cy - 31, 6, TFT_WHITE);
    canvas.drawCircle(left + textWidth + 11, cy - 31, 5, TFT_WHITE);
  }
  canvas.setTextSize(1.0f);
}

const char* powerEventLabel(const c152::PowerRecord& r) {
  using Event = c152::Event;
  switch (r.event) {
    case Event::Start:
      if (r.wake == 0x02) return "ON USB";
      if (r.wake == 0x04) return "ON button";
      if (r.wake == 0x01) return "ON timer";
      if (r.wake == 0x20) return "ON GPIO";
      return "ON";
    case Event::BatterySample: return "Battery 8s";
    case Event::UsbIn: return "USB in";
    case Event::UsbOut: return "USB out";
    case Event::Key: return "Power key";
    case Event::OffButton: return "OFF key";
    case Event::OffMenu: return "OFF menu";
    case Event::OffIdle: return "OFF idle";
    case Event::Failed: return "OFF failed";
    case Event::Cancelled: return "Cancelled";
  }
  return "?";
}

void drawPowerHistory() {
  const auto& history = powerManager.history;
  const int cx = canvas.width() / 2;
  const unsigned pages = (history.size() + kHistoryRows - 1) / kHistoryRows;
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  for (unsigned i = 0; i < kHistoryRows; ++i) {
    const unsigned index = historyPage * kHistoryRows + i;
    if (index >= history.size()) break;
    const auto& r = history[index];
    const int y = 159 + 40 * i;
    char text[24];
    canvas.setTextDatum(middle_right);
    canvas.setTextColor(kDimText);
    snprintf(text, sizeof(text), "#%lu", static_cast<unsigned long>(r.number));
    canvas.drawString(text, cx - 96, y);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(r.event == c152::Event::Failed || r.prepared == 0 ? TFT_ORANGE : TFT_WHITE);
    canvas.drawString(powerEventLabel(r), cx - 74, y);
    canvas.setTextDatum(middle_right);
    canvas.setTextColor(r.usb == 1 ? kMenuAccent : TFT_WHITE);
    if (r.batteryMv) snprintf(text, sizeof(text), "%u mV", r.batteryMv);
    else snprintf(text, sizeof(text), "-- mV");
    canvas.drawString(text, cx + 170, y);
    if (i + 1 < kHistoryRows) canvas.drawFastHLine(cx - 166, y + 20, 332, kMenuInactive);
  }
  drawSettingsButton(menuLayout::newer, historyPage ? kMenuButton : kMenuInactive, nullptr, "<");
  drawSettingsButton(menuLayout::older, historyPage + 1 < pages ? kMenuButton : kMenuInactive, nullptr, ">");
  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  canvas.setTextColor(powerManager.saved ? TFT_WHITE : TFT_ORANGE);
  char page[24];
  snprintf(page, sizeof(page), "%u/%u", historyPage + 1, pages);
  canvas.drawString(powerManager.saved ? page : "RAM", cx, canvas.height()/2 + 148);
}

void drawMenu(bool previewOnly = false) {
  if (!canvasReady) return;
  const int cx = canvas.width() / 2;
  const int cy = canvas.height() / 2;
  if (previewOnly) {
    drawEditorValue();
    if (menu.page == MenuPage::Brightness) {
      pushRegion(0, cy - 94, canvas.width(), 182);
    } else {
      const auto& area = menuLayout::angleValue;
      pushRegion(cx + area.x, cy + area.y, area.width, area.height);
    }
    return;
  }
  canvas.fillScreen(TFT_BLACK);
  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(pageTitle(menu.page), cx, 112);
  drawRimIcon(kMenuAngle, kBackIcon);
  drawBatteryStatus();
  switch (menu.page) {
    case MenuPage::History:
      drawPowerHistory();
      break;
    case MenuPage::Menu: {
      const uint8_t* soundIcons[] = {kSoundConfirmationIcon, kSoundGuidanceIcon, kSoundMuteIcon};
      const uint8_t* toleranceIcons[] = {kDialMinIcon, kDialMedIcon, kDialMaxIcon};
      const char* toleranceLabels[] = {"0.6", "1", "1.5"};
      const unsigned tolerance = static_cast<unsigned>(menu.tolerance);
      char percent[8];
      snprintf(percent, sizeof(percent), "%d%%", menu.brightness);
      drawSettingsButton(menuLayout::sound, menu.sound == SoundMode::Mute ? kMenuInactive : kMenuButton,
                         soundIcons[static_cast<unsigned>(menu.sound)]);
      drawSettingsButton(menuLayout::vibration, menu.vibration ? kMenuButton : kMenuInactive,
                         kVibrationIcon, nullptr, kLargeMenuIconSize);
      drawSettingsButton(menuLayout::power, kMenuButton, kPowerOffIcon, nullptr, kLargeMenuIconSize);
      drawSettingsButton(menuLayout::brightness, kMenuButton, kBrightnessIcon, percent);
      drawSettingsButton(menuLayout::angle, kMenuButton, kAngleIcon, "Angle", kLargeMenuIconSize);
      drawSettingsButton(menuLayout::tolerance, kMenuButton, toleranceIcons[tolerance],
                         toleranceLabels[tolerance], kMenuIconSize, true);
      canvas.setFont(&fonts::FreeSansBold12pt7b);
      canvas.setTextDatum(middle_center);
      canvas.setTextColor(kDimText);
      canvas.drawString("v0.1 LuKu", cx, cy + menuLayout::luku.y + menuLayout::luku.height / 2);
      break;
    }
    case MenuPage::PowerConfirm:
      drawSettingsButton(menuLayout::yes, kMenuGreen, nullptr, "Yes");
      drawSettingsButton(menuLayout::no, kMenuRed, nullptr, "No");
      if (powerOffFailed) {
        canvas.setTextDatum(middle_center);
        canvas.setFont(&fonts::FreeSansBold12pt7b);
        canvas.drawString("Power off failed", cx, cy + 96);
      }
      break;
    case MenuPage::Brightness:
      drawEditorValue();
      drawSettingsButton(menuLayout::ok, kMenuGreen, nullptr, "OK");
      break;
    case MenuPage::VerticalAngle:
    case MenuPage::HorizontalAngle:
      drawAngleStep(menuLayout::angleMinus, false);
      drawAngleStep(menuLayout::anglePlus, true);
      drawEditorValue();
      drawSettingsButton(menuLayout::ok, kMenuGreen, nullptr, "OK");
      break;
    case MenuPage::AngleAxes:
      drawSettingsButton(menuLayout::vertical, kMenuButton, kVerticalIcon, "Vertical", kLargeMenuIconSize);
      drawSettingsButton(menuLayout::horizontal, kMenuButton, kHorizontalIcon, "Horizontal", kLargeMenuIconSize);
      break;
    case MenuPage::Target:
    case MenuPage::BrickBreaker:
      break;
  }
  canvas.pushSprite(0, 0);
}

void requestPowerOff(c152::Event reason) {
  // The IMU worker and PM1 share I2C. Let the current read finish before
  // touching the power rails. Keep the gate closed across all retries.
  bool parked = false;
  for (int attempt = 0; attempt < c152::kAttempts && !parked; ++attempt) {
    parked = xSemaphoreTake(imuGate, pdMS_TO_TICKS(250)) == pdTRUE;
  }
  powerOffFailed = !parked || powerManager.shutdown(reason);
  if (parked) xSemaphoreGive(imuGate);
  else powerManager.recordGateFailure();
  if (!powerOffFailed) return;
  logStatus("BULLSEYE power_off=still_running imu_parked=%d\n", parked);
  applyBrightness(menu.brightness);
  menu.showPowerError();
  if (canvasReady) drawMenu();
  else M5.Display.drawString("Power off failed", M5.Display.width()/2, M5.Display.height()/2);
}

void drawBrickBreaker(bool fullRedraw) {
  using Game = BrickBreaker;
  static Game::Frame previous{};
  const auto frame = brickBreaker.frame();
  fullRedraw = fullRedraw || frame.phase != previous.phase || frame.level != previous.level;
  const bool ballMoved = frame.ballX != previous.ballX || frame.ballY != previous.ballY;
  const bool paddleMoved = frame.paddleX != previous.paddleX || frame.paddleWidth != previous.paddleWidth;
  const bool lettersChanged = frame.letters != previous.letters;
  const uint64_t changedBricks = frame.bricks ^ previous.bricks;
  if (!fullRedraw && !ballMoved && !paddleMoved && !lettersChanged && !changedBricks) return;
  if (fullRedraw || changedBricks) {
    logStatus("BULLSEYE brick_breaker level=%d phase=%d score=%d lives=%d paddle_x=%d\n",
              frame.level + 1, static_cast<int>(frame.phase), frame.score, frame.lives, frame.paddleX);
  }

  constexpr uint16_t field = 0x0843;
  constexpr uint16_t border = 0x32D1;
  constexpr uint16_t paddle = 0x56BF;
  constexpr uint16_t glass = 0x12A8;
  constexpr uint16_t glassEdge = 0x9F7F;
  constexpr uint16_t grow = 0x3DEC;
  constexpr uint16_t shrink = 0xF854;
  constexpr uint16_t brickColors[] = {0xFAAA, 0xFE09, 0x5754, 0x4E7E, 0xB51F};
  constexpr int scoreWidth = 125;
  constexpr int fieldWidth = Game::kRight - Game::kLeft + 1;
  constexpr int fieldHeight = Game::kBottom - Game::kTop + 1;
  const int cx = canvas.width() / 2;
  const int cy = canvas.height() / 2;
  const int left = cx + Game::kLeft;
  const int top = cy + Game::kTop;
  const int paddleY = cy + Game::kPaddleY;
  const int hudY = top - 22;

  if (fullRedraw) {
    canvas.fillScreen(TFT_BLACK);
    drawRimIcon(kMenuAngle, kBackIcon);
    canvas.setTextSize(1.0f);
    canvas.setTextDatum(middle_center);
    canvas.setFont(&fonts::FreeSansBold18pt7b);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(pageTitle(MenuPage::BrickBreaker), cx, top - 67);
  }
  if (fullRedraw || changedBricks) {
    canvas.fillRect(cx - 143, hudY - 14, scoreWidth, 28, TFT_BLACK);
    canvas.setFont(&fonts::FreeSansBold12pt7b);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(TFT_WHITE);
    char score[16];
    snprintf(score, sizeof(score), "Body %d", frame.score);
    canvas.drawString(score, cx - 138, hudY);
  }
  if (fullRedraw) {
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(kDimText);
    char level[16];
    snprintf(level, sizeof(level), "%d/%d", frame.level + 1, Game::kLevelCount);
    canvas.drawString(level, cx + 9, hudY);
    for (int life = 0; life < Game::kLivesPerLevel; ++life) {
      canvas.fillCircle(cx + 38 + life * 20, hudY, 6, life < frame.lives ? paddle : border);
    }
  }

  canvas.fillRoundRect(left, top, fieldWidth, fieldHeight, 5, field);
  canvas.drawRoundRect(left, top, fieldWidth, fieldHeight, 5, border);
  canvas.setFont(&fonts::Font0);
  canvas.setTextSize(1.0f);
  canvas.setTextDatum(middle_center);
  for (int index = 0; index < Game::kBrickCount; ++index) {
    if (!Game::hasBrick(frame.bricks, index)) continue;
    const int x = cx + Game::brickX(index);
    const int y = cy + Game::brickY(index);
    const auto brick = Game::brickAt(frame.level, index);
    if (brick == Game::Brick::Glass) {
      canvas.fillRoundRect(x, y, Game::kBrickWidth, Game::kBrickHeight, 3, glass);
      canvas.drawRoundRect(x, y, Game::kBrickWidth, Game::kBrickHeight, 3, glassEdge);
      canvas.drawLine(x + 6, y + 9, x + 12, y + 3, glassEdge);
      canvas.drawLine(x + 12, y + 9, x + 18, y + 3, glassEdge);
    } else if (Game::hasLetter(brick)) {
      const bool wider = brick == Game::Brick::Grow;
      canvas.fillRoundRect(x, y, Game::kBrickWidth, Game::kBrickHeight, 3, wider ? grow : shrink);
      canvas.setTextColor(TFT_BLACK);
      canvas.drawString(wider ? "V" : "M", x + Game::kBrickWidth / 2, y + Game::kBrickHeight / 2);
    } else {
      canvas.fillRoundRect(x, y, Game::kBrickWidth, Game::kBrickHeight, 3,
                           brickColors[index / Game::kColumns]);
    }
  }
  constexpr int letterSize = Game::kLetterSize;
  canvas.setTextSize(2.0f);
  canvas.setTextColor(TFT_BLACK);
  for (const auto& letter : frame.letters) {
    if (letter.type == Game::Brick::Empty) continue;
    const bool wider = letter.type == Game::Brick::Grow;
    const int x = cx + letter.x;
    const int y = cy + letter.y;
    canvas.fillRoundRect(x - letterSize / 2, y - letterSize / 2, letterSize, letterSize, 5, wider ? grow : shrink);
    canvas.drawRoundRect(x - letterSize / 2, y - letterSize / 2, letterSize, letterSize, 5, TFT_WHITE);
    canvas.drawString(wider ? "V" : "M", x, y);
  }
  canvas.setTextSize(1.0f);
  canvas.fillRoundRect(cx + frame.paddleX - frame.paddleWidth / 2, paddleY,
                       frame.paddleWidth, Game::kPaddleHeight, 4, paddle);
  if (frame.phase == Game::Phase::Ready || frame.phase == Game::Phase::Playing) {
    canvas.fillCircle(cx + frame.ballX, cy + frame.ballY, Game::kBallRadius, TFT_WHITE);
  }
  if (frame.phase != Game::Phase::Playing && frame.phase != Game::Phase::Clearing) {
    const bool ready = frame.phase == Game::Phase::Ready;
    const bool levelCleared = frame.phase == Game::Phase::LevelCleared;
    canvas.setTextDatum(middle_center);
    canvas.setFont(&fonts::FreeSansBold12pt7b);
    canvas.setTextColor(TFT_WHITE);
    const char* title = ready ? "Naklanej nebo tahni prstem"
        : levelCleared ? "Level hotov!" : frame.phase == Game::Phase::Won ? "Vyhra!" : "Konec hry";
    canvas.drawString(title, cx, cy + 24);
    canvas.setTextColor(kDimText);
    const char* hint = ready ? "Klepni pro podani" : levelCleared ? "Klepni pro dalsi level" : "Klepni nebo stiskni A / B";
    canvas.drawString(hint, cx, cy + 54);
  }
  if (fullRedraw) {
    canvas.pushSprite(0, 0);
  } else {
    M5.Display.startWrite();
    if (changedBricks) {
      pushRegion(cx - 143, hudY - 14, scoreWidth, 28);
      for (int index = 0; index < Game::kBrickCount; ++index) {
        if (!Game::hasBrick(changedBricks, index)) continue;
        pushRegion(cx + Game::brickX(index), cy + Game::brickY(index), Game::kBrickWidth, Game::kBrickHeight);
      }
    }
    if (paddleMoved) {
      const int x = std::min(frame.paddleX - frame.paddleWidth / 2, previous.paddleX - previous.paddleWidth / 2);
      const int right = std::max(frame.paddleX + frame.paddleWidth / 2, previous.paddleX + previous.paddleWidth / 2);
      pushRegion(cx + x, paddleY, right - x, Game::kPaddleHeight);
    }
    if (ballMoved) {
      constexpr int diameter = 2 * Game::kBallRadius + 1;
      const int x = cx + std::min(frame.ballX, previous.ballX) - Game::kBallRadius;
      const int y = cy + std::min(frame.ballY, previous.ballY) - Game::kBallRadius;
      pushRegion(x, y, diameter + std::abs(frame.ballX - previous.ballX), diameter + std::abs(frame.ballY - previous.ballY));
    }
    for (std::size_t i = 0; i < frame.letters.size(); ++i) {
      const auto& old = previous.letters[i];
      const auto& letter = frame.letters[i];
      if (old == letter) continue;
      if (old.type != Game::Brick::Empty) {
        pushRegion(cx + old.x - letterSize / 2, cy + old.y - letterSize / 2, letterSize, letterSize);
      }
      if (letter.type != Game::Brick::Empty) {
        pushRegion(cx + letter.x - letterSize / 2, cy + letter.y - letterSize / 2, letterSize, letterSize);
      }
    }
    M5.Display.endWrite();
  }
  previous = frame;
}

void drawTargetRing(int x, int y, int radius, uint16_t color) {
  canvas.fillArc(x, y, radius, radius - 1, 0, 360, color);
}

void drawEdgeHalo(int x, int y, int radius, int angle) {
  for (int layer = 0; layer < 7; ++layer) {
    const int spread = kHaloHalfAngle - layer;
    const uint16_t color = lgfx::color565(36 + 32 * layer, 16 + 15 * layer, 4 + 3 * layer);
    canvas.fillArc(x, y, radius - 1, radius - kHaloDepth + 3 * layer, angle - spread, angle + spread, color);
  }
}

void drawBullseye(bool live, const TiltReading& reading, bool fullRedraw) {
  if (!canvasReady) return;
  if (!live || fullRedraw) {
    xReadout.reset();
    yReadout.reset();
  }

  const int centerX = canvas.width() / 2;
  const int centerY = canvas.height() / 2;
  const int displayRadius = std::min(centerX, centerY);
  const int radius = displayRadius - kTargetInset;
  const int xValueCenter = centerX - radius / 2;
  const int yValueCenter = centerY + radius / 2;
  const int angleStatusLeft = centerX + radius / 2 - 38;
  const int angleStatusTop = centerY - 90;
  const float scale = (radius - kDotRadius - 3) / static_cast<float>(kRangeDegrees);
  const bool dotVisible = live && reading.angle * scale < displayRadius + kDotRadius;
  int haloAngle = -1;
  if (live && reading.angle > kRangeDegrees) {
    haloAngle = (static_cast<int>(lroundf(atan2f(-reading.y, reading.x) / kRadiansPerDegree)) + 360) % 360;
  }
  const auto& tolerance = menu.toleranceProfile();
  const ScreenState state = {
    live ? xReadout.update(reading.x, tolerance.readoutStepTenths) : 0,
    live ? yReadout.update(reading.y, tolerance.readoutStepTenths) : 0,
    menu.horizontalTargetSet ? menu.horizontalDegrees : kNoTargetAngle,
    menu.verticalTargetSet ? menu.verticalDegrees : kNoTargetAngle,
    dotVisible ? centerX + static_cast<int>(lroundf(reading.x * scale)) : centerX,
    dotVisible ? centerY - static_cast<int>(lroundf(reading.y * scale)) : centerY,
    haloAngle,
    batteryPercent,
    live,
    dotVisible,
    live && reading.angle <= tolerance.degrees,
  };
  static ScreenState previous{};
  static int previousAngleStatusWidth = 0;
  if (!fullRedraw && state == previous) return;

  canvas.fillScreen(TFT_BLACK);
  canvas.setTextDatum(middle_center);
  canvas.drawFastHLine(centerX - radius, centerY, 2 * radius + 1, kGridColor);
  canvas.drawFastVLine(centerX, centerY - radius, 2 * radius + 1, kGridColor);
  drawTargetRing(centerX, centerY, radius / 3, kGridColor);
  drawTargetRing(centerX, centerY, 2 * radius / 3, kGridColor);
  drawTargetRing(centerX, centerY, kDotRadius + 7, TFT_WHITE);
  if (state.haloAngle >= 0) drawEdgeHalo(centerX, centerY, radius, state.haloAngle);
  if (state.dotVisible) {
    canvas.fillCircle(state.dotX, state.dotY, kDotRadius, state.onTarget ? TFT_GREEN : TFT_ORANGE);
    canvas.drawCircle(state.dotX, state.dotY, kDotRadius, TFT_WHITE);
  }

  if (!live) {
    canvas.fillRect(centerX - 106, kImuNoticeTop, 212, kImuNoticeHeight, TFT_BLACK);
    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(kDimText, TFT_BLACK);
    canvas.drawString(M5.Imu.isEnabled() ? "CEKAM NA IMU" : "IMU NENALEZENO", centerX, kImuNoticeTop + kImuNoticeHeight / 2);
  }

  drawRimIcon(kResetAngle, kResetIcon, kResetIconSize);
  drawRimIcon(kMenuAngle, kMenuIcon);
  drawAxisValue(xValueCenter, centerY, state.xTenths, live);
  drawAxisValue(centerX, yValueCenter, state.yTenths, live);
  const bool showHorizontalTarget = state.targetXDegrees != kNoTargetAngle;
  int angleStatusWidth = 0;
  if (showHorizontalTarget) {
    angleStatusWidth = drawTargetAngle(angleStatusLeft, angleStatusTop, kHorizontalStatusIcon, state.targetXDegrees);
  }
  if (state.targetYDegrees != kNoTargetAngle) {
    const int rowOffset = showHorizontalTarget ? kAngleStatusRowHeight + kAngleStatusGap : 0;
    const int width = drawTargetAngle(angleStatusLeft, angleStatusTop + rowOffset, kVerticalStatusIcon, state.targetYDegrees);
    angleStatusWidth = std::max(angleStatusWidth, width);
  }
  drawBatteryStatus();
  drawTargetRing(centerX, centerY, radius, kDimText);

  // The C152 can show a horizontal artifact with partial updates near the lower rim.
  // Transfer the composed frame while the halo is visible and once when it clears.
  if (fullRedraw || state.haloAngle >= 0 || previous.haloAngle >= 0) {
    canvas.pushSprite(0, 0);
  } else {
    M5.Display.startWrite();
    if (state.batteryPercent != previous.batteryPercent) {
      pushBatteryStatus();
    }
    if (live != previous.live) {
      pushRegion(centerX - 106, kImuNoticeTop, 212, kImuNoticeHeight);
    }
    if (state.xTenths != previous.xTenths || live != previous.live) {
      pushRegion(xValueCenter - kAxisValueWidth / 2, centerY - kAxisValueHeight / 2, kAxisValueWidth, kAxisValueHeight);
    }
    if (state.yTenths != previous.yTenths || live != previous.live) {
      pushRegion(centerX - kAxisValueWidth / 2, yValueCenter - kAxisValueHeight / 2, kAxisValueWidth, kAxisValueHeight);
    }
    if (state.targetXDegrees != previous.targetXDegrees || state.targetYDegrees != previous.targetYDegrees) {
      pushRegion(angleStatusLeft, angleStatusTop, std::max(angleStatusWidth, previousAngleStatusWidth),
                 2 * kAngleStatusRowHeight + kAngleStatusGap);
    }
    if (state.dotX != previous.dotX || state.dotY != previous.dotY ||
        state.onTarget != previous.onTarget || state.dotVisible != previous.dotVisible) {
      constexpr int dotSize = 2 * kDotRadius + 1;
      if (previous.dotVisible) pushRegion(previous.dotX - kDotRadius, previous.dotY - kDotRadius, dotSize, dotSize);
      if (state.dotVisible) pushRegion(state.dotX - kDotRadius, state.dotY - kDotRadius, dotSize, dotSize);
    }
    M5.Display.endWrite();
  }
  previous = state;
  previousAngleStatusWidth = angleStatusWidth;
}
}  // namespace

void setup() {
  // Give the C152 power manager and I/O expander time to settle on battery power.
  delay(250);
  auto config = M5.config();
  config.output_power = false;  // No external 5 V loads on this instrument.
  config.pmic_button = false;   // Read the PM1 key directly to preserve the download hold.
  M5.begin(config);
  powerManager.begin();
  batteryPercent = M5.Power.getBatteryLevel();
  M5.Speaker.setVolume(kMasterVolume);
  M5.Speaker.setChannelVolume(kSoundChannel, kFeedbackChannelVolume);
  Serial.begin(115200);
  // A paused USB reader must not hold up the measurement and display loop.
  Serial.setTxTimeoutMs(0);
  // Bring up the codec and amplifier before the first short confirmation tone.
  const bool speakerReady = M5.Speaker.begin();
  const bool vibrationReady = M5.Power.setVibration(0);
  logStatus("BULLSEYE feedback_ready speaker=%d vibration=%d\n", speakerReady, vibrationReady);

  auto& display = M5.Display;
  const int center = display.width() / 2;
  display.setRotation(0);
  loadMenuPreferences();
  display.fillScreen(TFT_BLACK);

  canvas.setPsram(true);
  canvasReady = canvas.createSprite(display.width(), display.height()) != nullptr;
  if (canvasReady) {
    drawBullseye(false, {}, true);
  } else {
    display.setTextDatum(middle_center);
    display.drawString("CHYBA PAMETI DISPLEJE", center, display.height() / 2);
  }
  logStatus("BULLSEYE ready display=%dx%d canvas=%d imu=%d touch=%d speaker=%d\n",
            display.width(), display.height(), canvasReady, static_cast<int>(M5.Imu.getType()),
            M5.Touch.isEnabled(), M5.Speaker.isEnabled());

  imuGate = xSemaphoreCreateMutexStatic(&imuGateStorage);
  imuMutex = xSemaphoreCreateMutexStatic(&imuMutexStorage);
  // Display transfers can take longer than several BMI270 sample periods.
  imuTaskReady = xTaskCreatePinnedToCore(runImu, "bullseye_imu", 4096, nullptr, 2, nullptr,
                                        1 - xPortGetCoreID()) == pdPASS;
  logStatus("BULLSEYE imu_task=%d\n", imuTaskReady);
  startupSoundActive = speakerReady && menu.sound != SoundMode::Mute;
}

void loop() {
  static uint32_t lastDisplay = 0;
  static uint32_t lastSerial = 0;
  static uint32_t lastBattery = millis();
  static c152::TouchActivity touchActivity;
  static uint32_t lastHistoryNumber = 0;
  static uint32_t lastLoop = millis();
  static const uint32_t startupTime = millis();
  static uint32_t longestLoopGap = 0;
  static bool startupZeroPending = true;
  static bool wasTouchDown = false;
  static bool gameDrag = false;
  static bool gameTouchAction = false;
  static IdleShutdown idleShutdown;
  static int lastSleepStep = IdleShutdown::kInactive;
  static bool idleToneQueued = false;
  static uint32_t idleToneStarted = 0;

  const uint32_t now = millis();
  const uint32_t elapsedMs = now - lastLoop;
  longestLoopGap = std::max(longestLoopGap, elapsedMs);
  lastLoop = now;
  M5.update();
  if (powerManager.poll(now)) {
    updateStartupSound(now, true);
    M5.Speaker.stop(kSoundChannel);
    requestPowerOff(c152::Event::OffButton);
    idleShutdown.reset();
    return;
  }
  if (!imuTaskReady) pollImu();

  const bool aPressed = M5.BtnA.wasPressed();
  const bool bPressed = M5.BtnB.wasPressed();
  const bool aHeld = M5.BtnA.isPressed();
  const bool bHeld = M5.BtnB.isPressed();
  const MenuPage previousPage = menu.page;
  const bool gameWasOpen = previousPage == MenuPage::BrickBreaker;
  const bool touchDown = canvasReady && M5.Touch.getCount() && M5.Touch.getDetail().isPressed();
  const bool touchStarted = touchDown && !wasTouchDown;
  wasTouchDown = touchDown;
  m5gfx::touch_point_t touch{};
  if (touchDown) {
    const auto raw = M5.Touch.getTouchPointRaw();
    touch = raw;
    M5.Display.convertRawXY(&touch);
    if (touchStarted && previousPage != MenuPage::Target) {
      logStatus("BULLSEYE touch page=%d x=%d y=%d raw_x=%d raw_y=%d\n",
                static_cast<int>(previousPage), touch.x, touch.y, raw.x, raw.y);
    }
  }
  const bool interaction = touchActivity.update(touchDown, touch.x, touch.y) ||
      aPressed || bPressed || M5.BtnA.wasReleased() || M5.BtnB.wasReleased() || powerManager.buttonBusy(now);
  const bool sleepWasActive = lastSleepStep != IdleShutdown::kInactive;
  const bool sleepWasVisible = lastSleepStep >= 0;
  MenuEvent event = MenuEvent::None;
  const bool backTouched = touchStarted && rimIconHit(touch.x, touch.y, kMenuAngle, kControlIconSize);
  if (!sleepWasActive) {
    if (backTouched || (!gameWasOpen && (bPressed || (previousPage != MenuPage::Target && aPressed)))) {
      event = menu.back();
    } else if (touchStarted && (previousPage == MenuPage::Target || previousPage == MenuPage::Menu) &&
               menuLayout::battery.contains(touch.x - canvas.width()/2, touch.y - canvas.height()/2)) {
      historyPage = 0;
      event = menu.openHistory();
    } else if (!gameWasOpen && previousPage != MenuPage::Target && canvasReady) {
      event = menu.touch(touchStarted, touchDown,
                         touch.x - canvas.width() / 2, touch.y - canvas.height() / 2);
    }
  }
  const bool screenChanged = previousPage != menu.page;
  const bool atTarget = menu.page == MenuPage::Target;
  const bool inGame = menu.page == MenuPage::BrickBreaker;
  const char* screenName = inGame ? "game" : atTarget ? "target" : "menu";
  const bool preview = event == MenuEvent::BrightnessPreview || event == MenuEvent::AnglePreview ||
      event == MenuEvent::AngleStep;
  const bool zeroRequested = !sleepWasActive && previousPage == MenuPage::Target && event == MenuEvent::None
      && (aPressed || (touchStarted && rimIconHit(touch.x, touch.y, kResetAngle, kResetIconSize)));
  const char* pressedButton = applyMenuEvent(event, previousPage);
  if (previousPage == MenuPage::Brightness && screenChanged) applyBrightness(menu.brightness);

  if (zeroRequested) menu.clearAngles();
  if (zeroRequested || event == MenuEvent::AngleSaved || now - startupTime >= kStartupZeroWindowMs) {
    startupZeroPending = false;
  }
  const ImuSnapshot measurement = snapshotImu(zeroRequested, startupZeroPending);
  const bool live = measurement.live;
  const TiltReading reading = screenReading(measurement.reading);
  if (zeroRequested) {
    pressedButton = "reset";
    if (measurement.zeroSamples == 0) logStatus("BULLSEYE zero=unavailable\n");
  }
  if (measurement.zeroSamples != 0) {
    startupZeroPending = false;
    xReadout.reset();
    yReadout.reset();
    logStatus("BULLSEYE zero=%s tilt=%.3f reference_samples=%u\n",
              zeroRequested ? "surface" : "startup", reading.angle, measurement.zeroSamples);
  }

  int sleepStep = idleShutdown.update(now, live ? &measurement.orientation : nullptr,
                                     interaction, powerManager.usbPowered(now));
  if (sleepStep == IdleShutdown::kWarning && menu.sound == SoundMode::Mute) sleepStep = IdleShutdown::kInactive;
  if (sleepStep != IdleShutdown::kInactive) {
    if (lastSleepStep == IdleShutdown::kWarning && sleepStep > 0 && idleToneQueued &&
        M5.Speaker.isPlaying(kSoundChannel) && millis() - idleToneStarted < IdleShutdown::kWarningMs + 150) {
      delay(5);
      return;
    }
    if (sleepStep != lastSleepStep) {
      if (!sleepWasActive) {
        M5.Speaker.stop(kSoundChannel);
        M5.Speaker.stop(kBrickSoundChannel);
        M5.Speaker.stop(kGlassSoundChannel);
        M5.Power.setVibration(0);
      }
      lastSleepStep = sleepStep;
      if (sleepStep == IdleShutdown::kWarning) {
        idleToneQueued = M5.Speaker.playRaw(kShutdownWarning.data(), kShutdownWarning.size(),
                                          kShutdownWarningSampleRate, false, 1, kSoundChannel, true);
        idleToneStarted = millis();
        logStatus("BULLSEYE idle_warning_tone=%d beeps=3\n", idleToneQueued);
      } else {
        if (canvasReady) drawShutdownCountdown(sleepStep);
        logStatus("BULLSEYE idle_countdown=%d\n", sleepStep);
        if (sleepStep == 0) {
          idleToneQueued = menu.sound != SoundMode::Mute && M5.Speaker.tone(1500.0f, kShutdownToneMs, kSoundChannel);
          idleToneStarted = millis();
          logStatus("BULLSEYE idle_shutdown_tone=%d\n", idleToneQueued);
        }
      }
    }
    if (sleepStep == 0 && (!idleToneQueued || !M5.Speaker.isPlaying(kSoundChannel) ||
                          millis() - idleToneStarted >= kShutdownToneMs + 200)) {
      requestPowerOff(c152::Event::OffIdle);
      idleShutdown.reset();
    }
    delay(5);
    return;
  }
  if (sleepWasActive) {
    if (idleToneQueued) M5.Speaker.stop(kSoundChannel);
    idleToneQueued = false;
    lastSleepStep = IdleShutdown::kInactive;
    logStatus(sleepWasVisible ? "BULLSEYE idle_countdown=hidden\n" : "BULLSEYE idle_warning=cancelled\n");
  }

  BrickBreaker::Events gameEvents;
  if (inGame && !screenChanged && !sleepWasActive) {
    const int gameX = touch.x - canvas.width() / 2;
    const int gameY = touch.y - canvas.height() / 2;
    if (touchStarted) {
      gameDrag = gameY >= BrickBreaker::kTop;
      // Serving or restarting requires a gesture that began before play.
      gameTouchAction = gameDrag && brickBreaker.acceptsAction();
    }
    const bool touchReleased = !touchDown && gameTouchAction;
    if (!touchDown) gameDrag = false;
    const bool gameButton = aPressed || bPressed;
    if (!touchDown || gameButton) gameTouchAction = false;
    std::optional<int> touchX;
    if (gameDrag) touchX = gameX;
    const float paddleSpeed = aHeld || bHeld
        ? (static_cast<int>(bHeld) - static_cast<int>(aHeld)) * BrickBreaker::kButtonSpeed
        : live ? BrickBreaker::tiltSpeed(measurement.rightEdgeDown) : 0.0f;
    gameEvents = brickBreaker.update(elapsedMs, paddleSpeed, gameButton || touchReleased, touchX);
    if (gameButton || touchReleased) pressedButton = "game_control";
  } else {
    gameDrag = false;
    gameTouchAction = false;
  }

  const bool playingStartupSound = updateStartupSound(now, pressedButton != nullptr);
  updateFeedback(now, live && atTarget && !startupZeroPending && !playingStartupSound, reading.angle,
                 pressedButton, gameEvents.paddleHit);
  playBrickBreakerEffects(gameEvents);
  if (event == MenuEvent::PowerYes) {
    delay(100);
    requestPowerOff(c152::Event::OffMenu);
    idleShutdown.reset();
    return;
  }
  bool batteryChanged = false;
  if (now - lastBattery >= kBatteryIntervalMs) {
    lastBattery = now;
    const int level = M5.Power.getBatteryLevel();
    batteryChanged = level != batteryPercent;
    batteryPercent = level;
  }
  const bool fullRedraw = screenChanged || sleepWasVisible;
  if (inGame) {
    if (canvasReady && (fullRedraw || now - lastDisplay >= kGameDisplayIntervalMs)) {
      lastDisplay = now;
      drawBrickBreaker(fullRedraw);
    }
  } else if (atTarget && (fullRedraw || now - lastDisplay >= kDisplayIntervalMs)) {
    lastDisplay = now;
    drawBullseye(live, reading, fullRedraw);
  } else if (!atTarget && canvasReady) {
    const bool logChanged = menu.page == MenuPage::History && powerManager.history.size() &&
        lastHistoryNumber != powerManager.history[0].number;
    if (logChanged) lastHistoryNumber = powerManager.history[0].number;
    if (sleepWasVisible || logChanged) drawMenu();
    else if (event != MenuEvent::None) drawMenu(preview);
    if (!sleepWasVisible && batteryChanged && (event == MenuEvent::None || preview)) {
      drawBatteryStatus();
      pushBatteryStatus();
    }
  }
  if (screenChanged) {
    logStatus("BULLSEYE screen=%s page=%d\n", screenName, static_cast<int>(menu.page));
  }
  if (now - lastSerial >= 1000) {
    lastSerial = now;
    logStatus("BULLSEYE samples=%lu live=%d mode=%s tilt=%.2f x=%+.2f y=%+.2f canvas=%d max_gap_ms=%u range=%d sound=%d screen=%s battery=%d imu_gap_ms=%.1f\n",
              measurement.samples, live, measurement.surfaceZero ? "surface" : "level",
              reading.angle, reading.x, reading.y, canvasReady, static_cast<unsigned>(longestLoopGap),
              kRangeDegrees, static_cast<int>(menu.sound), screenName,
              batteryPercent, measurement.maxGapMicros * 0.001f);
  }
  delay(5);
}
