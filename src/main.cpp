#include <Arduino.h>
#include <Preferences.h>

#include "Config.h"
#include "HidService.h"
#include "PortalServer.h"
#include "TotpService.h"
#include "UiRenderer.h"
#include "VaultManager.h"

using namespace drp;

namespace {

Preferences gPrefs;
VaultManager gVault;
UiRenderer gUi;
TotpService gTotp;
HidService gHid;
DeviceSettings gSettings = {};
PortalServer* gPortal = nullptr;

Screen gScreen = Screen::Boot;
Screen gPreviousListScreen = Screen::Accounts;
uint8_t gHomeIndex = 0;
uint16_t gListIndex = 0;
uint8_t gActionIndex = 0;
uint8_t gSettingsIndex = 0;
int gCurrentEntryIndex = -1;
String gPinBuffer;
uint8_t gPinAttemptsLeft = kMaxPinAttempts;
uint32_t gPinPenaltyUntil = 0;
uint32_t gLastInteractionMs = 0;
String gPortalPassword;
String gBootApPassword;
String gPortalCode;
uint32_t gToastUntil = 0;
String gToast;
char gTotpCode[8] = "";

struct ButtonState {
  uint8_t pin;
  bool lastStable = HIGH;
  bool stable = HIGH;
  bool pressed = false;
  bool longFired = false;
  uint32_t lastChange = 0;
  uint32_t pressStart = 0;
};

ButtonState gBtnOk{ kBtnOk };
ButtonState gBtnBack{ kBtnBack };

const char* kHomeItems[5] = {"Favorites", "All Accounts", "Quick TOTP", "Settings", "Secure Portal"};

String randomString(size_t len) {
  static const char chars[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
  String out;
  out.reserve(len);
  for (size_t i = 0; i < len; ++i) out += chars[esp_random() % (sizeof(chars) - 1)];
  return out;
}

String randomDigits(size_t len) {
  String out;
  out.reserve(len);
  for (size_t i = 0; i < len; ++i) out += char('0' + (esp_random() % 10));
  return out;
}

String generateBootPortalPassword() {
  String last = gPrefs.getString("last_ap_boot", "");
  String candidate;
  for (uint8_t attempt = 0; attempt < 20; ++attempt) {
    candidate = randomDigits(16);
    if (candidate != last) break;
  }
  if (candidate.length() != 16) candidate = randomDigits(16);
  gPrefs.putString("last_ap_boot", candidate);
  return candidate;
}

void showToast(const String& text, uint32_t ms = kToastMs) {
  gToast = text;
  gToastUntil = millis() + ms;
}

void applyBrightness(uint8_t brightness) {
  brightness = constrain(brightness, static_cast<uint8_t>(16), static_cast<uint8_t>(255));
  pinMode(kBacklightPowerPin, OUTPUT);
  digitalWrite(kBacklightPowerPin, HIGH);
  ledcSetup(kBacklightChannel, 5000, 8);
  ledcAttachPin(kBacklightPin, kBacklightChannel);
  ledcWrite(kBacklightChannel, brightness);
}

void loadSettings() {
  gPrefs.begin(kPrefsNs, false);
  safeCopy(gSettings.deviceName, gPrefs.getString("device_name", kDefaultDeviceName), sizeof(gSettings.deviceName));
  safeCopy(gSettings.apSsid, kDefaultApSsid, sizeof(gSettings.apSsid));
  gSettings.apPassword[0] = '\0';
  safeCopy(gSettings.bleName, gPrefs.getString("ble_name", kDefaultBleName), sizeof(gSettings.bleName));
  safeCopy(gSettings.wifiSsid, gPrefs.getString("wifi_ssid", ""), sizeof(gSettings.wifiSsid));
  safeCopy(gSettings.wifiPassword, gPrefs.getString("wifi_pass", ""), sizeof(gSettings.wifiPassword));
  gSettings.theme = gPrefs.getUChar("theme", 0);
  gSettings.hidMode = gPrefs.getUChar("hid_mode", 0);
  gSettings.brightness = gPrefs.getUChar("brightness", kDefaultBrightness);
  gSettings.autoLockSec = gPrefs.getUShort("auto_lock", 90);
  gSettings.requireConfirmSend = gPrefs.getBool("confirm_send", false);
  gSettings.portalEnabled = true;

}

void saveSettings(const DeviceSettings& requested) {
  DeviceSettings s = requested;
  if (!s.deviceName[0]) safeCopy(s.deviceName, kDefaultDeviceName, sizeof(s.deviceName));
  safeCopy(s.apSsid, kDefaultApSsid, sizeof(s.apSsid));
  s.apPassword[0] = '\0';
  if (!s.bleName[0]) safeCopy(s.bleName, kDefaultBleName, sizeof(s.bleName));
  s.brightness = constrain(s.brightness, static_cast<uint8_t>(16), static_cast<uint8_t>(255));
  s.theme %= 3;
  s.hidMode %= 3;
  if (s.autoLockSec < 15) s.autoLockSec = 15;

  gSettings = s;
  gPrefs.putString("device_name", gSettings.deviceName);
  gPrefs.putString("ap_ssid", kDefaultApSsid);
  gPrefs.putString("ap_pass", "");
  gPrefs.putString("ble_name", gSettings.bleName);
  gPrefs.putString("wifi_ssid", gSettings.wifiSsid);
  gPrefs.putString("wifi_pass", gSettings.wifiPassword);
  gPrefs.putUChar("theme", gSettings.theme);
  gPrefs.putUChar("hid_mode", gSettings.hidMode);
  gPrefs.putUChar("brightness", gSettings.brightness);
  gPrefs.putUShort("auto_lock", gSettings.autoLockSec);
  gPrefs.putBool("confirm_send", gSettings.requireConfirmSend);

  gUi.setTheme(gSettings.theme);
  gHid.setMode(static_cast<HidMode>(gSettings.hidMode));
  gHid.updateBleName(gSettings.bleName);
  applyBrightness(gSettings.brightness);
}

UiStatus makeStatus() {
  UiStatus st;
  st.locked = !gVault.isUnlocked();
  st.timeValid = gTotp.isTimeValid();
  st.portalActive = gPortal && gPortal->active();
  st.bleAvailable = gHid.bleSupported();
  st.bleConnected = gHid.bleConnected();
  st.hidMode = static_cast<HidMode>(gSettings.hidMode);
  if (millis() < gToastUntil) st.toast = gToast;
  return st;
}

const VaultEntry* heroFavorite() {
  int idx = gVault.favoriteIndexAt(0);
  if (idx >= 0) return &gVault.entry(idx);
  return nullptr;
}

void lockDevice() {
  if (gPortal) gPortal->stop();
  gVault.lock();
  gScreen = Screen::Lock;
  gPinBuffer = "";
  gCurrentEntryIndex = -1;
  memset(gTotpCode, 0, sizeof(gTotpCode));
}

bool syncTimeNow() {
  return gTotp.syncTime(gSettings.wifiSsid, gSettings.wifiPassword);
}

bool portalSendAction(int idx, uint8_t action) {
  if (idx < 0 || static_cast<size_t>(idx) >= gVault.count()) return false;
  VaultEntry e = gVault.entry(idx);
  bool ok = false;
  if (action == 0) {
    e.sendMode = static_cast<uint8_t>(SendMode::Username);
    ok = gHid.sendEntry(e);
    showToast(ok ? "Username sent" : "Send failed");
  } else if (action == 1) {
    e.sendMode = static_cast<uint8_t>(SendMode::Password);
    ok = gHid.sendEntry(e);
    showToast(ok ? "Password sent" : "Send failed");
  } else if (action == 2) {
    e.sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
    ok = gHid.sendEntry(e);
    showToast(ok ? "Credentials sent" : "Send failed");
  } else if (action == 3) {
    char code[8] = "";
    if (e.totpSecret[0] && gTotp.getCode(e.totpSecret, code)) {
      ok = gHid.sendText(code, false);
      showToast(ok ? "TOTP sent" : "TOTP send failed");
    } else {
      showToast("No valid TOTP", 1800);
    }
  }
  return ok;
}

void openPortal() {
  if (!gPortal) return;
  if (gBootApPassword.length() != 16) gBootApPassword = generateBootPortalPassword();
  gPortalPassword = gBootApPassword;
  gPortalCode = randomDigits(kPortalCodeLength);
  gPortal->begin(gPortalPassword, gPortalCode,
                 [](const DeviceSettings& s) { saveSettings(s); },
                 [](const String& oldPin, const String& newPin) { return gVault.changePin(oldPin, newPin); },
                 []() { return syncTimeNow(); },
                 [](int idx, uint8_t action) { return portalSendAction(idx, action); },
                 [](uint32_t epoch) { return gTotp.setUnixTime(epoch); });
  gScreen = Screen::Portal;
}

void renderCurrentScreen() {
  UiStatus status = makeStatus();
  switch (gScreen) {
    case Screen::Boot:
      gUi.boot(gSettings.deviceName);
      break;
    case Screen::Lock:
      gUi.drawLockScreen(gPinBuffer, gPinAttemptsLeft, millis() < gPinPenaltyUntil);
      break;
    case Screen::Home:
      gUi.drawHome(gSettings, status, heroFavorite(), kHomeItems, gHomeIndex);
      break;
    case Screen::Favorites: {
      int indices[kMaxEntries] = {0};
      uint16_t count = 0;
      for (size_t i = 0; i < gVault.count() && count < kMaxEntries; ++i) {
        if (gVault.entry(i).favorite) indices[count++] = static_cast<int>(i);
      }
      const VaultEntry* entries = gVault.count() ? &gVault.entry(0) : nullptr;
      gUi.drawList("FAVORITES", status, entries, indices, count, count ? (gListIndex < count ? gListIndex : (count - 1)) : 0);
      break;
    }
    case Screen::Accounts: {
      int indices[kMaxEntries] = {0};
      for (size_t i = 0; i < gVault.count() && i < kMaxEntries; ++i) indices[i] = static_cast<int>(i);
      const VaultEntry* entries = gVault.count() ? &gVault.entry(0) : nullptr;
      gUi.drawList("ACCOUNTS", status, entries, indices, gVault.count(), gVault.count() ? (gListIndex < gVault.count() ? gListIndex : (gVault.count() - 1)) : 0);
      break;
    }
    case Screen::Actions:
      if (gCurrentEntryIndex >= 0) gUi.drawActions(status, gVault.entry(gCurrentEntryIndex), gActionIndex);
      break;
    case Screen::Totp:
      if (gCurrentEntryIndex >= 0) gUi.drawTotp(status, gVault.entry(gCurrentEntryIndex), gTotpCode, gTotp.secondsRemaining());
      break;
    case Screen::Settings:
      gUi.drawSettings(status, gSettings, gSettingsIndex, gHid.bleSupported());
      break;
    case Screen::Portal:
      gUi.drawPortal(status, gSettings, gPortalPassword, gPortalCode, gPortal ? gPortal->apIp() : String("192.168.4.1"));
      break;
    case Screen::Message:
      gUi.drawMessage("Status", gToast.c_str(), true);
      break;
  }
}

void ensureUnlockOnFirstBoot() {
  if (!gVault.hasPin()) {
    gVault.createOrReset("1234");
    gVault.lock();
    showToast("Default PIN is 1234. Change it in the portal.", 4000);
  }
}

void moveHome(int delta) {
  int v = static_cast<int>(gHomeIndex) + delta;
  if (v < 0) v = 4;
  if (v > 4) v = 0;
  gHomeIndex = v;
}

uint16_t currentListCount() {
  if (gScreen == Screen::Accounts) return gVault.count();
  if (gScreen == Screen::Favorites) return gVault.favoriteCount();
  return 0;
}

int resolveListSelection() {
  if (gScreen == Screen::Accounts) return gListIndex < gVault.count() ? gListIndex : -1;
  if (gScreen == Screen::Favorites) return gVault.favoriteIndexAt(gListIndex);
  return -1;
}

void runActionForCurrentEntry(uint8_t action) {
  if (gCurrentEntryIndex < 0 || static_cast<size_t>(gCurrentEntryIndex) >= gVault.count()) return;
  VaultEntry e = gVault.entry(gCurrentEntryIndex);
  bool ok = false;
  if (action == 0) {
    e.sendMode = static_cast<uint8_t>(SendMode::Username);
    ok = gHid.sendEntry(e);
    showToast(ok ? "Username sent" : "Send failed");
  } else if (action == 1) {
    e.sendMode = static_cast<uint8_t>(SendMode::Password);
    ok = gHid.sendEntry(e);
    showToast(ok ? "Password sent" : "Send failed");
  } else if (action == 2) {
    e.sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
    ok = gHid.sendEntry(e);
    showToast(ok ? "Credentials sent" : "Send failed");
  } else if (action == 3) {
    if (e.totpSecret[0] && gTotp.getCode(e.totpSecret, gTotpCode)) {
      gScreen = Screen::Totp;
      return;
    }
    showToast("No valid TOTP", 1800);
  } else if (action == 4) {
    e.favorite = !e.favorite;
    gVault.addOrUpdate(gCurrentEntryIndex, e);
    showToast(e.favorite ? "Marked favorite" : "Favorite removed");
  }
}

void openSelectedListEntry() {
  int idx = resolveListSelection();
  if (idx < 0) return;
  gPreviousListScreen = gScreen;
  gCurrentEntryIndex = idx;
  gActionIndex = 0;
  gScreen = Screen::Actions;
}

void handleOkShort() {
  gLastInteractionMs = millis();
  if (gScreen == Screen::Lock) {
    if (millis() < gPinPenaltyUntil) return;
    if (gPinBuffer.length() >= kPinLength) return;
    char c = (gPinBuffer.length() == 0) ? '0' : gPinBuffer[gPinBuffer.length() - 1];
    c = (c == '9') ? '0' : c + 1;
    if (gPinBuffer.length() == 0) gPinBuffer += c;
    else gPinBuffer.setCharAt(gPinBuffer.length() - 1, c);
    renderCurrentScreen();
    return;
  }
  if (gScreen == Screen::Home) moveHome(+1);
  else if (gScreen == Screen::Accounts || gScreen == Screen::Favorites) {
    uint16_t c = currentListCount();
    if (c) gListIndex = (gListIndex + 1) % c;
  } else if (gScreen == Screen::Actions) {
    gActionIndex = (gActionIndex + 1) % 5;
  } else if (gScreen == Screen::Settings) {
    gSettingsIndex = (gSettingsIndex + 1) % 5;
  }
  renderCurrentScreen();
}

void handleBackShort() {
  gLastInteractionMs = millis();
  if (gScreen == Screen::Lock) {
    if (millis() < gPinPenaltyUntil) return;
    if (gPinBuffer.length() < kPinLength) {
      gPinBuffer += '0';
    }
    renderCurrentScreen();
    return;
  }
  if (gScreen == Screen::Home) moveHome(-1);
  else if (gScreen == Screen::Accounts || gScreen == Screen::Favorites) {
    uint16_t c = currentListCount();
    if (c) gListIndex = (gListIndex == 0 ? c - 1 : gListIndex - 1);
  } else if (gScreen == Screen::Actions) {
    gActionIndex = (gActionIndex == 0 ? 4 : gActionIndex - 1);
  } else if (gScreen == Screen::Settings) {
    gSettingsIndex = (gSettingsIndex == 0 ? 4 : gSettingsIndex - 1);
  }
  renderCurrentScreen();
}

void handleOkLong() {
  gLastInteractionMs = millis();
  if (gScreen == Screen::Lock) {
    if (millis() < gPinPenaltyUntil) return;
    if (gPinBuffer.length() != kPinLength) return;
    if (gVault.unlock(gPinBuffer)) {
      gPinBuffer = "";
      gPinAttemptsLeft = kMaxPinAttempts;
      gScreen = Screen::Home;
      showToast("Unlocked");
      renderCurrentScreen();
      return;
    }
    gPinBuffer = "";
    if (gPinAttemptsLeft > 0) --gPinAttemptsLeft;
    showToast("Wrong PIN", 1200);
    if (gPinAttemptsLeft == 0) {
      gPinAttemptsLeft = kMaxPinAttempts;
      gPinPenaltyUntil = millis() + kPinLockPenaltyMs;
    }
    renderCurrentScreen();
    return;
  }

  if (gScreen == Screen::Home) {
    if (gHomeIndex == 0) {
      gScreen = Screen::Favorites;
      gListIndex = 0;
    } else if (gHomeIndex == 1) {
      gScreen = Screen::Accounts;
      gListIndex = 0;
    } else if (gHomeIndex == 2) {
      int idx = heroFavorite() ? gVault.favoriteIndexAt(0) : (gVault.count() ? 0 : -1);
      if (idx >= 0) {
        gCurrentEntryIndex = idx;
        if (gVault.entry(idx).totpSecret[0] && gTotp.getCode(gVault.entry(idx).totpSecret, gTotpCode)) {
          gScreen = Screen::Totp;
        } else {
          showToast("Selected account has no TOTP", 1800);
        }
      }
    } else if (gHomeIndex == 3) {
      gScreen = Screen::Settings;
      gSettingsIndex = 0;
    } else if (gHomeIndex == 4) {
      openPortal();
    }
    renderCurrentScreen();
    return;
  }

  if (gScreen == Screen::Accounts || gScreen == Screen::Favorites) {
    openSelectedListEntry();
    renderCurrentScreen();
    return;
  }

  if (gScreen == Screen::Actions) {
    runActionForCurrentEntry(gActionIndex);
    renderCurrentScreen();
    return;
  }

  if (gScreen == Screen::Totp) {
    if (gTotpCode[0]) {
      bool ok = gHid.sendText(gTotpCode, false);
      showToast(ok ? "TOTP sent" : "TOTP send failed");
      renderCurrentScreen();
    }
    return;
  }

  if (gScreen == Screen::Settings) {
    if (gSettingsIndex == 0) {
      openPortal();
    } else if (gSettingsIndex == 1) {
      bool ok = syncTimeNow();
      showToast(ok ? "Time synced" : "Time sync failed", 1800);
    } else if (gSettingsIndex == 2) {
      gSettings.theme = (gSettings.theme + 1) % 3;
      saveSettings(gSettings);
      showToast("Theme updated");
    } else if (gSettingsIndex == 3) {
      gSettings.hidMode = (gSettings.hidMode + 1) % 3;
      saveSettings(gSettings);
      showToast("HID mode updated");
    } else if (gSettingsIndex == 4) {
      lockDevice();
    }
    renderCurrentScreen();
    return;
  }

  if (gScreen == Screen::Portal) {
    if (!gPortalPassword.isEmpty()) {
      gHid.sendText(gPortalPassword, false);
      showToast("Portal password typed", 1800);
      renderCurrentScreen();
    }
  }
}

void handleBackLong() {
  gLastInteractionMs = millis();
  if (gScreen == Screen::Lock) {
    gPinBuffer = "";
    renderCurrentScreen();
    return;
  }
  if (gScreen == Screen::Portal && gPortal) {
    gPortal->stop();
    gScreen = Screen::Home;
    renderCurrentScreen();
    return;
  }
  if (gScreen == Screen::Actions) {
    gScreen = gPreviousListScreen;
  } else if (gScreen == Screen::Totp) {
    gScreen = Screen::Actions;
  } else if (gScreen == Screen::Accounts || gScreen == Screen::Favorites || gScreen == Screen::Settings) {
    gScreen = Screen::Home;
  } else if (gScreen == Screen::Home) {
    lockDevice();
  }
  renderCurrentScreen();
}

void updateButton(ButtonState& b, void (*shortCb)(), void (*longCb)()) {
  bool raw = digitalRead(b.pin);
  uint32_t now = millis();
  if (raw != b.lastStable) {
    b.lastChange = now;
    b.lastStable = raw;
  }
  if ((now - b.lastChange) > kDebounceMs && raw != b.stable) {
    b.stable = raw;
    if (b.stable == LOW) {
      b.pressed = true;
      b.longFired = false;
      b.pressStart = now;
    } else if (b.pressed) {
      if (!b.longFired && shortCb) shortCb();
      b.pressed = false;
      b.longFired = false;
    }
  }
  if (b.pressed && !b.longFired && (now - b.pressStart) > kLongPressMs) {
    b.longFired = true;
    if (longCb) longCb();
  }
}

}  // namespace

void setup() {
  pinMode(kBtnOk, INPUT_PULLUP);
  pinMode(kBtnBack, INPUT_PULLUP);
  Serial.begin(115200);
  delay(120);

  loadSettings();
  gBootApPassword = generateBootPortalPassword();
  applyBrightness(gSettings.brightness);
  gUi.setTheme(gSettings.theme);
  gUi.begin();
  gUi.boot(gSettings.deviceName);

  gVault.begin();
  ensureUnlockOnFirstBoot();

  gHid.begin(gSettings.bleName);
  gHid.setMode(static_cast<HidMode>(gSettings.hidMode));
  delay(kUsbReadyDelayMs);

  static PortalServer portal(gVault, gSettings);
  gPortal = &portal;

  gScreen = Screen::Lock;
  gLastInteractionMs = millis();
  renderCurrentScreen();
}

void loop() {
  if (gPortal) gPortal->loop();

  if (gVault.isUnlocked() && gSettings.autoLockSec > 0 &&
      millis() - gLastInteractionMs > static_cast<uint32_t>(gSettings.autoLockSec) * 1000UL) {
    lockDevice();
    renderCurrentScreen();
  }

  if (gScreen == Screen::Totp && gCurrentEntryIndex >= 0) {
    if (gTotp.getCode(gVault.entry(gCurrentEntryIndex).totpSecret, gTotpCode)) {
      renderCurrentScreen();
    }
  }

  updateButton(gBtnOk, handleOkShort, handleOkLong);
  updateButton(gBtnBack, handleBackShort, handleBackLong);

  static uint32_t lastFrame = 0;
  if (millis() - lastFrame > 1000 && gScreen == Screen::Portal) {
    renderCurrentScreen();
    lastFrame = millis();
  }

  delay(10);
}
