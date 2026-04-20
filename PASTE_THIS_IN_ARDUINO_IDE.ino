// Dr. Passwords V2 - Full single-file Arduino IDE sketch
// Target board: LILYGO T-Display-S3 (ESP32-S3, ST7789 170x320)
// Note: install required libraries listed in README_ARDUINO_IDE.md before compiling.

#include <Arduino.h>
#include <vector>
#include <functional>
#include <Preferences.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <TFT_eSPI.h>
#include <ArduinoJson.h>
#include <time.h>
#include "USB.h"
#include "USBHIDKeyboard.h"
#if __has_include(<BleKeyboard.h>)
#include <BleKeyboard.h>
#endif
#include <esp_system.h>
#include <mbedtls/gcm.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <cstring>
#include <ctype.h>

// ===== BoardProfile.h =====

#ifndef DRP_BOARD_PROFILE
#define DRP_BOARD_PROFILE DRP_PROFILE_LILYGO_T_DISPLAY_S3
#endif

#define DRP_PROFILE_GENERIC_ORIGINAL 0
#define DRP_PROFILE_LILYGO_T_DISPLAY_S3 1
#define DRP_PROFILE_CUSTOM 99

#if DRP_BOARD_PROFILE == DRP_PROFILE_GENERIC_ORIGINAL
  #define DRP_PROFILE_NAME "Generic original"
  #define DRP_BTN_OK_PIN 0
  #define DRP_BTN_BACK_PIN 14
  #define DRP_TFT_ROTATION 1
  #define DRP_BACKLIGHT_PIN 38
  #define DRP_BACKLIGHT_POWER_PIN 15
#elif DRP_BOARD_PROFILE == DRP_PROFILE_LILYGO_T_DISPLAY_S3
  // LILYGO T-Display-S3 official mappings.
  // - BOOT button is GPIO0
  // - second user button is GPIO14
  // - backlight power gate is GPIO15 and should be HIGH
  // - TFT backlight PWM pin is GPIO38
  #define DRP_PROFILE_NAME "LILYGO T-Display-S3"
  #define DRP_BTN_OK_PIN 0
  #define DRP_BTN_BACK_PIN 14
  #define DRP_TFT_ROTATION 1
  #define DRP_BACKLIGHT_PIN 38
  #define DRP_BACKLIGHT_POWER_PIN 15
#elif DRP_BOARD_PROFILE == DRP_PROFILE_CUSTOM
  #ifndef DRP_BTN_OK_PIN
    #define DRP_BTN_OK_PIN 0
  #endif
  #ifndef DRP_BTN_BACK_PIN
    #define DRP_BTN_BACK_PIN 14
  #endif
  #ifndef DRP_TFT_ROTATION
    #define DRP_TFT_ROTATION 1
  #endif
  #ifndef DRP_BACKLIGHT_PIN
    #define DRP_BACKLIGHT_PIN 38
  #endif
  #ifndef DRP_BACKLIGHT_POWER_PIN
    #define DRP_BACKLIGHT_POWER_PIN 15
  #endif
  #define DRP_PROFILE_NAME "Custom"
#else
  #error Unsupported DRP_BOARD_PROFILE
#endif

// ===== Config.h =====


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

// ===== CryptoUtils.h =====


namespace drp {

bool deriveKeyFromPin(const String& pin, const uint8_t* salt, size_t saltLen, uint32_t iterations, uint8_t outKey[32]);
bool createVerifier(const uint8_t key[32], const uint8_t* salt, size_t saltLen, uint8_t verifier[32]);
bool aesGcmEncrypt(const uint8_t key[32], const uint8_t* plaintext, size_t plaintextLen,
                   std::vector<uint8_t>& ciphertext, uint8_t iv[12], uint8_t tag[16]);
bool aesGcmDecrypt(const uint8_t key[32], const uint8_t* ciphertext, size_t ciphertextLen,
                   const uint8_t iv[12], const uint8_t tag[16], std::vector<uint8_t>& plaintext);
String hexEncode(const uint8_t* data, size_t len);
bool hexDecode(const String& hex, std::vector<uint8_t>& out);
void randomBytes(uint8_t* data, size_t len);
void secureZero(void* data, size_t len);

}  // namespace drp

// ===== HidService.h =====

#if DRP_HAS_BLE_KEYBOARD
#endif

namespace drp {

class HidService {
 public:
  HidService();
  void begin(const char* bleName);
  void updateBleName(const char* bleName);
  bool bleSupported() const;
  bool bleConnected() const;
  void setMode(HidMode mode);
  HidMode mode() const;
  bool sendText(const String& text, bool pressEnter = false);
  bool sendKey(uint8_t keycode);
  bool sendTab();
  bool sendEntry(const VaultEntry& entry, const char* totpCode = nullptr);

 private:
  USBHIDKeyboard usbKeyboard_;
#if DRP_HAS_BLE_KEYBOARD
  BleKeyboard* bleKeyboard_ = nullptr;
#endif
  HidMode mode_ = HidMode::UsbOnly;
  bool sendUsbText(const String& text, bool pressEnter);
  bool sendBleText(const String& text, bool pressEnter);
};

}  // namespace drp

// ===== ImportParsers.h =====


namespace drp {

enum class CsvImportKind : uint8_t {
  Auto = 0,
  Chrome = 1,
  Apple = 2,
  OnePassword = 3,
  Bitwarden = 4,
  Generic = 5
};

struct CsvImportReport {
  std::vector<VaultEntry> entries;
  size_t parsedRows = 0;
  size_t skippedRows = 0;
  String detectedFormat;
};

bool parseImportedCsv(const String& csvText, CsvImportKind kind, CsvImportReport& report, String& errorOut);
const char* csvImportKindLabel(CsvImportKind kind);

}  // namespace drp

// ===== PortalServer.h =====


#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <functional>
#include <vector>
#include "Config.h"
#include "ImportParsers.h"
#include "VaultManager.h"

namespace drp {

class PortalServer {
 public:
  using SaveSettingsCallback = std::function<void(const DeviceSettings&)>;
  using ChangePinCallback = std::function<bool(const String&, const String&)>;
  using SyncTimeCallback = std::function<bool()>;
  using SendActionCallback = std::function<bool(int, uint8_t)>;
  using SetTimeCallback = std::function<bool(uint32_t)>;

  PortalServer(VaultManager& vault, DeviceSettings& settings);
  void begin(const String& portalPassword, const String& portalCode,
             SaveSettingsCallback settingsCb, ChangePinCallback pinCb, SyncTimeCallback syncCb,
             SendActionCallback sendCb, SetTimeCallback setTimeCb);
  void stop();
  void loop();
  bool active() const;
  uint32_t startedAt() const;
  String apIp() const;

 private:
  VaultManager& vault_;
  DeviceSettings& settings_;
  DNSServer dns_;
  WebServer server_;
  bool active_ = false;
  String portalPassword_;
  String portalCode_;
  String sessionToken_;
  uint32_t startedAt_ = 0;
  uint32_t lastAuthMs_ = 0;
  bool routesRegistered_ = false;
  std::vector<String> generatedPasswords_;
  SaveSettingsCallback settingsCb_;
  ChangePinCallback pinCb_;
  SyncTimeCallback syncCb_;
  SendActionCallback sendCb_;
  SetTimeCallback setTimeCb_;

  void registerRoutes();
  bool isAuthorized();
  void touchAuth();
  void renderLogin(const String& error = "");
  void renderHome();
  void renderEditForm(int index, const String& error = "");
  void renderGroup(const String& key);
  void renderEntryPage(int index, const String& message = "", bool error = false);
  void renderBackup(const String& message = "", bool error = false, const String& exported = "");
  void renderImportPage(const String& message = "", bool error = false, const String& detected = "", size_t parsed = 0, size_t accepted = 0);
  void renderSettings(const String& message = "", bool error = false);
  String pageShell(const String& title, const String& body);
  String htmlEscape(const String& in);
  String randomToken(size_t length = 24);
  String generateStrongPassword(size_t length);
};

}  // namespace drp

// ===== Theme.h =====


namespace drp {

struct ThemePalette {
  uint16_t bg;
  uint16_t panel;
  uint16_t panelAlt;
  uint16_t text;
  uint16_t muted;
  uint16_t accent;
  uint16_t accent2;
  uint16_t danger;
  uint16_t success;
  uint16_t border;
  uint16_t selection;
};

inline ThemePalette getTheme(uint8_t index) {
  switch (index % 3) {
    case 1:
      return {TFT_BLACK, 0x10A2, 0x18C4, TFT_WHITE, 0xBDF7, 0x36DF, 0x865F, 0xF8C5, 0x3666, 0x31A6, 0x18C4};
    case 2:
      return {0x0841, 0x10C3, 0x1905, TFT_WHITE, 0xBDF7, 0xFD20, 0xFEA0, 0xF800, 0x07E0, 0x39E7, 0x18C4};
    case 0:
    default:
      return {0x0000, 0x10A2, 0x18E3, TFT_WHITE, 0xBDF7, 0xBE80, 0x4E7F, 0xF8A5, 0x3666, 0x31A6, 0x18C4};
  }
}

}  // namespace drp

// ===== TotpService.h =====


#pragma once

#include <Arduino.h>

namespace drp {

class TotpService {
 public:
  bool syncTime(const char* ssid, const char* password);
  bool setUnixTime(uint32_t epoch);
  bool isTimeValid() const;
  uint32_t unixTime() const;
  uint8_t secondsRemaining() const;
  bool getCode(const char* base32Secret, char outCode[8]);

 private:
  uint32_t baseEpoch_ = 0;
  uint32_t baseMillis_ = 0;
  bool manualTimeValid_ = false;
};

}  // namespace drp

// ===== UiRenderer.h =====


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

// ===== VaultManager.h =====


namespace drp {

class VaultManager {
 public:
  bool begin();
  bool hasPin() const;
  bool createOrReset(const String& pin);
  bool unlock(const String& pin);
  void lock();
  bool isUnlocked() const;
  bool save();

  size_t count() const;
  VaultEntry& entry(size_t index);
  const VaultEntry& entry(size_t index) const;
  bool addOrUpdate(int index, const VaultEntry& value);
  bool remove(size_t index);
  int favoriteCount() const;
  int favoriteIndexAt(int position) const;
  bool importEntries(const std::vector<VaultEntry>& values, bool replaceExisting, size_t& acceptedCount, String& errorOut);

  bool changePin(const String& oldPin, const String& newPin);
  String exportBackup(const String& backupPassphrase);
  bool importBackup(const String& backupPassphrase, const String& payload, String& errorOut);

 private:
  Preferences prefs_;
  bool unlocked_ = false;
  bool pinConfigured_ = false;
  uint8_t key_[32] = {0};
  VaultEntry entries_[kMaxEntries] = {};
  size_t entryCount_ = 0;

  bool loadEncryptedVault();
  bool savePinMetadata(const uint8_t* salt, size_t saltLen, const uint8_t verifier[32]);
  bool loadPinMetadata(std::vector<uint8_t>& salt, std::vector<uint8_t>& verifier) const;
  String serializeVaultJson() const;
  bool deserializeVaultJson(const String& json);
  void clearEntries();
  int findExistingImportMatch(const VaultEntry& value) const;
};

}  // namespace drp

// ===== CryptoUtils.cpp =====


namespace drp {

bool deriveKeyFromPin(const String& pin, const uint8_t* salt, size_t saltLen, uint32_t iterations, uint8_t outKey[32]) {
  if (!salt || saltLen == 0 || !outKey) return false;

  const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (!info) return false;

  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  int rc = mbedtls_md_setup(&ctx, info, 1);
  if (rc == 0) {
    rc = mbedtls_pkcs5_pbkdf2_hmac(&ctx,
                                   reinterpret_cast<const unsigned char*>(pin.c_str()), pin.length(),
                                   salt, saltLen,
                                   iterations,
                                   32,
                                   outKey);
  }
  mbedtls_md_free(&ctx);
  return rc == 0;
}

bool createVerifier(const uint8_t key[32], const uint8_t* salt, size_t saltLen, uint8_t verifier[32]) {
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  if (mbedtls_sha256_starts_ret(&ctx, 0) != 0) return false;
  mbedtls_sha256_update_ret(&ctx, key, 32);
  mbedtls_sha256_update_ret(&ctx, salt, saltLen);
  const char* marker = "drp2-pin-verifier";
  mbedtls_sha256_update_ret(&ctx, reinterpret_cast<const uint8_t*>(marker), strlen(marker));
  bool ok = mbedtls_sha256_finish_ret(&ctx, verifier) == 0;
  mbedtls_sha256_free(&ctx);
  return ok;
}

bool aesGcmEncrypt(const uint8_t key[32], const uint8_t* plaintext, size_t plaintextLen,
                   std::vector<uint8_t>& ciphertext, uint8_t iv[12], uint8_t tag[16]) {
  ciphertext.assign(plaintextLen, 0);
  randomBytes(iv, 12);
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  if (mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 256) != 0) {
    mbedtls_gcm_free(&ctx);
    return false;
  }
  int rc = mbedtls_gcm_crypt_and_tag(&ctx, MBEDTLS_GCM_ENCRYPT, plaintextLen, iv, 12,
                                     nullptr, 0,
                                     plaintext, ciphertext.data(),
                                     16, tag);
  mbedtls_gcm_free(&ctx);
  return rc == 0;
}

bool aesGcmDecrypt(const uint8_t key[32], const uint8_t* ciphertext, size_t ciphertextLen,
                   const uint8_t iv[12], const uint8_t tag[16], std::vector<uint8_t>& plaintext) {
  plaintext.assign(ciphertextLen, 0);
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  if (mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 256) != 0) {
    mbedtls_gcm_free(&ctx);
    return false;
  }
  int rc = mbedtls_gcm_auth_decrypt(&ctx, ciphertextLen, iv, 12,
                                    nullptr, 0,
                                    tag, 16,
                                    ciphertext, plaintext.data());
  mbedtls_gcm_free(&ctx);
  return rc == 0;
}

String hexEncode(const uint8_t* data, size_t len) {
  static const char* kHex = "0123456789abcdef";
  String out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; ++i) {
    out += kHex[(data[i] >> 4) & 0x0F];
    out += kHex[data[i] & 0x0F];
  }
  return out;
}

static int fromHexChar(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool hexDecode(const String& hex, std::vector<uint8_t>& out) {
  if (hex.length() % 2 != 0) return false;
  out.clear();
  out.reserve(hex.length() / 2);
  for (size_t i = 0; i < hex.length(); i += 2) {
    int hi = fromHexChar(hex[i]);
    int lo = fromHexChar(hex[i + 1]);
    if (hi < 0 || lo < 0) return false;
    out.push_back(static_cast<uint8_t>((hi << 4) | lo));
  }
  return true;
}

void randomBytes(uint8_t* data, size_t len) {
  esp_fill_random(data, len);
}

void secureZero(void* data, size_t len) {
  volatile uint8_t* p = reinterpret_cast<volatile uint8_t*>(data);
  while (len--) *p++ = 0;
}

}  // namespace drp

// ===== HidService.cpp =====

namespace drp {

HidService::HidService()
#if DRP_HAS_BLE_KEYBOARD
    : bleKeyboard_(nullptr)
#endif
{
}

void HidService::begin(const char* bleName) {
  usbKeyboard_.begin();
  USB.begin();
#if DRP_HAS_BLE_KEYBOARD
  if (bleKeyboard_) {
    delete bleKeyboard_;
    bleKeyboard_ = nullptr;
  }
  bleKeyboard_ = new BleKeyboard(bleName && bleName[0] ? bleName : "Dr Passwords BLE", "Dr Passwords", 100);
  bleKeyboard_->begin();
#else
  (void)bleName;
#endif
}

void HidService::updateBleName(const char* bleName) {
#if DRP_HAS_BLE_KEYBOARD
  if (bleName && bleName[0]) {
    begin(bleName);
  }
#else
  (void)bleName;
#endif
}

bool HidService::bleSupported() const {
#if DRP_HAS_BLE_KEYBOARD
  return true;
#else
  return false;
#endif
}

bool HidService::bleConnected() const {
#if DRP_HAS_BLE_KEYBOARD
  return bleKeyboard_ && bleKeyboard_->isConnected();
#else
  return false;
#endif
}

void HidService::setMode(HidMode mode) { mode_ = mode; }
HidMode HidService::mode() const { return mode_; }

bool HidService::sendUsbText(const String& text, bool pressEnter) {
  usbKeyboard_.print(text);
  if (pressEnter) usbKeyboard_.write(KEY_RETURN);
  return true;
}

bool HidService::sendBleText(const String& text, bool pressEnter) {
#if DRP_HAS_BLE_KEYBOARD
  if (!bleKeyboard_ || !bleKeyboard_->isConnected()) return false;
  bleKeyboard_->print(text);
  if (pressEnter) bleKeyboard_->write(KEY_RETURN);
  return true;
#else
  (void)text;
  (void)pressEnter;
  return false;
#endif
}

bool HidService::sendText(const String& text, bool pressEnter) {
  bool ok = false;
  if (mode_ == HidMode::UsbOnly || mode_ == HidMode::UsbAndBle) {
    ok |= sendUsbText(text, pressEnter);
  }
  if (mode_ == HidMode::BleOnly || mode_ == HidMode::UsbAndBle) {
    ok |= sendBleText(text, pressEnter);
  }
  return ok;
}

bool HidService::sendKey(uint8_t keycode) {
  bool ok = false;
  if (mode_ == HidMode::UsbOnly || mode_ == HidMode::UsbAndBle) {
    usbKeyboard_.write(keycode);
    ok = true;
  }
#if DRP_HAS_BLE_KEYBOARD
  if ((mode_ == HidMode::BleOnly || mode_ == HidMode::UsbAndBle) && bleKeyboard_ && bleKeyboard_->isConnected()) {
    bleKeyboard_->write(keycode);
    ok = true;
  }
#endif
  return ok;
}

bool HidService::sendTab() { return sendKey(KEY_TAB); }

bool HidService::sendEntry(const VaultEntry& entry, const char* totpCode) {
  SendMode mode = static_cast<SendMode>(entry.sendMode);
  switch (mode) {
    case SendMode::Username:
      return sendText(entry.username, false);
    case SendMode::Password:
      return sendText(entry.password, false);
    case SendMode::UsernameTabPassword:
      if (!sendText(entry.username, false)) return false;
      delay(35);
      if (!sendTab()) return false;
      delay(35);
      return sendText(entry.password, false);
    case SendMode::PasswordEnter:
      return sendText(entry.password, true);
    case SendMode::TotpOnly:
      if (!totpCode || !totpCode[0]) return false;
      return sendText(totpCode, false);
    default:
      return false;
  }
}

}  // namespace drp

// ===== ImportParsers.cpp =====


namespace drp {
namespace {

using Row = std::vector<String>;

String trimCopy(String s) {
  s.trim();
  return s;
}

String normalizeHeader(const String& raw) {
  String out;
  out.reserve(raw.length());
  for (size_t i = 0; i < raw.length(); ++i) {
    char c = raw[i];
    if (isalnum(static_cast<unsigned char>(c))) out += static_cast<char>(tolower(c));
  }
  return out;
}

bool hasAny(const String& header, const std::initializer_list<const char*> patterns) {
  for (const char* p : patterns) {
    if (header == p) return true;
  }
  return false;
}

String extractField(const Row& row, int idx) {
  if (idx < 0 || static_cast<size_t>(idx) >= row.size()) return String();
  return trimCopy(row[idx]);
}

String hostnameFromUrl(String url) {
  url.trim();
  if (url.isEmpty()) return String();
  url.replace("https://", "");
  url.replace("http://", "");
  int slash = url.indexOf('/');
  if (slash >= 0) url = url.substring(0, slash);
  if (url.startsWith("www.")) url.remove(0, 4);
  return url;
}

String queryValue(const String& text, const String& key) {
  int start = text.indexOf(key + "=");
  if (start < 0) return String();
  start += key.length() + 1;
  int end = text.indexOf('&', start);
  String value = end < 0 ? text.substring(start) : text.substring(start, end);
  value.replace("%3D", "=");
  value.replace("%3d", "=");
  value.replace("%20", " ");
  value.replace("%2F", "/");
  value.replace("%2f", "/");
  return value;
}

String normalizeTotpSecret(String raw) {
  raw.trim();
  if (raw.isEmpty()) return String();

  if (raw.startsWith("otpauth://")) {
    raw = queryValue(raw, "secret");
  }

  raw.replace(" ", "");
  raw.replace("-", "");
  raw.replace("\r", "");
  raw.replace("\n", "");
  raw.toUpperCase();

  if (raw.isEmpty()) return String();
  for (size_t i = 0; i < raw.length(); ++i) {
    char c = raw[i];
    bool valid = (c >= 'A' && c <= 'Z') || (c >= '2' && c <= '7') || c == '=';
    if (!valid) return String();
  }
  return raw;
}

bool parseCsvRows(const String& text, std::vector<Row>& rows) {
  rows.clear();
  Row row;
  String cell;
  bool inQuotes = false;

  for (size_t i = 0; i < text.length(); ++i) {
    char c = text[i];
    if (inQuotes) {
      if (c == '"') {
        if (i + 1 < text.length() && text[i + 1] == '"') {
          cell += '"';
          ++i;
        } else {
          inQuotes = false;
        }
      } else {
        cell += c;
      }
      continue;
    }

    if (c == '"') {
      inQuotes = true;
    } else if (c == ',') {
      row.push_back(cell);
      cell = "";
    } else if (c == '\n') {
      row.push_back(cell);
      cell = "";
      rows.push_back(row);
      row.clear();
    } else if (c == '\r') {
      continue;
    } else {
      cell += c;
    }
  }

  if (inQuotes) return false;
  if (!cell.isEmpty() || !row.empty()) {
    row.push_back(cell);
    rows.push_back(row);
  }
  return !rows.empty();
}

struct HeaderMap {
  int name = -1;
  int site = -1;
  int user = -1;
  int pass = -1;
  int totp = -1;
  int notes = -1;
};

HeaderMap mapHeaders(const Row& header) {
  HeaderMap m;
  for (size_t i = 0; i < header.size(); ++i) {
    String h = normalizeHeader(header[i]);
    if (m.name < 0 && hasAny(h, {"name", "title", "itemname", "account", "accountname", "loginname"})) m.name = i;
    else if (m.site < 0 && hasAny(h, {"url", "website", "websiteurl", "loginuri", "uri", "site", "loginurl"})) m.site = i;
    else if (m.user < 0 && hasAny(h, {"username", "user", "loginusername", "email", "accountusername"})) m.user = i;
    else if (m.pass < 0 && hasAny(h, {"password", "pass", "loginpassword", "accountpassword"})) m.pass = i;
    else if (m.totp < 0 && hasAny(h, {"totp", "logintotp", "otpauth", "otpauthuri", "onetimepassword", "verificationcode", "onetimecode"})) m.totp = i;
    else if (m.notes < 0 && hasAny(h, {"note", "notes", "memo"})) m.notes = i;
  }
  return m;
}

String detectFormat(const Row& header) {
  bool hasLoginUri = false;
  bool hasLoginUser = false;
  bool hasLoginPass = false;
  bool hasOtpAuth = false;
  bool hasTitle = false;
  bool hasUrl = false;
  bool hasName = false;

  for (const String& raw : header) {
    String h = normalizeHeader(raw);
    if (h == "loginuri") hasLoginUri = true;
    if (h == "loginusername") hasLoginUser = true;
    if (h == "loginpassword") hasLoginPass = true;
    if (h == "otpauth" || h == "otpauthuri") hasOtpAuth = true;
    if (h == "title") hasTitle = true;
    if (h == "url") hasUrl = true;
    if (h == "name") hasName = true;
  }

  if (hasLoginUri && hasLoginUser && hasLoginPass) return "Bitwarden";
  if (hasTitle && hasOtpAuth) return "1Password / Apple style";
  if (hasName && hasUrl) return "Chrome/Google style";
  if (hasUrl) return "Generic URL/username/password";
  return "Generic CSV";
}

String chooseName(const String& name, const String& site, const String& user, size_t rowIndex) {
  String trimmedName = trimCopy(name);
  if (!trimmedName.isEmpty()) return trimmedName;
  String host = hostnameFromUrl(site);
  if (!host.isEmpty()) return host;
  if (!user.isEmpty()) return user;
  return "Imported " + String(rowIndex + 1);
}

uint8_t chooseMode(const String& user, const String& pass, const String& totp) {
  if (!user.isEmpty() && !pass.isEmpty()) return static_cast<uint8_t>(SendMode::UsernameTabPassword);
  if (!pass.isEmpty()) return static_cast<uint8_t>(SendMode::Password);
  if (!totp.isEmpty()) return static_cast<uint8_t>(SendMode::TotpOnly);
  return static_cast<uint8_t>(SendMode::Username);
}

bool appendEntry(const Row& row, const HeaderMap& map, CsvImportReport& report) {
  String name = extractField(row, map.name);
  String site = extractField(row, map.site);
  String user = extractField(row, map.user);
  String pass = extractField(row, map.pass);
  String totp = normalizeTotpSecret(extractField(row, map.totp));
  if (totp.isEmpty() && map.notes >= 0) {
    String notes = extractField(row, map.notes);
    int pos = notes.indexOf("otpauth://");
    if (pos >= 0) totp = normalizeTotpSecret(notes.substring(pos));
  }

  if (name.isEmpty() && site.isEmpty() && user.isEmpty() && pass.isEmpty() && totp.isEmpty()) {
    report.skippedRows++;
    return true;
  }
  if (user.isEmpty() && pass.isEmpty() && totp.isEmpty()) {
    report.skippedRows++;
    return true;
  }

  VaultEntry entry = {};
  safeCopy(entry.name, chooseName(name, site, user, report.parsedRows).substring(0, kMaxNameLen - 1), sizeof(entry.name));
  safeCopy(entry.site, hostnameFromUrl(site), sizeof(entry.site));
  safeCopy(entry.username, user, sizeof(entry.username));
  safeCopy(entry.password, pass, sizeof(entry.password));
  safeCopy(entry.totpSecret, totp, sizeof(entry.totpSecret));
  entry.favorite = false;
  entry.sendMode = chooseMode(user, pass, totp);
  report.entries.push_back(entry);
  report.parsedRows++;
  return true;
}

}  // namespace

const char* csvImportKindLabel(CsvImportKind kind) {
  switch (kind) {
    case CsvImportKind::Auto: return "Auto";
    case CsvImportKind::Chrome: return "Chrome / Google";
    case CsvImportKind::Apple: return "Apple Passwords";
    case CsvImportKind::OnePassword: return "1Password";
    case CsvImportKind::Bitwarden: return "Bitwarden";
    case CsvImportKind::Generic: return "Generic CSV";
    default: return "Auto";
  }
}

bool parseImportedCsv(const String& csvText, CsvImportKind kind, CsvImportReport& report, String& errorOut) {
  report = CsvImportReport{};
  String text = csvText;
  text.trim();
  if (text.isEmpty()) {
    errorOut = "CSV text is empty.";
    return false;
  }

  std::vector<Row> rows;
  if (!parseCsvRows(text, rows) || rows.size() < 2) {
    errorOut = "Failed to parse CSV or file does not contain data rows.";
    return false;
  }

  const Row& header = rows.front();
  HeaderMap headerMap = mapHeaders(header);
  report.detectedFormat = detectFormat(header);

  if (headerMap.user < 0 && headerMap.pass < 0 && headerMap.totp < 0) {
    errorOut = "Could not detect username/password/TOTP columns in the CSV header.";
    return false;
  }

  (void)kind;
  for (size_t i = 1; i < rows.size(); ++i) {
    appendEntry(rows[i], headerMap, report);
  }

  if (report.entries.empty()) {
    errorOut = "No usable rows were found in the CSV.";
    return false;
  }
  errorOut = "";
  return true;
}

}  // namespace drp

// ===== PortalServer.cpp =====


#include "PortalServer.h"

#include <WiFi.h>

namespace drp {
namespace {

struct ProviderGroup {
  String key;
  String label;
  std::vector<int> indices;
};

const char* sendModeName(uint8_t mode) {
  switch (static_cast<SendMode>(mode)) {
    case SendMode::Username: return "Username";
    case SendMode::Password: return "Password";
    case SendMode::UsernameTabPassword: return "User + TAB + Pass";
    case SendMode::PasswordEnter: return "Password + Enter";
    case SendMode::TotpOnly: return "TOTP only";
    default: return "Unknown";
  }
}

const char* themeName(uint8_t theme) {
  switch (theme % 3) {
    case 1: return "Cyan";
    case 2: return "Amber";
    default: return "Graphite";
  }
}

String hostFromInput(const String& raw) {
  String s = raw;
  s.trim();
  s.toLowerCase();
  s.replace("https://", "");
  s.replace("http://", "");
  s.replace("www.", "");
  int at = s.indexOf('@');
  if (at >= 0) s = s.substring(at + 1);
  int slash = s.indexOf('/');
  if (slash >= 0) s = s.substring(0, slash);
  int q = s.indexOf('?');
  if (q >= 0) s = s.substring(0, q);
  int hash = s.indexOf('#');
  if (hash >= 0) s = s.substring(0, hash);
  return s;
}

String titleCase(const String& input) {
  String out;
  bool makeUpper = true;
  for (size_t i = 0; i < input.length(); ++i) {
    char c = input[i];
    if (isalnum(static_cast<unsigned char>(c))) {
      out += makeUpper ? static_cast<char>(toupper(static_cast<unsigned char>(c)))
                       : static_cast<char>(tolower(static_cast<unsigned char>(c)));
      makeUpper = false;
    } else {
      if (!out.endsWith(" ")) out += ' ';
      makeUpper = true;
    }
  }
  out.trim();
  return out;
}

String providerLabelFor(const VaultEntry& e) {
  String host = hostFromInput(e.site);
  if (!host.isEmpty()) {
    std::vector<String> parts;
    int start = 0;
    while (start < host.length()) {
      int dot = host.indexOf('.', start);
      if (dot < 0) dot = host.length();
      String part = host.substring(start, dot);
      if (!part.isEmpty()) parts.push_back(part);
      start = dot + 1;
    }
    if (!parts.empty()) {
      int idx = static_cast<int>(parts.size()) - 2;
      if (parts.size() >= 3) {
        String last = parts.back();
        String prev = parts[parts.size() - 2];
        if (last.length() == 2 && (prev == "co" || prev == "com" || prev == "org" || prev == "net" || prev == "gov" || prev == "ac")) {
          idx = static_cast<int>(parts.size()) - 3;
        }
      }
      if (idx < 0) idx = 0;
      String label = parts[idx];
      if (label == "accounts" && parts.size() >= 2) label = parts[idx + 1];
      if (!label.isEmpty()) return titleCase(label);
    }
  }
  if (e.name[0]) return titleCase(String(e.name));
  if (e.username[0]) {
    String u = e.username;
    int at = u.indexOf('@');
    if (at > 0) u = u.substring(0, at);
    return titleCase(u);
  }
  return String("Account");
}

String providerKeyFor(const VaultEntry& e) {
  String label = providerLabelFor(e);
  label.toLowerCase();
  String out;
  for (size_t i = 0; i < label.length(); ++i) {
    char c = label[i];
    if (isalnum(static_cast<unsigned char>(c))) out += c;
  }
  if (out.isEmpty()) out = "account";
  return out;
}

String initialsForLabel(const String& label) {
  String trimmed = label;
  trimmed.trim();
  if (trimmed.isEmpty()) return "?";
  String out;
  bool take = true;
  for (size_t i = 0; i < trimmed.length(); ++i) {
    char c = trimmed[i];
    if (isalnum(static_cast<unsigned char>(c)) && take) {
      out += static_cast<char>(toupper(static_cast<unsigned char>(c)));
      if (out.length() >= 2) break;
      take = false;
    } else if (!isalnum(static_cast<unsigned char>(c))) {
      take = true;
    }
  }
  if (out.isEmpty()) out = String(static_cast<char>(toupper(static_cast<unsigned char>(trimmed[0]))));
  return out;
}

String colorForKey(const String& key) {
  static const char* palette[] = {
    "#4ec9ff", "#7ee787", "#f59e0b", "#a78bfa", "#fb7185", "#34d399", "#60a5fa", "#f97316", "#22c55e", "#e879f9"
  };
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < key.length(); ++i) {
    h ^= static_cast<uint8_t>(key[i]);
    h *= 16777619u;
  }
  return palette[h % (sizeof(palette) / sizeof(palette[0]))];
}

String iconHtml(const String& label, const String& key, bool grouped) {
  String html = "<div class='icon";
  if (grouped) html += " stacked";
  html += "' style='--ic:" + colorForKey(key) + "'>" + initialsForLabel(label) + "</div>";
  return html;
}

std::vector<ProviderGroup> buildGroups(VaultManager& vault) {
  std::vector<ProviderGroup> groups;
  for (size_t i = 0; i < vault.count(); ++i) {
    const VaultEntry& e = vault.entry(i);
    String key = providerKeyFor(e);
    bool found = false;
    for (auto& g : groups) {
      if (g.key == key) {
        g.indices.push_back(static_cast<int>(i));
        found = true;
        break;
      }
    }
    if (!found) {
      ProviderGroup g;
      g.key = key;
      g.label = providerLabelFor(e);
      g.indices.push_back(static_cast<int>(i));
      groups.push_back(g);
    }
  }
  return groups;
}

}  // namespace

PortalServer::PortalServer(VaultManager& vault, DeviceSettings& settings)
    : vault_(vault), settings_(settings), server_(80) {}

String PortalServer::randomToken(size_t length) {
  static const char chars[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
  String out;
  out.reserve(length);
  for (size_t i = 0; i < length; ++i) out += chars[esp_random() % (sizeof(chars) - 1)];
  return out;
}

String PortalServer::htmlEscape(const String& in) {
  String s = in;
  s.replace("&", "&amp;");
  s.replace("<", "&lt;");
  s.replace(">", "&gt;");
  s.replace("\"", "&quot;");
  return s;
}

String PortalServer::generateStrongPassword(size_t length) {
  const char* upper = "ABCDEFGHJKLMNPQRSTUVWXYZ";
  const char* lower = "abcdefghijkmnopqrstuvwxyz";
  const char* digits = "23456789";
  const char* symbols = "!@#$%^&*-_+=?";
  const char* all = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%^&*-_+=?";
  if (length < 12) length = 12;
  if (length > 64) length = 64;
  auto pick = [](const char* chars) -> char {
    size_t n = strlen(chars);
    return chars[esp_random() % n];
  };
  for (uint8_t attempt = 0; attempt < 64; ++attempt) {
    String out;
    out.reserve(length);
    out += pick(upper);
    out += pick(lower);
    out += pick(digits);
    out += pick(symbols);
    while (out.length() < length) out += pick(all);
    for (int i = static_cast<int>(out.length()) - 1; i > 0; --i) {
      int j = esp_random() % (i + 1);
      char a = out[i];
      out.setCharAt(i, out[j]);
      out.setCharAt(j, a);
    }
    bool duplicate = false;
    for (const auto& prev : generatedPasswords_) {
      if (prev == out) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) {
      for (size_t i = 0; i < vault_.count(); ++i) {
        if (String(vault_.entry(i).password) == out) {
          duplicate = true;
          break;
        }
      }
    }
    if (!duplicate) {
      generatedPasswords_.push_back(out);
      if (generatedPasswords_.size() > 64) generatedPasswords_.erase(generatedPasswords_.begin());
      return out;
    }
  }
  return randomToken(length);
}

String PortalServer::pageShell(const String& title, const String& body) {
  String html;
  html.reserve(body.length() + 5000);
  html += "<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<meta http-equiv='Cache-Control' content='no-store'><title>" + title + "</title><style>";
  html += "body{margin:0;font-family:Inter,Arial,sans-serif;background:#06090d;color:#f5f7fb;padding:18px;}";
  html += ".wrap{max-width:1100px;margin:0 auto;} .nav{display:flex;gap:10px;flex-wrap:wrap;margin:0 0 16px 0;}";
  html += ".nav a,.btn{display:inline-block;background:#18202a;color:#fff;padding:10px 14px;border-radius:12px;text-decoration:none;border:none;cursor:pointer;font-weight:600;}";
  html += ".btn-primary{background:#7ee787;color:#08110a;} .btn-danger{background:#ff6b6b;color:#1a0707;} .btn-accent{background:#4ec9ff;color:#031118;} .btn-ghost{background:#202b36;color:#fff;}";
  html += ".card{background:#0e151d;border:1px solid rgba(255,255,255,.08);border-radius:20px;padding:22px;margin-bottom:18px;box-shadow:0 10px 26px rgba(0,0,0,.35);}";
  html += "h1,h2,h3{margin:0 0 12px 0;} table{width:100%;border-collapse:collapse;} th,td{padding:12px 10px;border-bottom:1px solid rgba(255,255,255,.08);text-align:left;vertical-align:top;}";
  html += "input,select,textarea{width:100%;box-sizing:border-box;padding:12px 14px;border-radius:12px;border:1px solid rgba(255,255,255,.12);background:#091019;color:#fff;margin:8px 0 14px 0;}";
  html += "textarea{min-height:220px;font-family:ui-monospace,monospace;} .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:14px;} .muted{color:#9fb0c3;} .good{color:#7ee787;} .bad{color:#ff6b6b;} .small{font-size:13px;} .pill{display:inline-block;padding:4px 9px;border-radius:999px;background:#16202a;color:#9fdcff;font-size:12px;margin-right:6px;}";
  html += ".topstats{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:12px;margin-bottom:18px;} .stat{background:#101922;border:1px solid rgba(255,255,255,.08);border-radius:16px;padding:14px;} .stat b{font-size:22px;display:block;margin-top:4px;} .account-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:14px;} .tile{display:flex;align-items:center;gap:14px;padding:16px;border-radius:18px;border:1px solid rgba(255,255,255,.08);background:#0f1720;color:#fff;text-decoration:none;} .tile:hover{border-color:rgba(126,231,135,.45);transform:translateY(-1px);} .tile-main{min-width:0;flex:1;} .tile-main b{display:block;margin-bottom:4px;} .icon{width:46px;height:46px;border-radius:14px;display:flex;align-items:center;justify-content:center;font-weight:800;letter-spacing:.08em;background:var(--ic);color:#061018;box-shadow:inset 0 -8px 20px rgba(255,255,255,.18);} .icon.stacked{position:relative;} .icon.stacked:after{content:'+';position:absolute;right:-6px;bottom:-6px;width:18px;height:18px;border-radius:999px;background:#fff;color:#091019;font-size:12px;display:flex;align-items:center;justify-content:center;border:2px solid #091019;} .count{min-width:34px;height:34px;border-radius:999px;background:#17212b;display:flex;align-items:center;justify-content:center;font-weight:700;} .chev{font-size:28px;color:#8da0b6;} .account-preview{display:flex;align-items:center;gap:14px;margin-bottom:16px;} .action-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:12px;} details{margin:14px 0;} summary{cursor:pointer;color:#9fdcff;margin-bottom:10px;}";
  html += "</style><script>";
  html += "const drpGeneratedPasswords=new Set();";
  html += "function loadLocalFileToField(fileInput,targetId){const f=fileInput.files&&fileInput.files[0];if(!f)return;const r=new FileReader();r.onload=function(){document.getElementById(targetId).value=r.result||'';};r.readAsText(f);} ";
  html += "function setRangeText(rangeId,labelId){const r=document.getElementById(rangeId),l=document.getElementById(labelId);if(r&&l)l.textContent=r.value+' chars';}";
  html += "function drpHost(v){v=(v||'').trim().toLowerCase().replace('https://','').replace('http://','').replace('www.','');const at=v.indexOf('@');if(at>=0)v=v.slice(at+1);const slash=v.indexOf('/');if(slash>=0)v=v.slice(0,slash);return v;}";
  html += "function drpProviderLabel(v){v=drpHost(v);if(!v)return 'Service';const parts=v.split('.').filter(Boolean);let idx=Math.max(0,parts.length-2);if(parts.length>=3){const last=parts[parts.length-1],prev=parts[parts.length-2];if(last.length===2&&['co','com','org','net','gov','ac'].includes(prev))idx=Math.max(0,parts.length-3);}let label=parts[idx]||v; if(label==='accounts'&&parts[idx+1])label=parts[idx+1]; return label.charAt(0).toUpperCase()+label.slice(1);}";
  html += "function drpInitials(v){const words=(v||'').split(/[^A-Za-z0-9]+/).filter(Boolean); if(!words.length) return '?'; if(words.length===1) return words[0].slice(0,2).toUpperCase(); return (words[0][0]+words[1][0]).toUpperCase();}";
  html += "function drpColor(v){const palette=['#4ec9ff','#7ee787','#f59e0b','#a78bfa','#fb7185','#34d399','#60a5fa','#f97316','#22c55e','#e879f9']; let h=2166136261; for(let i=0;i<v.length;i++){h^=v.charCodeAt(i); h=Math.imul(h,16777619);} return palette[Math.abs(h)%palette.length];}";
  html += "function updateServicePreview(){const site=document.getElementById('site_field'); const name=document.getElementById('name_field'); const title=document.getElementById('service_title'); const wrap=document.getElementById('service_icon_wrap'); if(!site||!title||!wrap) return; const label=drpProviderLabel(site.value); title.textContent=label; wrap.innerHTML='<div class=\'icon\' style=\'--ic:'+drpColor(label.toLowerCase())+'\'>'+drpInitials(label)+'</div>'; if(name && !window.__drpNameTouched && !name.value.trim()) name.value=label+' Account'; }";
  html += "async function syncBrowserTime(){const epoch=Math.floor(Date.now()/1000); const body='epoch='+encodeURIComponent(epoch); const res=await fetch('/set_time',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body,credentials:'same-origin'}); const txt=(await res.text()).trim(); alert(txt||'Done');}";
  html += "async function fillRandomPassword(targetId,lengthId,labelId){const range=document.getElementById(lengthId);let len=parseInt(range?range.value:'20',10);if(!len||len<12)len=12;if(len>64)len=64;if(range)range.value=len;setRangeText(lengthId,labelId);const res=await fetch('/generate_password?len='+len,{credentials:'same-origin'});const text=(await res.text()).trim();if(!res.ok||!text){alert('Password generation failed');return;}if(drpGeneratedPasswords.has(text)){return fillRandomPassword(targetId,lengthId,labelId);}drpGeneratedPasswords.add(text);document.getElementById(targetId).value=text;}";
  html += "</script></head><body><div class='wrap'>";
  if (active_) {
    html += "<div class='nav'><a href='/'>Dashboard</a><a href='/edit'>Add account</a><a href='/imports'>Import CSV</a><a href='/backup'>Backup</a><a href='/settings'>Settings</a><a href='/logout'>Logout</a></div>";
  }
  html += body;
  html += "</div></body></html>";
  return html;
}

bool PortalServer::isAuthorized() {
  if (!active_) return false;
  if (millis() - lastAuthMs_ > kPortalSessionMs) return false;
  if (!server_.hasHeader("Cookie")) return false;
  return server_.header("Cookie").indexOf("SID=" + sessionToken_) >= 0;
}

void PortalServer::touchAuth() { lastAuthMs_ = millis(); }

void PortalServer::renderLogin(const String& error) {
  String body;
  body += "<div class='card'><h1>Dr. Passwords Portal</h1><p class='muted'>Connect to the device Wi-Fi, then enter the 6-digit portal code shown on the display.</p>";
  body += "<p class='small muted'>SSID: <b>" + htmlEscape(settings_.apSsid) + "</b> &nbsp; Password: <b>" + htmlEscape(portalPassword_) + "</b></p>";
  if (!error.isEmpty()) body += "<p class='bad'>" + htmlEscape(error) + "</p>";
  body += "<form method='POST' action='/login'><label>Portal code</label><input name='code' maxlength='6' placeholder='123456'>";
  body += "<button class='btn btn-primary' type='submit'>Unlock portal</button></form></div>";
  server_.send(200, "text/html", pageShell("Portal Login", body));
}

void PortalServer::renderHome() {
  size_t favorites = 0;
  size_t totp = 0;
  for (size_t i = 0; i < vault_.count(); ++i) {
    const VaultEntry& e = vault_.entry(i);
    if (e.favorite) ++favorites;
    if (e.totpSecret[0]) ++totp;
  }
  std::vector<ProviderGroup> groups = buildGroups(vault_);

  String body;
  body += "<div class='card'><h1>Vault dashboard</h1><p class='muted'>Offline-first account manager. Type a site or app once, get an instant local icon preview, and keep matching accounts grouped automatically.</p></div>";
  body += "<div class='topstats'>";
  body += "<div class='stat'><span class='muted'>Accounts</span><b>" + String(vault_.count()) + "</b></div>";
  body += "<div class='stat'><span class='muted'>Groups</span><b>" + String(groups.size()) + "</b></div>";
  body += "<div class='stat'><span class='muted'>TOTP entries</span><b>" + String(totp) + "</b></div>";
  body += "<div class='stat'><span class='muted'>Portal SSID</span><b>" + htmlEscape(settings_.apSsid) + "</b></div>";
  body += "</div>";
  body += "<div class='card'><h2>Accounts</h2><p class='muted small'>Accounts are grouped automatically by site or app. If there is only one account for a service, it appears as a single card.</p><div class='account-grid'>";
  for (const auto& g : groups) {
    if (g.indices.size() > 1) {
      body += "<a class='tile' href='/group?k=" + htmlEscape(g.key) + "'>";
      body += iconHtml(g.label, g.key, true);
      body += "<div class='tile-main'><b>" + htmlEscape(g.label) + " Accounts</b><span class='muted'>" + String(g.indices.size()) + " accounts inside</span></div>";
      body += "<div class='count'>" + String(g.indices.size()) + "</div></a>";
    } else if (!g.indices.empty()) {
      const VaultEntry& e = vault_.entry(g.indices[0]);
      String display = e.name[0] ? String(e.name) : (g.label + " Account");
      body += "<a class='tile' href='/entry?i=" + String(g.indices[0]) + "'>";
      body += iconHtml(g.label, g.key, false);
      body += "<div class='tile-main'><b>" + htmlEscape(display) + "</b><span class='muted'>" + htmlEscape(maskSecret(e.username)) + (e.totpSecret[0] ? " · TOTP" : "") + "</span></div>";
      body += "<div class='chev'>&rsaquo;</div></a>";
    }
  }
  if (groups.empty()) body += "<p class='muted'>No accounts yet. Use Add account or Import CSV.</p>";
  body += "</div></div>";
  server_.send(200, "text/html", pageShell("Vault Home", body));
}

void PortalServer::renderEditForm(int index, const String& error) {
  bool edit = index >= 0 && static_cast<size_t>(index) < vault_.count();
  VaultEntry tmp = {};
  tmp.sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
  if (edit) tmp = vault_.entry(index);
  String provider = providerLabelFor(tmp);
  String key = providerKeyFor(tmp);
  if (provider == "Account") provider = "Service";
  String body;
  body += "<div class='card'><h1>" + String(edit ? "Edit account" : "Add account") + "</h1>";
  body += "<p class='muted'>Minimal form: type the site or app, then add the username and password. The portal generates an offline icon automatically and groups matching accounts together.</p>";
  if (!error.isEmpty()) body += "<p class='bad'>" + htmlEscape(error) + "</p>";
  body += "<form method='POST' action='/save'>";
  if (edit) body += "<input type='hidden' name='i' value='" + String(index) + "'>";
  body += "<div class='account-preview'><div id='service_icon_wrap'>" + iconHtml(provider, key, false) + "</div><div><b id='service_title'>" + htmlEscape(provider) + "</b><div class='muted small'>Local preview only. No internet is used to fetch icons.</div></div></div>";
  body += "<div class='grid'>";
  body += "<div><label>Site or app</label><input id='site_field' name='site' value='" + htmlEscape(tmp.site) + "' placeholder='google.com or Google' oninput='updateServicePreview()'></div>";
  body += "<div><label>Account label (optional)</label><input id='name_field' name='name' value='" + htmlEscape(tmp.name) + "' placeholder='Work, Personal, Family' oninput='window.__drpNameTouched=true'></div>";
  body += "<div><label>Username or email</label><input name='user' value='" + htmlEscape(tmp.username) + "'></div>";
  body += "<div><label>Password</label><input id='password_field' name='pass' value='" + htmlEscape(tmp.password) + "'>";
  body += "<label>Password length: <span id='pass_len_label'>20 chars</span></label>";
  body += "<input id='pass_len' type='range' min='12' max='64' value='20' oninput=\"setRangeText('pass_len','pass_len_label')\">";
  body += "<button class='btn btn-ghost' type='button' onclick=\"fillRandomPassword('password_field','pass_len','pass_len_label')\">Generate secure password</button>";
  body += "<p class='small muted'>Each generated password is random, strong, and checked against the current portal session and stored vault values.</p></div>";
  body += "</div>";
  body += "<details><summary>Advanced</summary><label>TOTP Base32 secret or otpauth:// URI</label><input name='totp' value='" + htmlEscape(tmp.totpSecret) + "' placeholder='Optional'></details>";
  body += "<button class='btn btn-primary' type='submit'>Save account</button></form></div>";
  body += "<script>window.__drpNameTouched=" + String(tmp.name[0] ? "true" : "false") + ";updateServicePreview();setRangeText('pass_len','pass_len_label');</script>";
  server_.send(200, "text/html", pageShell("Edit Account", body));
}

void PortalServer::renderGroup(const String& key) {
  std::vector<ProviderGroup> groups = buildGroups(vault_);
  for (const auto& g : groups) {
    if (g.key != key) continue;
    String body;
    body += "<div class='card'><div class='account-preview'>" + iconHtml(g.label, g.key, true) + "<div><h1>" + htmlEscape(g.label) + " Accounts</h1><p class='muted'>Choose the account you want to use.</p></div></div></div>";
    body += "<div class='card'><div class='account-grid'>";
    for (int idx : g.indices) {
      const VaultEntry& e = vault_.entry(idx);
      String display = e.name[0] ? String(e.name) : (g.label + " Account");
      body += "<a class='tile' href='/entry?i=" + String(idx) + "'>" + iconHtml(g.label, g.key, false) + "<div class='tile-main'><b>" + htmlEscape(display) + "</b><span class='muted'>" + htmlEscape(maskSecret(e.username)) + (e.totpSecret[0] ? " · TOTP" : "") + "</span></div><div class='chev'>&rsaquo;</div></a>";
    }
    body += "</div></div>";
    server_.send(200, "text/html", pageShell(g.label + " Accounts", body));
    return;
  }
  renderHome();
}

void PortalServer::renderEntryPage(int index, const String& message, bool error) {
  if (index < 0 || static_cast<size_t>(index) >= vault_.count()) {
    renderHome();
    return;
  }
  const VaultEntry& e = vault_.entry(index);
  String provider = providerLabelFor(e);
  String key = providerKeyFor(e);
  String display = e.name[0] ? String(e.name) : (provider + " Account");
  String body;
  body += "<div class='card'><div class='account-preview'>" + iconHtml(provider, key, false) + "<div><h1>" + htmlEscape(display) + "</h1><p class='muted'>" + htmlEscape(hostLabel(e.site)) + "</p></div></div>";
  if (!message.isEmpty()) body += "<p class='" + String(error ? "bad" : "good") + "'>" + htmlEscape(message) + "</p>";
  body += "<div class='grid'>";
  body += "<div class='stat'><span class='muted'>Username</span><b style='font-size:16px'>" + htmlEscape(maskSecret(e.username)) + "</b></div>";
  body += "<div class='stat'><span class='muted'>Password</span><b style='font-size:16px'>" + String(e.password[0] ? "Stored" : "Empty") + "</b></div>";
  body += "<div class='stat'><span class='muted'>TOTP</span><b style='font-size:16px'>" + String(e.totpSecret[0] ? "Ready" : "Not set") + "</b></div>";
  body += "</div></div>";
  body += "<div class='card'><h2>Quick actions</h2><div class='action-grid'>";
  body += "<form method='POST' action='/type'><input type='hidden' name='i' value='" + String(index) + "'><input type='hidden' name='action' value='0'><button class='btn btn-accent' type='submit'>Type username</button></form>";
  body += "<form method='POST' action='/type'><input type='hidden' name='i' value='" + String(index) + "'><input type='hidden' name='action' value='1'><button class='btn btn-accent' type='submit'>Type password</button></form>";
  body += "<form method='POST' action='/type'><input type='hidden' name='i' value='" + String(index) + "'><input type='hidden' name='action' value='2'><button class='btn btn-primary' type='submit'>Type both</button></form>";
  if (e.totpSecret[0]) body += "<form method='POST' action='/type'><input type='hidden' name='i' value='" + String(index) + "'><input type='hidden' name='action' value='3'><button class='btn btn-ghost' type='submit'>Type TOTP</button></form>";
  body += "</div><p class='muted small'>These actions make the device type through USB HID or Bluetooth HID, depending on the active HID mode.</p></div>";
  body += "<div class='nav'><a href='/edit?i=" + String(index) + "'>Edit</a><a href='/delete?i=" + String(index) + "' class='btn btn-danger'>Delete</a><a href='/'>Back</a></div>";
  server_.send(200, "text/html", pageShell(display, body));
}

void PortalServer::renderBackup(const String& message, bool error, const String& exported) {
  String body;
  body += "<div class='card'><h1>Encrypted backup</h1><p class='muted'>Export creates an encrypted JSON blob. Store it offline and keep the passphrase separate.</p>";
  if (!message.isEmpty()) body += "<p class='" + String(error ? "bad" : "good") + "'>" + htmlEscape(message) + "</p>";
  body += "<form method='POST' action='/export'><label>Backup passphrase</label><input name='passphrase' type='password'><button class='btn btn-primary' type='submit'>Generate backup</button></form>";
  if (!exported.isEmpty()) {
    body += "<label>Backup payload</label><textarea readonly>" + htmlEscape(exported) + "</textarea>";
  }
  body += "</div><div class='card'><h2>Restore backup</h2><form method='POST' action='/import'><label>Backup passphrase</label><input name='passphrase' type='password'>";
  body += "<label>Backup JSON</label><textarea name='payload' placeholder='Paste backup JSON here'></textarea><button class='btn btn-accent' type='submit'>Import backup</button></form></div>";
  server_.send(200, "text/html", pageShell("Backup", body));
}

void PortalServer::renderImportPage(const String& message, bool error, const String& detected, size_t parsed, size_t accepted) {
  String body;
  body += "<div class='card'><h1>Password import</h1><p class='muted'>Import CSV exports from Chrome / Google Password Manager, Apple Passwords, 1Password, Bitwarden, or a generic URL/username/password CSV. The import happens only after the portal login screen; nothing is imported from the device display.</p>";
  if (!message.isEmpty()) body += "<p class='" + String(error ? "bad" : "good") + "'>" + htmlEscape(message) + "</p>";
  if (!detected.isEmpty()) {
    body += "<p><span class='pill'>Detected: " + htmlEscape(detected) + "</span><span class='pill'>Parsed rows: " + String(parsed) + "</span><span class='pill'>Imported: " + String(accepted) + "</span></p>";
  }
  body += "<form method='POST' action='/imports'><div class='grid'>";
  body += "<div><label>Import format</label><select name='format'>";
  for (int i = 0; i <= 5; ++i) {
    body += "<option value='" + String(i) + "'>" + String(csvImportKindLabel(static_cast<CsvImportKind>(i))) + "</option>";
  }
  body += "</select></div>";
  body += "<div><label>Behavior</label><select name='replace_existing'><option value='0'>Merge / update matching rows</option><option value='1'>Replace vault contents first</option></select></div></div>";
  body += "<label>Load CSV file from this device</label><input type='file' accept='.csv,text/csv,.txt' onchange=\"loadLocalFileToField(this,'csv_payload')\">";
  body += "<label>CSV text</label><textarea id='csv_payload' name='csv' placeholder='Paste exported CSV here or use the file picker above'></textarea>";
  body += "<button class='btn btn-primary' type='submit'>Import passwords</button></form></div>";
  body += "<div class='card'><h2>Supported export notes</h2><ul>";
  body += "<li>Chrome / Google Password Manager CSV using url, username, password columns.</li>";
  body += "<li>Apple Passwords CSV exports from macOS / iPhone / iPad.</li>";
  body += "<li>1Password CSV with title, website, username, password, one-time password, and notes fields.</li>";
  body += "<li>Bitwarden CSV with login_uri, login_username, login_password, and optional totp fields.</li>";
  body += "</ul><p class='muted small'>Tip: after importing, review your entries and delete the original CSV from the computer or phone you used for the import.</p></div>";
  server_.send(200, "text/html", pageShell("Import CSV", body));
}

void PortalServer::renderSettings(const String& message, bool error) {
  String body;
  body += "<div class='card'><h1>Device settings</h1>";
  if (!message.isEmpty()) body += "<p class='" + String(error ? "bad" : "good") + "'>" + htmlEscape(message) + "</p>";
  body += "<form method='POST' action='/settings'>";
  body += "<div class='grid'>";
  body += "<div><label>Device name</label><input name='device_name' value='" + htmlEscape(settings_.deviceName) + "'></div>";
  body += "<div><label>Portal SSID</label><input value='Dr. Passwords' readonly></div>";
  body += "<div><label>Portal Wi-Fi password</label><input value='Auto-generated 16 digits on every reboot' readonly></div>";
  body += "<div><label>BLE name</label><input name='ble_name' value='" + htmlEscape(settings_.bleName) + "'></div>";
  body += "<div><label>Auto-lock (seconds)</label><input name='auto_lock' value='" + String(settings_.autoLockSec) + "'></div>";
  body += "<div><label>Brightness (16-255)</label><input name='brightness' value='" + String(settings_.brightness) + "'></div>";
  body += "<div><label>Theme</label><select name='theme'>";
  for (int i = 0; i < 3; ++i) body += "<option value='" + String(i) + "'" + String(settings_.theme == i ? " selected" : "") + ">" + themeName(i) + "</option>";
  body += "</select></div>";
  body += "<div><label>HID Mode</label><select name='hid_mode'>";
  body += "<option value='0'" + String(settings_.hidMode == 0 ? " selected" : "") + ">USB only</option>";
  body += "<option value='1'" + String(settings_.hidMode == 1 ? " selected" : "") + ">Bluetooth only</option>";
  body += "<option value='2'" + String(settings_.hidMode == 2 ? " selected" : "") + ">USB + Bluetooth</option>";
  body += "</select></div></div>";
  body += "<button class='btn btn-primary' type='submit'>Save settings</button></form></div>";
  body += "<div class='card'><h2>Time for TOTP</h2><p class='muted'>Keep the device fully offline. This button sends your current browser time directly to the device over the local portal and enables TOTP without internet.</p><button class='btn btn-accent' type='button' onclick='syncBrowserTime()'>Use browser time now</button></div>";
  body += "<div class='card'><h2>Security</h2><form method='POST' action='/change_pin'><div class='grid'>";
  body += "<div><label>Current PIN</label><input name='old_pin' maxlength='4'></div><div><label>New PIN</label><input name='new_pin' maxlength='4'></div></div><button class='btn btn-accent' type='submit'>Change PIN</button></form>";
  body += "</div>";
  server_.send(200, "text/html", pageShell("Settings", body));
}

void PortalServer::registerRoutes() {
  server_.on("/", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderHome();
  });

  server_.on("/login", HTTP_POST, [this]() {
    String code = server_.arg("code");
    code.trim();
    if (code != portalCode_) return renderLogin("Wrong portal code.");
    touchAuth();
    sessionToken_ = randomToken();
    server_.sendHeader("Set-Cookie", "SID=" + sessionToken_ + "; HttpOnly; SameSite=Strict");
    server_.sendHeader("Location", "/");
    server_.send(302, "text/plain", "OK");
  });

  server_.on("/logout", HTTP_GET, [this]() {
    server_.sendHeader("Set-Cookie", "SID=deleted; expires=Thu, 01 Jan 1970 00:00:00 GMT");
    renderLogin("Logged out.");
  });

  server_.on("/edit", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int i = server_.hasArg("i") ? server_.arg("i").toInt() : -1;
    renderEditForm(i);
  });

  server_.on("/group", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderGroup(server_.arg("k"));
  });

  server_.on("/entry", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int i = server_.hasArg("i") ? server_.arg("i").toInt() : -1;
    renderEntryPage(i);
  });

  server_.on("/save", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int idx = server_.hasArg("i") ? server_.arg("i").toInt() : -1;
    bool edit = idx >= 0 && static_cast<size_t>(idx) < vault_.count();
    VaultEntry e = {};
    e.sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
    if (edit) e = vault_.entry(idx);
    safeCopy(e.site, server_.arg("site"), sizeof(e.site));
    safeCopy(e.name, server_.arg("name"), sizeof(e.name));
    safeCopy(e.username, server_.arg("user"), sizeof(e.username));
    safeCopy(e.password, server_.arg("pass"), sizeof(e.password));
    safeCopy(e.totpSecret, server_.arg("totp"), sizeof(e.totpSecret));
    String site = String(e.site);
    site.trim();
    if (!site.length()) return renderEditForm(idx, "Site or app is required.");
    if (!e.name[0]) {
      String autoName = providerLabelFor(e) + " Account";
      safeCopy(e.name, autoName, sizeof(e.name));
    }
    if (!vault_.addOrUpdate(idx, e)) return renderEditForm(idx, "Failed to save account.");
    server_.sendHeader("Location", edit ? ("/entry?i=" + String(idx)) : "/");
    server_.send(302, "text/plain", "Saved");
  });

  server_.on("/delete", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int i = server_.arg("i").toInt();
    vault_.remove(i);
    server_.sendHeader("Location", "/");
    server_.send(302, "text/plain", "Deleted");
  });

  server_.on("/generate_password", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    size_t length = server_.hasArg("len") ? static_cast<size_t>(server_.arg("len").toInt()) : 20;
    String generated = generateStrongPassword(length);
    if (generated.isEmpty()) {
      server_.send(500, "text/plain", "");
      return;
    }
    server_.send(200, "text/plain", generated);
  });

  server_.on("/type", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int i = server_.hasArg("i") ? server_.arg("i").toInt() : -1;
    uint8_t action = server_.hasArg("action") ? static_cast<uint8_t>(server_.arg("action").toInt()) : 2;
    bool ok = sendCb_ ? sendCb_(i, action) : false;
    renderEntryPage(i, ok ? "Action sent to the device." : "Failed to send action.", !ok);
  });

  server_.on("/imports", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderImportPage();
  });

  server_.on("/imports", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    CsvImportReport report;
    String parseError;
    CsvImportKind kind = static_cast<CsvImportKind>(server_.arg("format").toInt());
    if (!parseImportedCsv(server_.arg("csv"), kind, report, parseError)) {
      return renderImportPage(parseError, true);
    }
    size_t accepted = 0;
    String importError;
    if (!vault_.importEntries(report.entries, server_.arg("replace_existing") == "1", accepted, importError)) {
      return renderImportPage(importError, true, report.detectedFormat, report.parsedRows, accepted);
    }
    renderImportPage("Passwords imported successfully.", false, report.detectedFormat, report.parsedRows, accepted);
  });

  server_.on("/backup", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderBackup();
  });

  server_.on("/export", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    String passphrase = server_.arg("passphrase");
    if (passphrase.length() < 6) return renderBackup("Use at least 6 characters for backup passphrase.", true);
    String payload = vault_.exportBackup(passphrase);
    if (payload.isEmpty()) return renderBackup("Backup generation failed.", true);
    renderBackup("Backup generated successfully.", false, payload);
  });

  server_.on("/import", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    String error;
    if (!vault_.importBackup(server_.arg("passphrase"), server_.arg("payload"), error)) {
      return renderBackup(error, true);
    }
    renderBackup("Backup imported successfully.", false);
  });

  server_.on("/settings", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderSettings();
  });

  server_.on("/settings", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    safeCopy(settings_.deviceName, server_.arg("device_name"), sizeof(settings_.deviceName));
    safeCopy(settings_.apSsid, kDefaultApSsid, sizeof(settings_.apSsid));
    settings_.apPassword[0] = '';
    safeCopy(settings_.bleName, server_.arg("ble_name"), sizeof(settings_.bleName));
    settings_.autoLockSec = max(15, server_.arg("auto_lock").toInt());
    settings_.brightness = constrain(server_.arg("brightness").toInt(), 16, 255);
    settings_.theme = server_.arg("theme").toInt();
    settings_.hidMode = server_.arg("hid_mode").toInt();
    if (settingsCb_) settingsCb_(settings_);
    renderSettings("Settings saved. The portal SSID stays fixed and the Wi-Fi password refreshes on the next reboot.", false);
  });

  server_.on("/change_pin", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    String oldPin = server_.arg("old_pin");
    String newPin = server_.arg("new_pin");
    if (newPin.length() != kPinLength) return renderSettings("PIN must be 4 digits.", true);
    if (!pinCb_ || !pinCb_(oldPin, newPin)) return renderSettings("PIN change failed.", true);
    renderSettings("PIN changed successfully.", false);
  });

  server_.on("/set_time", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    uint32_t epoch = static_cast<uint32_t>(server_.arg("epoch").toInt());
    bool ok = setTimeCb_ ? setTimeCb_(epoch) : false;
    server_.send(200, "text/plain", ok ? "Device time updated for TOTP." : "Time update failed.");
  });

  server_.onNotFound([this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderHome();
  });
}

void PortalServer::begin(const String& portalPassword, const String& portalCode,
                         SaveSettingsCallback settingsCb, ChangePinCallback pinCb, SyncTimeCallback syncCb,
                         SendActionCallback sendCb, SetTimeCallback setTimeCb) {
  stop();
  settingsCb_ = settingsCb;
  pinCb_ = pinCb;
  syncCb_ = syncCb;
  sendCb_ = sendCb;
  setTimeCb_ = setTimeCb;
  portalPassword_ = portalPassword;
  portalCode_ = portalCode;
  sessionToken_ = randomToken();
  WiFi.mode(WIFI_AP);
  WiFi.softAP(settings_.apSsid[0] ? settings_.apSsid : kDefaultApSsid, portalPassword_.c_str());
  dns_.start(53, "*", WiFi.softAPIP());
  if (!routesRegistered_) {
    static const char* headers[] = {"Cookie"};
    server_.collectHeaders(headers, 1);
    registerRoutes();
    routesRegistered_ = true;
  }
  server_.begin();
  active_ = true;
  startedAt_ = millis();
  lastAuthMs_ = 0;
}

void PortalServer::stop() {
  if (!active_) return;
  dns_.stop();
  server_.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  active_ = false;
}

void PortalServer::loop() {
  if (!active_) return;
  dns_.processNextRequest();
  server_.handleClient();
  if (millis() - startedAt_ > kPortalAutoStopMs) stop();
}

bool PortalServer::active() const { return active_; }
uint32_t PortalServer::startedAt() const { return startedAt_; }
String PortalServer::apIp() const { return WiFi.softAPIP().toString(); }

}  // namespace drp

// ===== TotpService.cpp =====


#include "TotpService.h"

#include <WiFi.h>
#include <time.h>

#include <mbedtls/md.h>

#include "Config.h"

namespace drp {

static int base32Value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a';
  if (c >= '2' && c <= '7') return c - '2' + 26;
  return -1;
}

static size_t decodeBase32(const char* input, uint8_t* output, size_t maxOutputLen) {
  int buffer = 0;
  int bitsLeft = 0;
  size_t outLen = 0;
  while (*input) {
    char c = *input++;
    if (c == ' ' || c == '=' || c == '-') continue;
    int val = base32Value(c);
    if (val < 0) continue;
    buffer = (buffer << 5) | val;
    bitsLeft += 5;
    if (bitsLeft >= 8) {
      bitsLeft -= 8;
      if (outLen >= maxOutputLen) return 0;
      output[outLen++] = (buffer >> bitsLeft) & 0xFF;
    }
  }
  return outLen;
}

bool TotpService::setUnixTime(uint32_t epoch) {
  if (epoch < 1700000000UL) return false;
  baseEpoch_ = epoch;
  baseMillis_ = millis();
  manualTimeValid_ = true;
  return true;
}

bool TotpService::syncTime(const char* ssid, const char* password) {
  if (!ssid || !ssid[0]) return false;
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);
  delay(100);
  WiFi.begin(ssid, password ? password : "");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(200);
  }
  if (WiFi.status() != WL_CONNECTED) return false;
  configTime(kGmtOffsetSec, kDaylightOffsetSec, kNtp1, kNtp2);
  start = millis();
  struct tm info;
  while (millis() - start < 15000) {
    if (getLocalTime(&info, 200)) {
      time_t now = 0;
      time(&now);
      if (now > 1700000000) setUnixTime(static_cast<uint32_t>(now));
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      return true;
    }
    delay(50);
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  return false;
}

bool TotpService::isTimeValid() const {
  if (manualTimeValid_) return unixTime() > 1700000000UL;
  time_t now = 0;
  time(&now);
  return now > 1700000000;
}

uint32_t TotpService::unixTime() const {
  if (manualTimeValid_) return baseEpoch_ + ((millis() - baseMillis_) / 1000UL);
  time_t now = 0;
  time(&now);
  return static_cast<uint32_t>(now);
}

uint8_t TotpService::secondsRemaining() const {
  uint32_t now = unixTime();
  if (now == 0) return 0;
  uint8_t remaining = kTotpPeriodSec - (now % kTotpPeriodSec);
  return remaining == 0 ? kTotpPeriodSec : remaining;
}

bool TotpService::getCode(const char* base32Secret, char outCode[8]) {
  if (!base32Secret || !base32Secret[0] || !isTimeValid()) return false;

  uint8_t secret[64];
  size_t secretLen = decodeBase32(base32Secret, secret, sizeof(secret));
  if (secretLen == 0) return false;

  uint64_t counter = unixTime() / kTotpPeriodSec;
  uint8_t msg[8];
  for (int i = 7; i >= 0; --i) {
    msg[i] = counter & 0xFF;
    counter >>= 8;
  }

  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
  if (!md) return false;
  uint8_t hmac[20];
  if (mbedtls_md_hmac(md, secret, secretLen, msg, sizeof(msg), hmac) != 0) return false;

  int offset = hmac[19] & 0x0F;
  uint32_t binary = ((hmac[offset] & 0x7F) << 24) |
                    ((hmac[offset + 1] & 0xFF) << 16) |
                    ((hmac[offset + 2] & 0xFF) << 8) |
                    (hmac[offset + 3] & 0xFF);
  uint32_t otp = binary % 1000000;
  snprintf(outCode, 8, "%06lu", static_cast<unsigned long>(otp));
  return true;
}

}  // namespace drp

// ===== UiRenderer.cpp =====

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

// ===== VaultManager.cpp =====



namespace drp {

bool VaultManager::begin() {
  pinConfigured_ = false;
  prefs_.begin(kPrefsNs, false);
  pinConfigured_ = prefs_.isKey("pin_salt") && prefs_.isKey("pin_ver");
  if (!pinConfigured_) clearEntries();
  return true;
}

bool VaultManager::hasPin() const { return pinConfigured_; }

void VaultManager::clearEntries() {
  for (size_t i = 0; i < kMaxEntries; ++i) {
    memset(&entries_[i], 0, sizeof(VaultEntry));
    entries_[i].sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
  }
  entryCount_ = 0;
}

bool VaultManager::savePinMetadata(const uint8_t* salt, size_t saltLen, const uint8_t verifier[32]) {
  return prefs_.putString("pin_salt", hexEncode(salt, saltLen)) > 0 &&
         prefs_.putString("pin_ver", hexEncode(verifier, 32)) > 0;
}

bool VaultManager::loadPinMetadata(std::vector<uint8_t>& salt, std::vector<uint8_t>& verifier) const {
  String saltHex = prefs_.getString("pin_salt", "");
  String verHex = prefs_.getString("pin_ver", "");
  if (saltHex.isEmpty() || verHex.isEmpty()) return false;
  return hexDecode(saltHex, salt) && hexDecode(verHex, verifier);
}

bool VaultManager::createOrReset(const String& pin) {
  clearEntries();
  uint8_t salt[16];
  uint8_t verifier[32];
  randomBytes(salt, sizeof(salt));
  if (!deriveKeyFromPin(pin, salt, sizeof(salt), kKdfIterations, key_)) return false;
  if (!createVerifier(key_, salt, sizeof(salt), verifier)) return false;
  pinConfigured_ = savePinMetadata(salt, sizeof(salt), verifier);
  unlocked_ = pinConfigured_;
  return pinConfigured_ && save();
}

bool VaultManager::unlock(const String& pin) {
  std::vector<uint8_t> salt;
  std::vector<uint8_t> verifier;
  if (!loadPinMetadata(salt, verifier) || verifier.size() != 32) return false;

  uint8_t derived[32];
  uint8_t calcVerifier[32];
  if (!deriveKeyFromPin(pin, salt.data(), salt.size(), kKdfIterations, derived)) return false;
  if (!createVerifier(derived, salt.data(), salt.size(), calcVerifier)) return false;
  if (memcmp(calcVerifier, verifier.data(), 32) != 0) {
    secureZero(derived, sizeof(derived));
    return false;
  }

  memcpy(key_, derived, sizeof(key_));
  secureZero(derived, sizeof(derived));
  unlocked_ = true;
  if (!loadEncryptedVault()) {
    lock();
    return false;
  }
  return true;
}

void VaultManager::lock() {
  clearEntries();
  secureZero(key_, sizeof(key_));
  unlocked_ = false;
}

bool VaultManager::isUnlocked() const { return unlocked_; }

size_t VaultManager::count() const { return entryCount_; }
VaultEntry& VaultManager::entry(size_t index) { return entries_[index]; }
const VaultEntry& VaultManager::entry(size_t index) const { return entries_[index]; }

bool VaultManager::addOrUpdate(int index, const VaultEntry& value) {
  if (!unlocked_) return false;
  if (index < 0) {
    if (entryCount_ >= kMaxEntries) return false;
    entries_[entryCount_] = value;
    ++entryCount_;
    return save();
  }
  if (static_cast<size_t>(index) >= entryCount_) return false;
  entries_[index] = value;
  return save();
}

bool VaultManager::remove(size_t index) {
  if (!unlocked_ || index >= entryCount_) return false;
  for (size_t i = index; i + 1 < entryCount_; ++i) entries_[i] = entries_[i + 1];
  if (entryCount_ > 0) {
    memset(&entries_[entryCount_ - 1], 0, sizeof(VaultEntry));
    entries_[entryCount_ - 1].sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
    --entryCount_;
  }
  return save();
}

int VaultManager::favoriteCount() const {
  int c = 0;
  for (size_t i = 0; i < entryCount_; ++i) if (entries_[i].favorite) ++c;
  return c;
}

int VaultManager::favoriteIndexAt(int position) const {
  int c = 0;
  for (size_t i = 0; i < entryCount_; ++i) {
    if (entries_[i].favorite) {
      if (c == position) return static_cast<int>(i);
      ++c;
    }
  }
  return -1;
}

int VaultManager::findExistingImportMatch(const VaultEntry& value) const {
  String site = String(value.site);
  site.toLowerCase();
  String user = String(value.username);
  user.toLowerCase();
  String name = String(value.name);
  name.toLowerCase();

  for (size_t i = 0; i < entryCount_; ++i) {
    String existingSite = String(entries_[i].site);
    existingSite.toLowerCase();
    String existingUser = String(entries_[i].username);
    existingUser.toLowerCase();
    String existingName = String(entries_[i].name);
    existingName.toLowerCase();

    if (!site.isEmpty() && !user.isEmpty() && existingSite == site && existingUser == user) return static_cast<int>(i);
    if (!name.isEmpty() && !user.isEmpty() && existingName == name && existingUser == user) return static_cast<int>(i);
  }
  return -1;
}

bool VaultManager::importEntries(const std::vector<VaultEntry>& values, bool replaceExisting, size_t& acceptedCount, String& errorOut) {
  acceptedCount = 0;
  errorOut = "";
  if (!unlocked_) {
    errorOut = "Unlock vault first.";
    return false;
  }

  if (replaceExisting) clearEntries();

  for (const VaultEntry& value : values) {
    int idx = findExistingImportMatch(value);
    if (idx >= 0) {
      entries_[idx] = value;
      ++acceptedCount;
      continue;
    }
    if (entryCount_ >= kMaxEntries) {
      errorOut = "Vault is full. Increase kMaxEntries or import fewer rows.";
      return false;
    }
    entries_[entryCount_++] = value;
    ++acceptedCount;
  }

  if (!save()) {
    errorOut = "Failed to save imported accounts.";
    return false;
  }
  return true;
}

String VaultManager::serializeVaultJson() const {
  JsonDocument doc;
  doc["version"] = 3;
  JsonArray entries = doc["entries"].to<JsonArray>();
  for (size_t i = 0; i < entryCount_; ++i) {
    JsonObject item = entries.add<JsonObject>();
    item["name"] = entries_[i].name;
    item["site"] = entries_[i].site;
    item["username"] = entries_[i].username;
    item["password"] = entries_[i].password;
    item["totp"] = entries_[i].totpSecret;
    item["favorite"] = entries_[i].favorite;
    item["send_mode"] = entries_[i].sendMode;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

bool VaultManager::deserializeVaultJson(const String& json) {
  JsonDocument doc;
  auto err = deserializeJson(doc, json);
  if (err) return false;
  JsonArray entries = doc["entries"].as<JsonArray>();
  clearEntries();
  for (JsonObject item : entries) {
    if (entryCount_ >= kMaxEntries) break;
    VaultEntry& e = entries_[entryCount_++];
    safeCopy(e.name, item["name"].as<String>(), sizeof(e.name));
    safeCopy(e.site, item["site"].as<String>(), sizeof(e.site));
    safeCopy(e.username, item["username"].as<String>(), sizeof(e.username));
    safeCopy(e.password, item["password"].as<String>(), sizeof(e.password));
    safeCopy(e.totpSecret, item["totp"].as<String>(), sizeof(e.totpSecret));
    e.favorite = item["favorite"] | false;
    e.sendMode = item["send_mode"] | static_cast<uint8_t>(SendMode::UsernameTabPassword);
  }
  return true;
}

bool VaultManager::loadEncryptedVault() {
  clearEntries();
  String cipherHex = prefs_.getString("vault_ct", "");
  if (cipherHex.isEmpty()) return true;

  std::vector<uint8_t> cipher, iv, tag, plain;
  if (!hexDecode(cipherHex, cipher) ||
      !hexDecode(prefs_.getString("vault_iv", ""), iv) ||
      !hexDecode(prefs_.getString("vault_tag", ""), tag)) return false;
  if (iv.size() != 12 || tag.size() != 16) return false;

  if (!aesGcmDecrypt(key_, cipher.data(), cipher.size(), iv.data(), tag.data(), plain)) return false;
  String json;
  json.reserve(plain.size());
  for (uint8_t b : plain) json += static_cast<char>(b);
  return deserializeVaultJson(json);
}

bool VaultManager::save() {
  if (!unlocked_) return false;
  String json = serializeVaultJson();
  std::vector<uint8_t> cipher;
  uint8_t iv[12];
  uint8_t tag[16];
  if (!aesGcmEncrypt(key_, reinterpret_cast<const uint8_t*>(json.c_str()), json.length(), cipher, iv, tag)) return false;
  return prefs_.putString("vault_ct", hexEncode(cipher.data(), cipher.size())) > 0 &&
         prefs_.putString("vault_iv", hexEncode(iv, sizeof(iv))) > 0 &&
         prefs_.putString("vault_tag", hexEncode(tag, sizeof(tag))) > 0;
}

bool VaultManager::changePin(const String& oldPin, const String& newPin) {
  if (!unlock(oldPin)) return false;
  String currentVault = serializeVaultJson();
  uint8_t salt[16];
  uint8_t verifier[32];
  randomBytes(salt, sizeof(salt));
  if (!deriveKeyFromPin(newPin, salt, sizeof(salt), kKdfIterations, key_)) return false;
  if (!createVerifier(key_, salt, sizeof(salt), verifier)) return false;
  if (!savePinMetadata(salt, sizeof(salt), verifier)) return false;
  pinConfigured_ = true;
  unlocked_ = true;
  if (!deserializeVaultJson(currentVault)) return false;
  return save();
}

String VaultManager::exportBackup(const String& backupPassphrase) {
  if (!unlocked_) return "";
  String payload = serializeVaultJson();
  uint8_t salt[16];
  uint8_t key[32];
  uint8_t iv[12];
  uint8_t tag[16];
  randomBytes(salt, sizeof(salt));
  if (!deriveKeyFromPin(backupPassphrase, salt, sizeof(salt), kKdfIterations, key)) return "";
  std::vector<uint8_t> cipher;
  if (!aesGcmEncrypt(key, reinterpret_cast<const uint8_t*>(payload.c_str()), payload.length(), cipher, iv, tag)) {
    secureZero(key, sizeof(key));
    return "";
  }
  secureZero(key, sizeof(key));

  JsonDocument doc;
  doc["format"] = "drp2_backup";
  doc["version"] = 2;
  doc["iterations"] = kKdfIterations;
  doc["salt"] = hexEncode(salt, sizeof(salt));
  doc["iv"] = hexEncode(iv, sizeof(iv));
  doc["tag"] = hexEncode(tag, sizeof(tag));
  doc["ciphertext"] = hexEncode(cipher.data(), cipher.size());
  String out;
  serializeJsonPretty(doc, out);
  return out;
}

bool VaultManager::importBackup(const String& backupPassphrase, const String& payload, String& errorOut) {
  if (!unlocked_) {
    errorOut = "Unlock vault first.";
    return false;
  }
  JsonDocument doc;
  auto err = deserializeJson(doc, payload);
  if (err) {
    errorOut = "Invalid backup JSON.";
    return false;
  }
  if (String(doc["format"].as<const char*>()) != "drp2_backup") {
    errorOut = "Unsupported backup format.";
    return false;
  }
  std::vector<uint8_t> salt, iv, tag, ct, plain;
  if (!hexDecode(doc["salt"].as<String>(), salt) || !hexDecode(doc["iv"].as<String>(), iv) ||
      !hexDecode(doc["tag"].as<String>(), tag) || !hexDecode(doc["ciphertext"].as<String>(), ct)) {
    errorOut = "Invalid backup fields.";
    return false;
  }
  if (salt.empty() || iv.size() != 12 || tag.size() != 16) {
    errorOut = "Corrupt backup parameters.";
    return false;
  }
  uint8_t backupKey[32];
  uint32_t iterations = doc["iterations"] | kKdfIterations;
  if (!deriveKeyFromPin(backupPassphrase, salt.data(), salt.size(), iterations, backupKey)) {
    errorOut = "Backup KDF failed.";
    return false;
  }
  bool ok = aesGcmDecrypt(backupKey, ct.data(), ct.size(), iv.data(), tag.data(), plain);
  secureZero(backupKey, sizeof(backupKey));
  if (!ok) {
    errorOut = "Wrong backup passphrase or corrupted file.";
    return false;
  }
  String json;
  json.reserve(plain.size());
  for (uint8_t b : plain) json += static_cast<char>(b);
  if (!deserializeVaultJson(json)) {
    errorOut = "Backup payload invalid.";
    return false;
  }
  if (!save()) {
    errorOut = "Failed to save imported vault.";
    return false;
  }
  errorOut = "";
  return true;
}

}  // namespace drp

// ===== DrPasswords_V2_ArduinoIDE.ino =====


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
  gSettings.apPassword[0] = '';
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
  s.apPassword[0] = '';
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

