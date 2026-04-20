# Quick Start

## 1. Requirements
- LILYGO T-Display-S3
- USB A to USB C cable (recommended by board vendor)
- Visual Studio Code + PlatformIO

## 2. Open the project
Open this folder in PlatformIO.

## 3. Build and upload
Use the `lilygo-t-display-s3` environment from `platformio.ini`.

## 4. First boot
Default PIN: `1234`

Unlock the device, then open **Secure Portal** from the home screen.

## 5. Connect to the portal
Default AP settings:
- SSID: `Dr. Passwords`
- Password: a new random 16-digit password is shown on the device screen after every reboot

Open the IP shown on the device screen and enter the 6-digit portal code shown on the display.

## 6. Change these immediately
- Vault PIN
- Device name
- BLE keyboard name
- Wi-Fi credentials for NTP time sync

## 7. Add accounts
Use either:
- Add account manually
- Import CSV from Chrome / Apple / 1Password / Bitwarden / generic CSV

## 8. Daily use
- Use the screen and buttons to select an account
- Send username, password, or both
- Open the TOTP screen and send the code if configured
