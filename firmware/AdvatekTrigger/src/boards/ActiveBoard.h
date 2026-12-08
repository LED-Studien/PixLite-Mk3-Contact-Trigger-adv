#pragma once

#include "Esp32S3DevKitC1Wifi.h"
#include "WaveshareEsp32S3Eth.h"
#include "WaveshareEsp32S3Eth8Di8Ro.h"
#include "WaveshareEsp32S3TouchLcd35.h"
#include "WaveshareEsp32S3TouchLcd35B.h"

// Boards with an onboard display enable the on-device status screen.
#if defined(ADVATEK_BOARD_WAVESHARE_ESP32_S3_TOUCH_LCD_35)
#define ADVATEK_DISPLAY_ST7796 1
#elif defined(ADVATEK_BOARD_WAVESHARE_ESP32_S3_TOUCH_LCD_35B)
#define ADVATEK_DISPLAY_AXS15231B 1
#endif
#if defined(ADVATEK_DISPLAY_ST7796) || defined(ADVATEK_DISPLAY_AXS15231B)
#define ADVATEK_HAS_DISPLAY 1
#endif

namespace advatek {

// Generated Arduino sketches define exactly one target macro. The canonical
// maintainer build defaults to the ESP32-S3-DevKitC-1 Wi-Fi profile.
inline const BoardProfile &activeBoardProfile() {
#if defined(ADVATEK_BOARD_WAVESHARE_ESP32_S3_ETH_8DI_8RO)
  return WAVESHARE_ESP32_S3_ETH_8DI_8RO;
#elif defined(ADVATEK_BOARD_WAVESHARE_ESP32_S3_TOUCH_LCD_35)
  return WAVESHARE_ESP32_S3_TOUCH_LCD_35;
#elif defined(ADVATEK_BOARD_WAVESHARE_ESP32_S3_TOUCH_LCD_35B)
  return WAVESHARE_ESP32_S3_TOUCH_LCD_35B;
#elif defined(ADVATEK_BOARD_WAVESHARE_ESP32_S3_ETH)
  return WAVESHARE_ESP32_S3_ETH;
#else
  return ESP32_S3_DEVKITC_1_WIFI;
#endif
}

}  // namespace advatek
