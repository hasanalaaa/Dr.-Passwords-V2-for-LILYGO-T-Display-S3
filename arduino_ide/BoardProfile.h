#pragma once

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
