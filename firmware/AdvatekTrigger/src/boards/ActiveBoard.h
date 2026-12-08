#pragma once

#include "Esp32S3DevKitC1Wifi.h"
#include "WaveshareEsp32S3Eth.h"
#include "WaveshareEsp32S3Eth8Di8Ro.h"

namespace advatek {

// Generated Arduino sketches define exactly one target macro. The canonical
// maintainer build defaults to the ESP32-S3-DevKitC-1 Wi-Fi profile.
inline const BoardProfile &activeBoardProfile() {
#if defined(ADVATEK_BOARD_WAVESHARE_ESP32_S3_ETH_8DI_8RO)
  return WAVESHARE_ESP32_S3_ETH_8DI_8RO;
#elif defined(ADVATEK_BOARD_WAVESHARE_ESP32_S3_ETH)
  return WAVESHARE_ESP32_S3_ETH;
#else
  return ESP32_S3_DEVKITC_1_WIFI;
#endif
}

}  // namespace advatek
