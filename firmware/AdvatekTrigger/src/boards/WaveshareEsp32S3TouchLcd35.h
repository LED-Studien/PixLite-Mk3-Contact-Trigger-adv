#pragma once

#include "BoardProfile.h"

namespace advatek {

// Waveshare ESP32-S3-Touch-LCD-3.5 (ESP32-S3R8: 8 MB octal PSRAM, 16 MB flash),
// 320x480 ST7796 SPI display with FT6336 touch, Wi-Fi only.
//
// Almost every GPIO is occupied by the display, the shared I2C bus, the TF
// card, the ES8311 audio codec and the camera connector. Contacts are meant
// to be shown and operated on the display later; until then only the UART0
// pins of the expansion header (43/44) are offered as wired contacts. Serial
// logging uses native USB CDC, so UART0 is otherwise unused.
//
// Pin sources: Waveshare example sketches (08_gfx_helloworld, 01_audio_out,
// 03_camera_web_server). GPIO 4 and 14 are not documented in the examples
// and stay reserved until checked against the schematic.
inline constexpr uint8_t WAVESHARE_TOUCH_LCD_35_INPUT_PINS[] = {43, 44};

// ST7796 SPI display wiring. Chip select is tied low on the PCB and the panel
// reset is driven by output 1 of the TCA9554 I/O expander on the I2C bus.
struct St7796DisplayPins {
  int8_t mosi;
  int8_t miso;
  int8_t sclk;
  int8_t dataCommand;
  int8_t backlight;
  int8_t i2cSda;
  int8_t i2cScl;
  uint8_t expanderAddress;
  uint8_t expanderResetBit;
  uint16_t nativeWidth;
  uint16_t nativeHeight;
  uint8_t touchAddress;  // FT6336 on the same I2C bus
};

inline constexpr St7796DisplayPins WAVESHARE_TOUCH_LCD_35_DISPLAY = {
    1, 2, 5, 3, 6, 8, 7, 0x20, 1, 320, 480, 0x38};
inline constexpr PinReservation WAVESHARE_TOUCH_LCD_35_RESERVED_PINS[] = {
    {0, "BOOT and credential recovery"},
    {1, "LCD SPI MOSI"},
    {2, "LCD SPI MISO"},
    {3, "LCD data/command (strapping pin)"},
    {4, "Undocumented in examples (possibly touch interrupt)"},
    {5, "LCD SPI clock"},
    {6, "LCD backlight"},
    {7, "I2C SCL (touch, TCA9554, AXP2101, RTC, IMU, codec, camera)"},
    {8, "I2C SDA (touch, TCA9554, AXP2101, RTC, IMU, codec, camera)"},
    {9, "TF card D0"},
    {10, "TF card CMD"},
    {11, "TF card CLK"},
    {12, "ES8311 I2S MCLK"},
    {13, "ES8311 I2S BCLK"},
    {14, "Undocumented in examples (possibly ES8311 I2S data in)"},
    {15, "ES8311 I2S LRCK"},
    {16, "ES8311 I2S data out"},
    {17, "Camera VSYNC"},
    {18, "Camera HREF"},
    {19, "USB D-"},
    {20, "USB D+"},
    {21, "Camera Y9"},
    {26, "Internally occupied by SPI flash"},
    {27, "Internally occupied by SPI flash"},
    {28, "Internally occupied by SPI flash"},
    {29, "Internally occupied by SPI flash"},
    {30, "Internally occupied by SPI flash"},
    {31, "Internally occupied by SPI flash"},
    {32, "Internally occupied by SPI flash"},
    {33, "Internally occupied by octal PSRAM"},
    {34, "Internally occupied by octal PSRAM"},
    {35, "Internally occupied by octal PSRAM"},
    {36, "Internally occupied by octal PSRAM"},
    {37, "Internally occupied by octal PSRAM"},
    {38, "Camera XCLK"},
    {39, "Camera Y8"},
    {40, "Camera Y7"},
    {41, "Camera PCLK"},
    {42, "Camera Y6"},
    {45, "Camera Y2 (strapping pin)"},
    {46, "Camera Y5 (strapping pin)"},
    {47, "Camera Y3"},
    {48, "Camera Y4"},
};

inline const BoardProfile WAVESHARE_ESP32_S3_TOUCH_LCD_35 = {
    "waveshare-esp32-s3-touch-lcd-3.5",
    "Waveshare ESP32-S3-Touch-LCD-3.5 (Wi-Fi)",
    "0.1.0",
    EthernetKind::None,
    {-1, -1, -1, -1, -1, -1, -1},
    InputHardwareKind::DirectGpioToGround,
    "",
    WAVESHARE_TOUCH_LCD_35_INPUT_PINS,
    static_cast<uint8_t>(
        sizeof(WAVESHARE_TOUCH_LCD_35_INPUT_PINS) /
        sizeof(WAVESHARE_TOUCH_LCD_35_INPUT_PINS[0])),
    nullptr,
    0,
    WAVESHARE_TOUCH_LCD_35_RESERVED_PINS,
    static_cast<uint8_t>(
        sizeof(WAVESHARE_TOUCH_LCD_35_RESERVED_PINS) /
        sizeof(WAVESHARE_TOUCH_LCD_35_RESERVED_PINS[0])),
    8,
    0,
    -1,  // No addressable status LED; status will move to the display.
    StatusLedColorOrder::Grb,
    true,
    16,
    8,
    {false, -1, -1, 0},
    beginNoEthernet,
    true,
};

}  // namespace advatek
