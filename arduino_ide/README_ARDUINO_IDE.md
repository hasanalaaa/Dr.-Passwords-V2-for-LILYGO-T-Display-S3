# Dr. Passwords V2 - Arduino IDE Build

This folder is prepared for **Arduino IDE**.

## Target board
- LILYGO T-Display-S3
- ESP32-S3
- ST7789 170x320

## Required Arduino libraries
Install these libraries from Library Manager or from their GitHub releases:

- ArduinoJson
- TFT_eSPI
- TOTP
- BleKeyboard (optional for Bluetooth HID)

Included with ESP32 Arduino core:
- WiFi
- WebServer
- DNSServer
- Preferences
- USB
- USBHIDKeyboard
- mbedTLS

## Board settings
Use an ESP32 core version that supports ESP32-S3 USB HID.
Suggested:
- Board: ESP32S3 Dev Module or LILYGO T-Display-S3 compatible profile
- USB CDC On Boot: Enabled
- USB Mode: Hardware CDC and JTAG or TinyUSB/USB-OTG depending on your core version
- PSRAM: Enabled if available
- Partition Scheme: Default 4MB with spiffs or larger

## Important TFT_eSPI step
Open TFT_eSPI User_Setup_Select.h and enable the LilyGO setup that matches the T-Display-S3.
Common choice:
- Setup206_LilyGo_T_Display_S3.h

## Main sketch
Open:
- DrPasswords_V2_ArduinoIDE.ino

Arduino IDE will automatically load the other .cpp and .h files in the same sketch folder.

## Default first boot
- Default PIN: 1234
- Portal SSID: Dr. Passwords
- Portal password: generated automatically on every reboot and shown on the device screen
