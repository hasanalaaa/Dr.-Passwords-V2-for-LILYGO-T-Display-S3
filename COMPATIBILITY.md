# Compatibility

## Primary strategy
- **Windows / macOS / Linux**: prefer **USB HID**
- **Android / iPhone / iPad**: prefer **BLE HID**

## Notes
- USB keyboard mode is the most direct path on desktop operating systems.
- BLE keyboard mode is the practical path for phones and tablets.
- Android USB OTG behavior depends on the device and adapter.
- iPhone and iPad use BLE much more comfortably than direct USB-host setups.

## Important practical note
This firmware package is prepared for broad compatibility by using standard keyboard-style HID output over USB and Bluetooth. Host-specific security prompts, permission dialogs, or keyboard pairing behavior can still vary by operating system version and device model.
