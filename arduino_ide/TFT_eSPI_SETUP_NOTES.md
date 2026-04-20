# TFT_eSPI Setup Notes

This package already defines the T-Display-S3 display settings through `platformio.ini` build flags.

If the screen does not light up:
1. confirm you are using the standard LILYGO T-Display-S3 board
2. confirm the USB cable is good
3. verify the board enters upload mode correctly
4. verify backlight power is enabled on GPIO15

If TFT_eSPI still shows nothing on your setup, compare against the vendor reference setup for `Setup206_LilyGo_T_Display_S3`.
