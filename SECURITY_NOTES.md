# Security Notes

## Included protections
- AES-256-GCM encrypted vault at rest
- PBKDF2-derived key from the device PIN
- auto-lock after inactivity
- retry penalty after repeated wrong PIN attempts
- portal login code shown on the device display
- encrypted backup export / import flow

## Important limits
This is still an ESP32-based DIY hardware project.
It is stronger than the original prototype, but it is not a certified secure element product or tamper-resistant commercial HSM.

## Good practice
- Change the default PIN immediately.
- Change the default AP password immediately.
- Delete plaintext CSV exports after import.
- Keep backup passphrases separate from the backup file.
- Do not leave the portal open longer than necessary.
