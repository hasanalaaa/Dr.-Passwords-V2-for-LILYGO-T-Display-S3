#pragma once

#include <Arduino.h>
#include "Config.h"
#include "USB.h"
#include "USBHIDKeyboard.h"
#if DRP_HAS_BLE_KEYBOARD
#include <BleKeyboard.h>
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
