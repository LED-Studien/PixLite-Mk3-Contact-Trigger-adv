#pragma once

#include "BoardProfile.h"

namespace advatek {

// Waveshare ESP32-S3-Touch-LCD-3.5B and 3.5B-C (ESP32-S3R8: 8 MB octal PSRAM,
// 16 MB flash), 320x480 AXS15231B QSPI display with integrated touch, Wi-Fi
// only. The -C variant only adds the OV5640 camera module.
//
// Not the same hardware as the ESP32-S3-Touch-LCD-3.5: the display controller,
// its bus (QSPI instead of SPI), the touch controller and the I2S pins differ.
// The shared parts (I2C on 8/7, TCA9554 panel reset on output 1, backlight on
// GPIO 6, camera connector, TF card) keep the same pins.
//
// As on the 3.5, only the UART0 pins of the expansion header (43/44) are
// offered as wired contacts; everything else is occupied on the board.
//
// Pin sources: third-party board page lcdultrapro.com (cross-checked against
// Waveshare's documentation) and verified on a 3.5B-C on 2026-12-08: display
// init, full-frame QSPI updates and touch on I2C address 0x3B.
inline constexpr uint8_t WAVESHARE_TOUCH_LCD_35B_INPUT_PINS[] = {43, 44};

// AXS15231B QSPI display wiring. The panel and touch reset is driven by
// output 1 of the TCA9554 I/O expander on the I2C bus.
struct Axs15231bDisplayPins {
  int8_t cs;
  int8_t sclk;
  int8_t data0;
  int8_t data1;
  int8_t data2;
  int8_t data3;
  int8_t backlight;
  int8_t i2cSda;
  int8_t i2cScl;
  uint8_t expanderAddress;
  uint8_t expanderResetBit;
  uint16_t nativeWidth;
  uint16_t nativeHeight;
  uint8_t touchAddress;  // AXS15231B touch on the same I2C bus
};

inline constexpr Axs15231bDisplayPins WAVESHARE_TOUCH_LCD_35B_DISPLAY = {
    12, 5, 1, 2, 3, 4, 6, 8, 7, 0x20, 1, 320, 480, 0x3B};

inline constexpr PinReservation WAVESHARE_TOUCH_LCD_35B_RESERVED_PINS[] = {
    {0, "BOOT and credential recovery"},
    {1, "LCD QSPI D0"},
    {2, "LCD QSPI D1"},
    {3, "LCD QSPI D2 (strapping pin)"},
    {4, "LCD QSPI D3"},
    {5, "LCD QSPI clock"},
    {6, "LCD backlight"},
    {7, "I2C SCL (touch, TCA9554, AXP2101, RTC, IMU, codec, camera)"},
    {8, "I2C SDA (touch, TCA9554, AXP2101, RTC, IMU, codec, camera)"},
    {9, "TF card"},
    {10, "TF card"},
    {11, "TF card"},
    {12, "LCD QSPI chip select"},
    {13, "ES8311 I2S BCLK"},
    {14, "ES8311 I2S data"},
    {15, "ES8311 I2S LRCK"},
    {16, "ES8311 I2S data"},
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

inline const BoardProfile WAVESHARE_ESP32_S3_TOUCH_LCD_35B = {
    "waveshare-esp32-s3-touch-lcd-3.5b",
    "Waveshare ESP32-S3-Touch-LCD-3.5B (Wi-Fi)",
    "0.1.0",
    EthernetKind::None,
    {-1, -1, -1, -1, -1, -1, -1},
    InputHardwareKind::DirectGpioToGround,
    "",
    WAVESHARE_TOUCH_LCD_35B_INPUT_PINS,
    static_cast<uint8_t>(
        sizeof(WAVESHARE_TOUCH_LCD_35B_INPUT_PINS) /
        sizeof(WAVESHARE_TOUCH_LCD_35B_INPUT_PINS[0])),
    nullptr,
    0,
    WAVESHARE_TOUCH_LCD_35B_RESERVED_PINS,
    static_cast<uint8_t>(
        sizeof(WAVESHARE_TOUCH_LCD_35B_RESERVED_PINS) /
        sizeof(WAVESHARE_TOUCH_LCD_35B_RESERVED_PINS[0])),
    8,
    0,
    -1,  // No addressable status LED; status is shown on the display.
    StatusLedColorOrder::Grb,
    true,
    16,
    8,
    {false, -1, -1, 0},
    beginNoEthernet,
    true,
};

}  // namespace advatek
