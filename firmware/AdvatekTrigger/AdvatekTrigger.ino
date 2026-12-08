/*
  Advatek PixLite Mk3 Contact Trigger

  Canonical modular firmware. End users may instead download the generated
  board-specific single-file sketch from `generated/`.

  SPDX-License-Identifier: MIT

  https://github.com/advatekcommunitylabs/PixLite-Mk3-Contact-Trigger/blob/main/docs/FLASHING-WITH-ARDUINO.md

  esp32 by Espressif Systems  version 3.3.10
  ESP32S3 Dev Module
  Arduino IDE option	Required value
  Board	ESP32S3 Dev Module
  Flash Size	16MB (128Mb)
  Partition Scheme	Huge APP (3MB No OTA/1MB SPIFFS)
  PSRAM	OPI PSRAM
  USB Mode	Hardware CDC and JTAG
  USB CDC On Boot	Enabled
  Erase All Flash Before Sketch Upload	Disabled

  Check the first boot
  Open Tools → Serial Monitor and select 115200 baud. A healthy boot reports:

  firmware 1.0.0-beta.6;
  board profile esp32-s3-devkitc-1-wifi (default, ESP32-S3-DevKitC-1 N16R8);
  16 MB flash;
  usable 8 MB PSRAM.
  Do not continue if the log reports the wrong board profile or degraded PSRAM.

  Default board: ESP32-S3-DevKitC-1 N16R8, Wi-Fi only.
  Contacts (to GND): GPIO 4, 5, 6, 7, 15, 16, 17, 18 (header J1, in a row).
  Status LED: GPIO48 (board v1.0/clones); for v1.1 build with
  -DADVATEK_DEVKITC_STATUS_LED_PIN=38.
  First start: join Wi-Fi "Advatek-Trigger-XXXXXX", open http://192.168.4.1/,
  enter the operational Wi-Fi under Network -> Advanced, save and restart.
  Afterwards open http://advatrigger.local/ in the same network as the PixLite.
  Hold BOOT 5-14 s to reopen the recovery access point for 15 minutes.

  Waveshare boards: define ADVATEK_BOARD_WAVESHARE_ESP32_S3_ETH or
  ADVATEK_BOARD_WAVESHARE_ESP32_S3_ETH_8DI_8RO (see platformio.ini).
*/

#include "src/platform/App.h"

advatek::App application;

void setup() {
  application.begin();
}

void loop() {
  application.loop();
}
