#include "UiRenderer.h"

namespace drp {

UiRenderer::UiRenderer() : colors_(getTheme(0)) {}

void UiRenderer::begin() {
  tft_.init();
  tft_.setRotation(kTftRotation);
  tft_.fillScreen(colors_.bg);
  tft_.setTextWrap(false, false);
}

TFT_eSPI& UiRenderer::tft() { return tft_; }

void UiRenderer::setTheme(uint8_t themeIndex) { colors_ = getTheme(themeIndex); }

void UiRenderer::drawTopBar(const char* title, const UiStatus& status) {
  tft_.fillRect(0, 0, tft_.width(), 22, colors_.panelAlt);
  tft_.drawFastHLine(0, 22, tft_.width(), colors_.border);
  tft_.setTextColor(colors_.text, colors_.panelAlt);
  tft_.setTextSize(1);
  tft_.setCursor(8, 7);
  tft_.print(title);

  int x = tft_.width() - 8;
  auto badge = [&](const char* label, uint16_t bg, uint16_t fg) {
    int w = strlen(label) * 6 + 10;
    x -= w;
    tft_.fillRoundRect(x, 4, w, 14, 3, bg);
    tft_.setTextColor(fg, bg);
    tft_.setCursor(x + 5, 7);
    tft_.print(label);
    x -= 4;
  };

  if (status.portalActive) badge("PORTAL", colors_.accent2, TFT_BLACK);
  if (status.bleAvailable) badge(status.bleConnected ? "BLE ON" : "BLE", status.bleConnected ? colors_.success : colors_.panel, colors_.text);
  switch (status.hidMode) {
    case HidMode::UsbOnly: badge("USB", colors_.accent, TFT_BLACK); break;
    case HidMode::BleOnly: badge("BT", colors_.accent, TFT_BLACK); break;
    case HidMode::UsbAndBle: badge("DUAL", colors_.accent, TFT_BLACK); break;
  }
  badge(status.timeValid ? "TIME" : "NO-TIME", status.timeValid ? colors_.success : colors_.danger, TFT_BLACK);
}

void UiRenderer::drawFooter(const char* left, const char* right) {
  int y = tft_.height() - 18;
  tft_.fillRect(0, y, tft_.width(), 18, colors_.panelAlt);
  tft_.drawFastHLine(0, y, tft_.width(), colors_.border);
  tft_.setTextSize(1);
  tft_.setTextColor(colors_.muted, colors_.panelAlt);
  tft_.setCursor(8, y + 6);
  tft_.print(left);
  int w = strlen(right) * 6;
  tft_.setCursor(tft_.width() - w - 8, y + 6);
  tft_.print(right);
}

void UiRenderer::fillCard(int x, int y, int w, int h, bool selected) {
  uint16_t fill = selected ? colors_.selection : colors_.panel;
  tft_.fillRoundRect(x, y, w, h, 10, fill);
  tft_.drawRoundRect(x, y, w, h, 10, selected ? colors_.accent : colors_.border);
}

void UiRenderer::drawWrappedText(const String& text, int x, int y, int w, uint8_t size, uint16_t color) {
  tft_.setTextSize(size);
  tft_.setTextColor(color, colors_.panel);
  String line;
  int cursorY = y;
  for (size_t i = 0; i < text.length(); ++i) {
    line += text[i];
    if (text[i] == ' ' || i == text.length() - 1) {
      if ((int)line.length() * 6 * size > w) {
        int split = line.lastIndexOf(' ');
        String out = split > 0 ? line.substring(0, split) : line;
        tft_.setCursor(x, cursorY);
        tft_.print(out);
        cursorY += 8 * size;
        line = split > 0 ? line.substring(split + 1) : String();
      }
    }
  }
  if (!line.isEmpty()) {
    tft_.setCursor(x, cursorY);
    tft_.print(line);
  }
}

void UiRenderer::drawLabelValue(int x, int y, const char* label, const String& value, uint16_t valueColor, uint16_t bgColor) {
  tft_.setTextSize(1);
  tft_.setTextColor(colors_.muted, bgColor);
  tft_.setCursor(x, y);
  tft_.print(label);
  tft_.setTextColor(valueColor, bgColor);
  tft_.setCursor(x + 68, y);
  tft_.print(value);
}

void UiRenderer::boot(const char* deviceName) {
  tft_.fillScreen(colors_.bg);
  fillCard(20, 18, tft_.width() - 40, tft_.height() - 36, false);
  tft_.setTextColor(colors_.accent, colors_.panel);
  tft_.setTextSize(2);
  tft_.setCursor(34, 34);
  tft_.print("Dr. Passwords");
  tft_.setTextColor(colors_.text, colors_.panel);
  tft_.setTextSize(3);
  tft_.setCursor(34, 62);
  tft_.print(deviceName);
  tft_.setTextSize(1);
  tft_.setTextColor(colors_.muted, colors_.panel);
  tft_.setCursor(34, 104);
  tft_.print("Secure display edition");
  tft_.setCursor(34, 118);
  tft_.print("FW ");
  tft_.print(kFirmwareVersion);
  tft_.setCursor(34, 132);
  tft_.print("Board: ");
  tft_.print(DRP_PROFILE_NAME);
}

void UiRenderer::drawLockScreen(const String& pinBuffer, uint8_t attemptsLeft, bool penaltyActive) {
  tft_.fillScreen(colors_.bg);
  UiStatus dummy;
  dummy.locked = true;
  dummy.timeValid = true;
  drawTopBar("LOCKED", dummy);
  fillCard(18, 34, tft_.width() - 36, 106, true);
  tft_.setTextColor(colors_.text, colors_.selection);
  tft_.setTextSize(2);
  tft_.setCursor(28, 46);
  tft_.print("Unlock vault");
  tft_.setTextSize(4);
  tft_.setCursor(28, 76);
  for (uint8_t i = 0; i < kPinLength; ++i) {
    tft_.print(i < pinBuffer.length() ? '*' : '_');
    tft_.print(' ');
  }
  tft_.setTextSize(1);
  tft_.setTextColor(penaltyActive ? colors_.danger : colors_.muted, colors_.selection);
  tft_.setCursor(28, 114);
  tft_.print(penaltyActive ? "Wait before retrying" : "OK short:+ digit  BACK short:next  OK hold:unlock");
  tft_.setCursor(28, 126);
  tft_.print("Attempts left: ");
  tft_.print(attemptsLeft);
  drawFooter("OK:+", "BACK:next/hold clear");
}

void UiRenderer::drawHome(const DeviceSettings& settings, const UiStatus& status, const VaultEntry* heroEntry, const char* quickItems[5], uint8_t selected) {
  tft_.fillScreen(colors_.bg);
  drawTopBar(settings.deviceName, status);
  fillCard(10, 30, tft_.width() - 20, 52, false);
  tft_.setTextColor(colors_.muted, colors_.panel);
  tft_.setTextSize(1);
  tft_.setCursor(20, 38);
  tft_.print("Favorite card");
  tft_.setTextColor(colors_.text, colors_.panel);
  tft_.setTextSize(2);
  tft_.setCursor(20, 52);
  tft_.print(heroEntry ? heroEntry->name : "No favorites yet");
  tft_.setTextSize(1);
  tft_.setTextColor(colors_.muted, colors_.panel);
  tft_.setCursor(20, 68);
  if (heroEntry) {
    String site = hostLabel(heroEntry->site);
    if (!site.isEmpty()) {
      tft_.print(site);
      tft_.print("  ");
    }
    tft_.print(maskSecret(heroEntry->username));
    tft_.setCursor(tft_.width() - 102, 68);
    tft_.print(heroEntry->totpSecret[0] ? "TOTP READY" : "NO TOTP");
  } else {
    tft_.print("Open the portal to add accounts and favorites");
  }

  int y = 88;
  for (uint8_t i = 0; i < 5; ++i) {
    fillCard(10, y + i * 18, tft_.width() - 20, 16, i == selected);
    tft_.setTextColor(i == selected ? colors_.accent : colors_.text, i == selected ? colors_.selection : colors_.panel);
    tft_.setTextSize(1);
    tft_.setCursor(18, y + 5 + i * 18);
    tft_.print(quickItems[i]);
  }
  drawFooter("OK:next / hold open", "BACK:prev / hold lock");
}

void UiRenderer::drawList(const char* title, const UiStatus& status, const VaultEntry* entries, const int* indices, uint16_t visibleCount, uint16_t selected) {
  tft_.fillScreen(colors_.bg);
  drawTopBar(title, status);
  if (visibleCount == 0 || !entries) {
    fillCard(18, 44, tft_.width() - 36, 70, false);
    tft_.setTextColor(colors_.muted, colors_.panel);
    tft_.setTextSize(2);
    tft_.setCursor(34, 70);
    tft_.print("No accounts");
    drawFooter("Use portal to add", "BACK hold:home");
    return;
  }
  uint16_t start = 0;
  if (selected > 3) start = selected - 3;
  for (uint16_t i = 0; i < 4 && (start + i) < visibleCount; ++i) {
    int idx = indices[start + i];
    bool isSel = (start + i) == selected;
    fillCard(10, 30 + i * 28, tft_.width() - 20, 24, isSel);
    tft_.setTextColor(isSel ? colors_.accent : colors_.text, isSel ? colors_.selection : colors_.panel);
    tft_.setTextSize(1);
    tft_.setCursor(18, 38 + i * 28);
    tft_.print(entries[idx].name);
    tft_.setTextColor(colors_.muted, isSel ? colors_.selection : colors_.panel);
    tft_.setCursor(18, 48 + i * 28);
    String site = hostLabel(entries[idx].site);
    if (!site.isEmpty()) {
      tft_.print(site);
      tft_.print("  ");
    }
    tft_.print(maskSecret(entries[idx].username));
    if (entries[idx].favorite) {
      tft_.setCursor(tft_.width() - 40, 38 + i * 28);
      tft_.setTextColor(colors_.accent2, isSel ? colors_.selection : colors_.panel);
      tft_.print("*");
    }
    if (entries[idx].totpSecret[0]) {
      tft_.setCursor(tft_.width() - 28, 38 + i * 28);
      tft_.setTextColor(colors_.success, isSel ? colors_.selection : colors_.panel);
      tft_.print("2FA");
    }
  }
  drawFooter("OK:next / hold open", "BACK:prev / hold home");
}

void UiRenderer::drawActions(const UiStatus& status, const VaultEntry& entry, uint8_t selected) {
  static const char* items[] = {"Send username", "Send password", "Send both", "Show / Send TOTP", "Toggle favorite"};
  tft_.fillScreen(colors_.bg);
  drawTopBar("ACTIONS", status);
  fillCard(10, 30, tft_.width() - 20, 30, false);
  tft_.setTextColor(colors_.text, colors_.panel);
  tft_.setTextSize(2);
  tft_.setCursor(18, 40);
  tft_.print(entry.name);
  for (uint8_t i = 0; i < 5; ++i) {
    fillCard(10, 68 + i * 18, tft_.width() - 20, 16, i == selected);
    tft_.setTextColor(i == selected ? colors_.accent : colors_.text, i == selected ? colors_.selection : colors_.panel);
    tft_.setTextSize(1);
    tft_.setCursor(18, 73 + i * 18);
    tft_.print(items[i]);
  }
  drawFooter("OK:next / hold run", "BACK:prev / hold back");
}

void UiRenderer::drawTotp(const UiStatus& status, const VaultEntry& entry, const char* code, uint8_t secondsRemaining) {
  tft_.fillScreen(colors_.bg);
  drawTopBar("TOTP", status);
  fillCard(16, 34, tft_.width() - 32, 88, true);
  tft_.setTextColor(colors_.muted, colors_.selection);
  tft_.setTextSize(1);
  tft_.setCursor(28, 44);
  tft_.print(entry.name);
  tft_.setTextColor(colors_.text, colors_.selection);
  tft_.setTextSize(4);
  tft_.setCursor(28, 66);
  tft_.print(code && code[0] ? code : "------");
  tft_.drawRoundRect(28, 106, tft_.width() - 84, 10, 4, colors_.border);
  int barWidth = tft_.width() - 88;
  int fill = map(secondsRemaining, 0, kTotpPeriodSec, 0, barWidth);
  if (fill > 0) tft_.fillRoundRect(30, 108, fill, 6, 3, colors_.accent);
  tft_.setTextSize(1);
  tft_.setTextColor(colors_.muted, colors_.selection);
  tft_.setCursor(tft_.width() - 42, 106);
  tft_.print(secondsRemaining);
  tft_.print('s');
  drawFooter("OK hold:send code", "BACK hold:back");
}

void UiRenderer::drawSettings(const UiStatus& status, const DeviceSettings& settings, uint8_t selected, bool bleSupported) {
  static const char* labels[] = {"Start secure portal", "Sync time now", "Toggle theme", "Cycle HID mode", "Lock now"};
  tft_.fillScreen(colors_.bg);
  drawTopBar("SETTINGS", status);
  fillCard(10, 30, tft_.width() - 20, 44, false);
  drawLabelValue(18, 38, "Theme", String(settings.theme + 1), colors_.text, colors_.panel);
  drawLabelValue(18, 50, "Brightness", String(settings.brightness), colors_.text, colors_.panel);
  drawLabelValue(148, 38, "HID", String(hidModeLabel(static_cast<HidMode>(settings.hidMode))), colors_.text, colors_.panel);
  drawLabelValue(148, 50, "BLE lib", bleSupported ? String("ready") : String("missing"), colors_.text, colors_.panel);
  for (uint8_t i = 0; i < 5; ++i) {
    fillCard(10, 80 + i * 18, tft_.width() - 20, 16, i == selected);
    tft_.setTextColor(i == selected ? colors_.accent : colors_.text, i == selected ? colors_.selection : colors_.panel);
    tft_.setCursor(18, 85 + i * 18);
    tft_.print(labels[i]);
  }
  drawFooter("OK:next / hold apply", "BACK:prev / hold home");
}

void UiRenderer::drawPortal(const UiStatus& status, const DeviceSettings& settings, const String& portalPassword, const String& portalCode, const String& ip) {
  tft_.fillScreen(colors_.bg);
  drawTopBar("PORTAL READY", status);
  fillCard(12, 30, tft_.width() - 24, 110, true);
  tft_.setTextColor(colors_.text, colors_.selection);
  tft_.setTextSize(2);
  tft_.setCursor(22, 40);
  tft_.print(settings.apSsid);
  drawLabelValue(22, 62, "Password", portalPassword, colors_.text, colors_.selection);
  drawLabelValue(22, 76, "Portal code", portalCode, colors_.accent, colors_.selection);
  drawLabelValue(22, 90, "Open", ip, colors_.text, colors_.selection);
  tft_.setTextColor(colors_.muted, colors_.selection);
  tft_.setTextSize(1);
  tft_.setCursor(22, 110);
  tft_.print("SSID is fixed. Password refreshes after every reboot.");
  drawFooter("OK hold:type AP password", "BACK hold:close portal");
}

void UiRenderer::drawMessage(const char* title, const char* body, bool success) {
  tft_.fillScreen(colors_.bg);
  fillCard(22, 36, tft_.width() - 44, 90, true);
  tft_.setTextColor(success ? colors_.success : colors_.danger, colors_.selection);
  tft_.setTextSize(2);
  tft_.setCursor(34, 50);
  tft_.print(title);
  tft_.setTextColor(colors_.text, colors_.selection);
  tft_.setTextSize(1);
  drawWrappedText(body, 34, 80, tft_.width() - 68, 1, colors_.text);
}

}  // namespace drp
