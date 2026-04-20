#include "HidService.h"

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
