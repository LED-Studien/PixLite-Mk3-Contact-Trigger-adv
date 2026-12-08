#pragma once

#include "DisplayCommon.h"

#if defined(ADVATEK_DISPLAY_ST7796)

// Requires the LovyanGFX library (Arduino Library Manager: "LovyanGFX",
// FreeBSD licence, tested with 1.3.0). Only boards with an onboard display
// include this header, so the other board artifacts stay dependency-free.
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <Wire.h>

namespace advatek {

// LovyanGFX device for the ST7796 SPI panel. Chip select is tied low on the
// PCB; the panel reset is driven through the TCA9554 I/O expander, which
// LovyanGFX does not know, so St7796Display pulses it before init().
class St7796Device : public lgfx::LGFX_Device {
 public:
  // Landscape 480 x 320 (LovyanGFX rotation 1). Use 3 to turn it by 180°;
  // values 4-7 are the mirrored variants and appear upside down/mirrored.
  static constexpr uint8_t ROTATION = 1;

  explicit St7796Device(const St7796DisplayPins &pins) {
    {
      auto cfg = bus_.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = pins.sclk;
      cfg.pin_mosi = pins.mosi;
      cfg.pin_miso = pins.miso;
      cfg.pin_dc = pins.dataCommand;
      bus_.config(cfg);
      panel_.setBus(&bus_);
    }
    {
      auto cfg = panel_.config();
      cfg.pin_cs = -1;
      cfg.pin_rst = -1;
      cfg.pin_busy = -1;
      cfg.panel_width = pins.nativeWidth;
      cfg.panel_height = pins.nativeHeight;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.readable = false;
      cfg.invert = true;      // IPS panel
      cfg.rgb_order = false;  // BGR, as used by the panel
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      panel_.config(cfg);
    }
    {
      auto cfg = light_.config();
      cfg.pin_bl = pins.backlight;
      cfg.invert = false;
      cfg.freq = 44100;
      cfg.pwm_channel = 7;
      light_.config(cfg);
      panel_.setLight(&light_);
    }
    setPanel(&panel_);
  }

 private:
  lgfx::Panel_ST7796 panel_;
  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM light_;
};

class St7796Display {
 public:
  explicit St7796Display(const St7796DisplayPins &pins) : pins_(pins), device_(pins) {}

  // Returns false if the TCA9554 did not acknowledge the panel reset.
  bool begin() {
    Wire.begin(pins_.i2cSda, pins_.i2cScl, 400000);
    const bool expanderOk =
        resetPanelThroughTca9554(pins_.expanderAddress, pins_.expanderResetBit);
    device_.init();
    device_.setRotation(St7796Device::ROTATION);
    device_.fillScreen(rgb565::BLACK);
    device_.setBrightness(255);
    return expanderOk;
  }

  lgfx::LGFX_Device &device() { return device_; }

  // Drawing goes straight to the panel, so there is nothing to flush.
  void markDirty() {}
  void present() {}

 private:
  const St7796DisplayPins &pins_;
  St7796Device device_;
};

}  // namespace advatek

#endif  // ADVATEK_DISPLAY_ST7796
