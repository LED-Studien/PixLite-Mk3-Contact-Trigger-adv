#pragma once

#include "../boards/ActiveBoard.h"

#if defined(ADVATEK_HAS_DISPLAY)

#include <Wire.h>

namespace advatek {

namespace rgb565 {
inline constexpr uint16_t color(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
inline constexpr uint16_t BLACK = color(0, 0, 0);
inline constexpr uint16_t WHITE = color(255, 255, 255);
inline constexpr uint16_t GREY = color(160, 160, 160);
inline constexpr uint16_t DARK_GREY = color(70, 70, 70);
inline constexpr uint16_t PANEL = color(32, 32, 32);
inline constexpr uint16_t ORANGE = color(241, 90, 44);  // Advatek orange
inline constexpr uint16_t RED = color(230, 70, 60);
}  // namespace rgb565

struct TouchPoint {
  int16_t x;
  int16_t y;
};

// Both Waveshare touch boards drive the panel reset through output
// `resetBit` of a TCA9554 I/O expander (register 1 = output port,
// register 3 = configuration, 0 = output). Wire must already be started.
// Returns false if the expander did not acknowledge.
inline bool writeTca9554(uint8_t address, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

inline bool resetPanelThroughTca9554(uint8_t address, uint8_t resetBit) {
  const uint8_t bit = static_cast<uint8_t>(1U << resetBit);
  bool ok = writeTca9554(address, 0x01, bit);
  ok = writeTca9554(address, 0x03, static_cast<uint8_t>(~bit)) && ok;
  delay(10);
  ok = writeTca9554(address, 0x01, 0x00) && ok;
  delay(10);
  ok = writeTca9554(address, 0x01, bit) && ok;
  delay(150);
  return ok;
}

}  // namespace advatek

#endif  // ADVATEK_HAS_DISPLAY
