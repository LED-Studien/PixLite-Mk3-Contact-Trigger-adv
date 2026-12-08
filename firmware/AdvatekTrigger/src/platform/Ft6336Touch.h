#pragma once

#include "DisplayCommon.h"

#if defined(ADVATEK_DISPLAY_ST7796)

#include <Wire.h>

namespace advatek {

// Polled FT6336 capacitive touch controller. It shares the Arduino Wire bus
// with the TCA9554 expander, so no second I2C driver claims the same pins.
// Only the display task calls read() after St7796Display::begin() started Wire.
class Ft6336Touch {
 public:
  static constexpr const char *DETECTED_MESSAGE = "Touch controller FT6336 detected";
  static constexpr const char *MISSING_MESSAGE =
      "Touch controller FT6336 did not respond; on-screen buttons disabled";

  // Maps the controller's native portrait coordinates (320 x 480) onto the
  // landscape screen (480 x 320) used by the display.
  static constexpr bool SWAP_XY = true;
  static constexpr bool INVERT_X = false;
  static constexpr bool INVERT_Y = true;

  explicit Ft6336Touch(const St7796DisplayPins &pins) : pins_(pins) {}

  bool begin() {
    Wire.beginTransmission(pins_.touchAddress);
    present_ = Wire.endTransmission() == 0;
    return present_;
  }

  bool present() const { return present_; }

  // Returns true while a finger touches the panel; point is in screen pixels.
  bool read(TouchPoint &point, uint16_t &rawX, uint16_t &rawY) {
    if (!present_) return false;
    Wire.beginTransmission(pins_.touchAddress);
    Wire.write(0x02);  // TD_STATUS, followed by P1_XH, P1_XL, P1_YH, P1_YL
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(static_cast<int>(pins_.touchAddress), 5) != 5) return false;
    uint8_t data[5];
    for (uint8_t i = 0; i < 5; ++i) data[i] = Wire.read();
    const uint8_t touches = data[0] & 0x0F;
    if (touches == 0 || touches > 2) return false;
    rawX = static_cast<uint16_t>(((data[1] & 0x0F) << 8) | data[2]);
    rawY = static_cast<uint16_t>(((data[3] & 0x0F) << 8) | data[4]);
    int16_t x = SWAP_XY ? rawY : rawX;
    int16_t y = SWAP_XY ? rawX : rawY;
    const int16_t width = SWAP_XY ? pins_.nativeHeight : pins_.nativeWidth;
    const int16_t height = SWAP_XY ? pins_.nativeWidth : pins_.nativeHeight;
    if (INVERT_X) x = width - 1 - x;
    if (INVERT_Y) y = height - 1 - y;
    point.x = constrain(x, 0, width - 1);
    point.y = constrain(y, 0, height - 1);
    return true;
  }

 private:
  const St7796DisplayPins &pins_;
  bool present_ = false;
};

}  // namespace advatek

#endif  // ADVATEK_DISPLAY_ST7796
