#pragma once

#include <Arduino.h>
#include "BoardProfile.h"

namespace drp {

static constexpr const char* kFirmwareVersion = "2.0.0";
static constexpr const char* kPrefsNs = "drp2";
static constexpr const char* kDefaultDeviceName = "Dr. Passwords V2";
static constexpr const char* kDefaultApSsid = "Dr. Passwords";
static constexpr const char* kDefaultApPassword = "";
static constexpr const char* kDefaultBleName = "Dr. Passwords V2 BLE";

static constexpr uint8_t kBtnOk = DRP_BTN_OK_PIN;
static constexpr uint8_t kBtnBack = DRP_BTN_BACK_PIN;
static constexpr uint8_t kTftRotation = DRP_TFT_ROTATION;
static constexpr uint8_t kBacklightPin = DRP_BACKLIGHT_PIN;
static constexpr uint8_t kBacklightPowerPin = DRP_BACKLIGHT_POWER_PIN;
static constexpr uint8_t kBacklightChannel = 0;
static constexpr uint16_t kMaxEntries = 96;
static constexpr uint16_t kMaxNameLen = 40;
static constexpr uint16_t kMaxSiteLen = 96;
static constexpr uint16_t kMaxUserLen = 80;
static constexpr uint16_t kMaxPassLen = 128;
static constexpr uint16_t kMaxTotpLen = 128;
static constexpr uint8_t kPinLength = 4;
static constexpr uint32_t kDebounceMs = 35;
static constexpr uint32_t kLongPressMs = 650;
static constexpr uint32_t kUsbReadyDelayMs = 900;
static constexpr uint32_t kPortalAutoStopMs = 10UL * 60UL * 1000UL;
static constexpr uint32_t kPortalSessionMs = 10UL * 60UL * 1000UL;
static constexpr uint32_t kToastMs = 1600;
static constexpr uint32_t kPinLockPenaltyMs = 3000;
static constexpr uint8_t kMaxPinAttempts = 5;
static constexpr uint32_t kKdfIterations = 80000;
static constexpr uint8_t kTotpDigits = 6;
static constexpr uint8_t kTotpPeriodSec = 30;
static constexpr uint8_t kPortalCodeLength = 6;
static constexpr uint8_t kDefaultBrightness = 210;

static constexpr const char* kNtp1 = "pool.ntp.org";
static constexpr const char* kNtp2 = "time.google.com";
static constexpr long kGmtOffsetSec = 3 * 3600;
static constexpr int kDaylightOffsetSec = 0;

#if __has_include(<BleKeyboard.h>)
#define DRP_HAS_BLE_KEYBOARD 1
#else
#define DRP_HAS_BLE_KEYBOARD 0
#endif

enum class SendMode : uint8_t {
  Username = 0,
  Password = 1,
  UsernameTabPassword = 2,
  PasswordEnter = 3,
  TotpOnly = 4
};

enum class HidMode : uint8_t {
  UsbOnly = 0,
  BleOnly = 1,
  UsbAndBle = 2
};

enum class Screen : uint8_t {
  Boot,
  Lock,
  Home,
  Accounts,
  Favorites,
  Actions,
  Totp,
  Settings,
  Portal,
  Message
};

struct VaultEntry {
  char name[kMaxNameLen];
  char site[kMaxSiteLen];
  char username[kMaxUserLen];
  char password[kMaxPassLen];
  char totpSecret[kMaxTotpLen];
  bool favorite;
  uint8_t sendMode;
};

struct DeviceSettings {
  char deviceName[32];
  char apSsid[32];
  char apPassword[32];
  char bleName[32];
  char wifiSsid[32];
  char wifiPassword[64];
  uint8_t theme;
  uint8_t hidMode;
  uint8_t brightness;
  uint16_t autoLockSec;
  bool requireConfirmSend;
  bool portalEnabled;
};

inline void safeCopy(char* dst, const String& src, size_t size) {
  if (!dst || size == 0) return;
  src.substring(0, size - 1).toCharArray(dst, size);
  dst[size - 1] = '\0';
}

inline String repeatChar(char c, size_t count) {
  String out;
  out.reserve(count);
  for (size_t i = 0; i < count; ++i) out += c;
  return out;
}

inline String maskSecret(const char* text, size_t keepLeft = 2, size_t keepRight = 2) {
  String s = text ? String(text) : String();
  if (s.isEmpty()) return String();
  if (s.length() <= keepLeft + keepRight) return repeatChar('*', s.length());
  String out = s.substring(0, keepLeft);
  out += repeatChar('*', s.length() - keepLeft - keepRight);
  out += s.substring(s.length() - keepRight);
  return out;
}

inline const char* hidModeLabel(HidMode mode) {
  switch (mode) {
    case HidMode::UsbOnly: return "USB";
    case HidMode::BleOnly: return "BLE";
    case HidMode::UsbAndBle: return "DUAL";
    default: return "?";
  }
}

inline String hostLabel(const char* site) {
  String s = site ? String(site) : String();
  if (s.isEmpty()) return String();
  s.replace("https://", "");
  s.replace("http://", "");
  int slash = s.indexOf('/');
  if (slash >= 0) s = s.substring(0, slash);
  if (s.startsWith("www.")) s.remove(0, 4);
  return s;
}

}  // namespace drp
