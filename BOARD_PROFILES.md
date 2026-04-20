# Board Profile

This V2 package targets **LILYGO T-Display-S3**.

## Pins used
- GPIO0  -> OK / BOOT button
- GPIO14 -> BACK button
- GPIO15 -> display backlight power gate
- GPIO38 -> display backlight PWM

## Display
- ST7789
- 170x320
- 8-bit parallel interface
- TFT_eSPI setup is defined by build flags in `platformio.ini`

## Why this matters
The package is already configured for the named board profile, so you should not need to edit TFT_eSPI by hand unless your board variant is different from the standard T-Display-S3.
