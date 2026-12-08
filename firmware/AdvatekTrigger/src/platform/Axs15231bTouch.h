#pragma once

#include "DisplayCommon.h"

#if defined(ADVATEK_DISPLAY_AXS15231B)

#include <Wire.h>

namespace advatek {

// Polled touch part of the AXS15231B. It shares the Arduino Wire bus with the
// TCA9554 expander; only the display task calls read() after
// Axs15231bDisplay::begin() started Wire.
//
// Protocol: write the 11-byte read command, then read 8 bytes:
// [1] number of points, [2] event (bits 7-6: 0 down, 2 contact, 1 up) and
// X bits 11-8, [3] X bits 7-0, [4] Y bits 11-8, [5] Y bits 7-0.
// Raw coordinates are in the panel's native portrait frame (320 x 480).
class Axs15231bTouch {
 public:
  static constexpr const char *DETECTED_MESSAGE = "Touch controller AXS15231B detected";
  static constexpr const char *MISSING_MESSAGE =
      "Touch controller AXS15231B did not respond; on-screen buttons disabled";
  // Maps native portrait coordinates onto the landscape screen (rotation 1).
  static constexpr bool SWAP_XY = true;
  static constexpr bool INVERT_X = false;
  static constexpr bool INVERT_Y = true;

  explicit Axs15231bTouch(const Axs15231bDisplayPins &pins) : pins_(pins) {}

  bool begin() {
    Wire.beginTransmission(pins_.touchAddress);
    present_ = Wire.endTransmission() == 0;
    return present_;
  }

  bool present() const { return present_; }

  // Returns true while a finger touches the panel; point is in screen pixels.
  bool read(TouchPoint &point, uint16_t &rawX, uint16_t &rawY) {
    if (!present_) return false;
    static const uint8_t READ_COMMAND[11] = {0xB5, 0xAB, 0xA5, 0x5A, 0x00, 0x00,
                                             0x00, 0x08, 0x00, 0x00, 0x00};
    Wire.beginTransmission(pins_.touchAddress);
    Wire.write(READ_COMMAND, sizeof(READ_COMMAND));
    if (Wire.endTransmission() != 0) return false;
    if (Wire.requestFrom(static_cast<int>(pins_.touchAddress), 8) != 8) return false;
    uint8_t data[8];
    for (uint8_t i = 0; i < 8; ++i) data[i] = Wire.read();
    const uint8_t touches = data[1];
    const uint8_t event = data[2] >> 6;
    if (touches == 0 || touches > 2 || event == 1) return false;
    rawX = static_cast<uint16_t>(((data[2] & 0x0F) << 8) | data[3]);
    rawY = static_cast<uint16_t>(((data[4] & 0x0F) << 8) | data[5]);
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
  const Axs15231bDisplayPins &pins_;
  bool present_ = false;
};

}  // namespace advatek

#endif  // ADVATEK_DISPLAY_AXS15231B
