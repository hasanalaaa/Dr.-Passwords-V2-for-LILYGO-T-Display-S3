#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>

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
