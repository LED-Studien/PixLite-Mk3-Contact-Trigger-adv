#pragma once

#include "DisplayCommon.h"

#if defined(ADVATEK_DISPLAY_AXS15231B)

// Requires two libraries (Arduino Library Manager):
// - "LovyanGFX" (FreeBSD licence, tested with 1.3.0): sprites and fonts, the
//   same drawing code as on the ST7796 board.
// - "GFX Library for Arduino" (BSD licence, tested with 1.7.0): QSPI bus and
//   the AXS15231B 320x480 init sequence.
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <Arduino_GFX_Library.h>
#include <Wire.h>

namespace advatek {

// AXS15231B on QSPI. Over QSPI the controller ignores the row start of a
// partial write window, so the UI draws into a full-screen frame buffer in
// PSRAM and present() sends the whole frame (320 x 480 x 2 bytes, about
// 20 ms at 40 MHz) whenever something was drawn.
class Axs15231bDisplay {
 public:
  // Landscape 480 x 320 like the ST7796 board (LovyanGFX rotation 1). Use 3
  // to turn it by 180°. The touch mapping in Axs15231bTouch follows rotation 1.
  static constexpr uint8_t ROTATION = 1;
  static constexpr uint32_t QSPI_HZ = 40000000;

  explicit Axs15231bDisplay(const Axs15231bDisplayPins &pins)
      : pins_(pins),
        bus_(pins.cs, pins.sclk, pins.data0, pins.data1, pins.data2, pins.data3),
        panel_(&bus_, GFX_NOT_DEFINED, 0, false, pins.nativeWidth, pins.nativeHeight, 0, 0, 0,
               0, axs15231b_320480_type1_init_operations,
               sizeof(axs15231b_320480_type1_init_operations)) {}

  // Returns false if the TCA9554 did not acknowledge the panel reset.
  bool begin() {
    Wire.begin(pins_.i2cSda, pins_.i2cScl, 400000);
    const bool expanderOk =
        resetPanelThroughTca9554(pins_.expanderAddress, pins_.expanderResetBit);
    panel_.begin(QSPI_HZ);
    frame_.setColorDepth(16);
    frame_.setPsram(true);
    if (frame_.createSprite(pins_.nativeWidth, pins_.nativeHeight)) {
      frame_.setRotation(ROTATION);
      frame_.fillScreen(rgb565::BLACK);
      dirty_ = true;
      present();
    }
    pinMode(pins_.backlight, OUTPUT);
    digitalWrite(pins_.backlight, HIGH);
    return expanderOk;
  }

  // The UI draws into the frame buffer; width()/height() are landscape.
  LGFX_Sprite &device() { return frame_; }

  void markDirty() { dirty_ = true; }

  // Sends the frame buffer to the panel if anything was drawn since the
  // last call. LovyanGFX keeps 16-bit sprites big-endian, as the panel wants.
  void present() {
    if (!dirty_ || !frame_.getBuffer()) return;
    dirty_ = false;
    panel_.draw16bitBeRGBBitmap(0, 0, static_cast<uint16_t *>(frame_.getBuffer()),
                                pins_.nativeWidth, pins_.nativeHeight);
  }

 private:
  const Axs15231bDisplayPins &pins_;
  Arduino_ESP32QSPI bus_;
  Arduino_AXS15231B panel_;
  LGFX_Sprite frame_{};
  bool dirty_ = false;
};

}  // namespace advatek

#endif  // ADVATEK_DISPLAY_AXS15231B
