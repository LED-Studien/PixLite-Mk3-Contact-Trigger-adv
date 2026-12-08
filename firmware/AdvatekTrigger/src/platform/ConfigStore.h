#pragma once

#include <Preferences.h>
#include <esp_partition.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <stdlib.h>

#include "../boards/BoardProfile.h"
#include "../core/Defaults.h"
#include "../core/ConfigMigration.h"
#include "../core/Types.h"
#include "../core/Util.h"
#include "../core/Validation.h"

namespace advatek {

class ConfigStore {
 public:
  // The configuration lives in its own NVS partition ("cfgnvs", see
  // partitions.csv). Firmware flashed with the stock "Huge APP" table has no
  // such partition and keeps using the default NVS as before.
  bool begin() {
    bool opened = preferences_.begin(NAMESPACE, false, CONFIG_PARTITION);
    if (!opened && esp_partition_find_first(
                       ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS,
                       CONFIG_PARTITION)) {
      // The partition exists but holds foreign data (e.g. a file system of a
      // previously flashed demo firmware): format it once and retry.
      nvs_flash_erase_partition(CONFIG_PARTITION);
      opened = preferences_.begin(NAMESPACE, false, CONFIG_PARTITION);
    }
    if (opened) {
      partition_ = CONFIG_PARTITION;
      movedFromDefaultNvs_ = moveFromDefaultNvs();
      return true;
    }
    partition_ = nullptr;
    return preferences_.begin(NAMESPACE, false);
  }

  bool usingDedicatedPartition() const { return partition_ != nullptr; }
  bool movedFromDefaultNvs() const { return movedFromDefaultNvs_; }

  bool load(AppConfig &config, const BoardProfile &board, const char *hostname) {
    AppConfig *a = static_cast<AppConfig *>(calloc(1, sizeof(AppConfig)));
    AppConfig *b = static_cast<AppConfig *>(calloc(1, sizeof(AppConfig)));
    if (!a || !b) {
      free(a);
      free(b);
      setDefaultConfig(config, board, hostname);
      return false;
    }
    bool migratedA = false;
    bool migratedB = false;
    const bool validA = readSlot("configA", *a, board, migratedA);
    const bool validB = readSlot("configB", *b, board, migratedB);
    if (!validA && !validB) {
      free(a);
      free(b);
      setDefaultConfig(config, board, hostname);
      return false;
    }
    const bool selectA = validA && (!validB || a->sequence >= b->sequence);
    config = selectA ? *a : *b;
    bool migrated = selectA ? migratedA : migratedB;
    const UplinkMode storedUplink = config.network.uplink;
    const AccessPointMode storedRecovery = config.network.accessPointMode;
    applyBoardNetworkConstraints(config.network, board);
    if (config.network.uplink != storedUplink ||
        config.network.accessPointMode != storedRecovery) {
      migrated = true;
    }
    free(a);
    free(b);
    if (migrated) save(config);
    return true;
  }

  bool save(AppConfig &config) {
    const uint32_t previousSequence = config.sequence;
    config.magic = MAGIC;
    config.schemaVersion = CONFIG_SCHEMA_VERSION;
    ++config.sequence;
    config.crc32 = 0;
    config.crc32 = crc32Bytes(reinterpret_cast<const uint8_t *>(&config), sizeof(config));
    const char *slot = (config.sequence & 1U) ? "configA" : "configB";
    if (preferences_.putBytes(slot, &config, sizeof(config)) == sizeof(config)) {
      return true;
    }
    // Repeated bench upgrades can leave insufficient contiguous NVS space for
    // the next large blob. This is the inactive slot, so removing and retrying
    // it preserves the last CRC-valid record throughout the operation.
    preferences_.remove(slot);
    if (preferences_.putBytes(slot, &config, sizeof(config)) == sizeof(config)) {
      return true;
    }
    // Keep the parity pointing at the last valid slot. A later save will retry
    // the same inactive slot instead of risking the only known-good record.
    config.sequence = previousSequence;
    config.crc32 = 0;
    return false;
  }

  void clearAll() { preferences_.clear(); }

  // Entry usage (32-byte entries) of the NVS partition holding both config
  // slots. One page is always kept free by NVS for garbage collection.
  bool nvsUsage(size_t &used, size_t &total) const {
    nvs_stats_t stats{};
    if (nvs_get_stats(partition_, &stats) != ESP_OK) return false;
    used = stats.used_entries;
    total = stats.total_entries;
    return true;
  }

  void clearAuthentication(AppConfig &config) {
    memset(config.network.accessPointPassword, 0, sizeof(config.network.accessPointPassword));
    memset(config.security.webPasswordSalt, 0, sizeof(config.security.webPasswordSalt));
    memset(config.security.webPasswordHash, 0, sizeof(config.security.webPasswordHash));
    save(config);
  }

 private:
  static constexpr uint32_t MAGIC = 0x41544354UL;
  static constexpr const char *NAMESPACE = "adv-trigger";
  static constexpr const char *CONFIG_PARTITION = "cfgnvs";

  // Copies both stored slots byte-for-byte from the default NVS into the
  // dedicated partition (only while it holds no configuration yet), then
  // removes them from the default NVS. readSlot() still validates/migrates.
  bool moveFromDefaultNvs() {
    if (preferences_.isKey("configA") || preferences_.isKey("configB")) return false;
    Preferences legacy;
    if (!legacy.begin(NAMESPACE, false)) return false;
    bool copied = false;
    bool complete = true;
    const char *slots[] = {"configA", "configB"};
    for (const char *slot : slots) {
      const size_t length = legacy.getBytesLength(slot);
      if (!length) continue;
      uint8_t *raw = static_cast<uint8_t *>(malloc(length));
      if (!raw) {
        complete = false;
        continue;
      }
      const bool ok = legacy.getBytes(slot, raw, length) == length &&
                      preferences_.putBytes(slot, raw, length) == length;
      free(raw);
      copied = copied || ok;
      complete = complete && ok;
    }
    // Only free the old location once every slot arrived safely.
    if (copied && complete) legacy.clear();
    legacy.end();
    return copied;
  }

  const char *partition_ = nullptr;
  bool movedFromDefaultNvs_ = false;

  bool readSlot(
      const char *key,
      AppConfig &config,
      const BoardProfile &board,
      bool &migrated) {
    const size_t storedLength = preferences_.getBytesLength(key);
    size_t maximumLength = sizeof(AppConfig);
    if (sizeof(AppConfigV1) > maximumLength) maximumLength = sizeof(AppConfigV1);
    if (sizeof(AppConfigV2) > maximumLength) maximumLength = sizeof(AppConfigV2);
    if (sizeof(AppConfigV3) > maximumLength) maximumLength = sizeof(AppConfigV3);
    if (sizeof(AppConfigV4) > maximumLength) maximumLength = sizeof(AppConfigV4);
    if (sizeof(AppConfigV5) > maximumLength) maximumLength = sizeof(AppConfigV5);
    if (storedLength < offsetof(AppConfig, hardware) || storedLength > maximumLength) return false;
    uint8_t *raw = static_cast<uint8_t *>(calloc(1, storedLength));
    if (!raw) return false;
    if (preferences_.getBytes(key, raw, storedLength) != storedLength) {
      free(raw);
      return false;
    }
    const AppConfig *header = reinterpret_cast<const AppConfig *>(raw);
    if (header->magic != MAGIC) {
      free(raw);
      return false;
    }
    const uint32_t expected = header->crc32;
    reinterpret_cast<AppConfig *>(raw)->crc32 = 0;
    const bool crcValid = expected == crc32Bytes(raw, storedLength);
    bool decoded = false;
    if (crcValid) {
      decoded = migrateStoredConfig(
          raw,
          storedLength,
          config,
          board.id,
          board.profileVersion,
          board.allowedInputPins,
          board.allowedInputPinCount,
          migrated);
    }
    free(raw);
    return decoded;
  }

  Preferences preferences_;
};

}  // namespace advatek
