#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>
#include "Config.h"
#include "Theme.h"

namespace drp {

struct UiStatus {
  bool locked = true;
  bool timeValid = false;
  bool portalActive = false;
  bool bleAvailable = false;
  bool bleConnected = false;
  HidMode hidMode = HidMode::UsbOnly;
  uint16_t selectedIndex = 0;
  uint16_t totalItems = 0;
  String toast;
};

class UiRenderer {
 public:
  UiRenderer();
  void begin();
  TFT_eSPI& tft();
  void setTheme(uint8_t themeIndex);
  void boot(const char* deviceName);
  void drawLockScreen(const String& pinBuffer, uint8_t attemptsLeft, bool penaltyActive);
  void drawHome(const DeviceSettings& settings, const UiStatus& status, const VaultEntry* heroEntry, const char* quickItems[5], uint8_t selected);
  void drawList(const char* title, const UiStatus& status, const VaultEntry* entries, const int* indices, uint16_t visibleCount, uint16_t selected);
  void drawActions(const UiStatus& status, const VaultEntry& entry, uint8_t selected);
  void drawTotp(const UiStatus& status, const VaultEntry& entry, const char* code, uint8_t secondsRemaining);
  void drawSettings(const UiStatus& status, const DeviceSettings& settings, uint8_t selected, bool bleSupported);
  void drawPortal(const UiStatus& status, const DeviceSettings& settings, const String& portalPassword, const String& portalCode, const String& ip);
  void drawMessage(const char* title, const char* body, bool success = true);

 private:
  TFT_eSPI tft_;
  ThemePalette colors_;
  void drawTopBar(const char* title, const UiStatus& status);
  void drawFooter(const char* left, const char* right);
  void fillCard(int x, int y, int w, int h, bool selected = false);
  void drawWrappedText(const String& text, int x, int y, int w, uint8_t size, uint16_t color);
  void drawLabelValue(int x, int y, const char* label, const String& value, uint16_t valueColor, uint16_t bgColor);
};

}  // namespace drp
