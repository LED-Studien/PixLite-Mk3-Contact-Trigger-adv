#pragma once

#include "BoardProfile.h"

namespace advatek {

// Espressif ESP32-S3-DevKitC-1 N16R8 (16 MB quad flash, 8 MB octal PSRAM)
// without any Ethernet hardware. Wi-Fi Station is the only operational uplink
// and an unconfigured unit opens its setup access point automatically.
//
// The eight contacts are consecutive pins on header J1
// (4, 5, 6, 7, 15, 16, 17, 18), so a single 8-way connector plus GND can be
// used. Each contact switches its GPIO to GND against the internal pull-up.
inline constexpr uint8_t DEVKITC_INPUT_PINS[] = {4, 5, 6, 7, 15, 16, 17, 18};

// Espressif moved the onboard WS2812 from GPIO48 (board v1.0 and most N16R8
// clones) to GPIO38 (board v1.1). Both pins are reserved; override the active
// one with -DADVATEK_DEVKITC_STATUS_LED_PIN=38 if your board is v1.1.
#ifndef ADVATEK_DEVKITC_STATUS_LED_PIN
#define ADVATEK_DEVKITC_STATUS_LED_PIN 48
#endif

inline constexpr PinReservation DEVKITC_RESERVED_PINS[] = {
    {0, "BOOT and credential recovery"},
    {3, "ESP32-S3 strapping pin"},
    {19, "USB D-"},
    {20, "USB D+"},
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
    {38, "Onboard RGB LED (board v1.1)"},
    {43, "UART transmit (USB-UART port)"},
    {44, "UART receive (USB-UART port)"},
    {45, "ESP32-S3 strapping pin"},
    {46, "ESP32-S3 strapping pin"},
    {48, "Onboard RGB LED (board v1.0 and clones)"},
};

inline bool beginNoEthernet(const BoardProfile &) { return false; }

inline const BoardProfile ESP32_S3_DEVKITC_1_WIFI = {
    "esp32-s3-devkitc-1-wifi",
    "ESP32-S3-DevKitC-1 N16R8 (Wi-Fi)",
    "1.0.0",
    EthernetKind::None,
    {-1, -1, -1, -1, -1, -1, -1},
    InputHardwareKind::DirectGpioToGround,
    "",
    DEVKITC_INPUT_PINS,
    static_cast<uint8_t>(sizeof(DEVKITC_INPUT_PINS) / sizeof(DEVKITC_INPUT_PINS[0])),
    nullptr,
    0,
    DEVKITC_RESERVED_PINS,
    static_cast<uint8_t>(sizeof(DEVKITC_RESERVED_PINS) / sizeof(DEVKITC_RESERVED_PINS[0])),
    8,
    0,
    ADVATEK_DEVKITC_STATUS_LED_PIN,
    StatusLedColorOrder::Grb,
    true,
    16,
    8,
    {false, -1, -1, 0},
    beginNoEthernet,
};

}  // namespace advatek
