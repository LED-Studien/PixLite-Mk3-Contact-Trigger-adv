#pragma once

#include "../boards/ActiveBoard.h"

#if defined(ADVATEK_DISPLAY_ST7796)

// Requires the LovyanGFX library (Arduino Library Manager: "LovyanGFX",
// FreeBSD licence, tested with 1.3.0). Only boards with an onboard display
// include this header, so the other board artifacts stay dependency-free.
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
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
    const bool expanderOk = resetPanelThroughExpander();
    device_.init();
    device_.setRotation(St7796Device::ROTATION);
    device_.fillScreen(rgb565::BLACK);
    device_.setBrightness(255);
    return expanderOk;
  }

  lgfx::LGFX_Device &device() { return device_; }

 private:
  bool writeExpander(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(pins_.expanderAddress);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
  }

  // TCA9554: register 1 = output port, register 3 = configuration (0 = output).
  bool resetPanelThroughExpander() {
    const uint8_t bit = static_cast<uint8_t>(1U << pins_.expanderResetBit);
    bool ok = writeExpander(0x01, bit);
    ok = writeExpander(0x03, static_cast<uint8_t>(~bit)) && ok;
    delay(10);
    ok = writeExpander(0x01, 0x00) && ok;
    delay(10);
    ok = writeExpander(0x01, bit) && ok;
    delay(150);
    return ok;
  }

  const St7796DisplayPins &pins_;
  St7796Device device_;
};

}  // namespace advatek

#endif  // ADVATEK_DISPLAY_ST7796
