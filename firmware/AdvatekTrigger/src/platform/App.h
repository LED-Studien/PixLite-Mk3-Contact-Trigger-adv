#pragma once

#include <esp_heap_caps.h>
#include <esp_system.h>

#include "../boards/ActiveBoard.h"
#include "../core/ActionPolicy.h"
#include "../core/InputEngine.h"
#include "../core/MediaRefreshPolicy.h"
#include "../core/PixLiteTargets.h"
#include "../core/RecoveryPolicy.h"
#include "../core/Versions.h"
#include "ActionMailbox.h"
#include "AdarDiscovery.h"
#include "ConfigStore.h"
#include "Diagnostics.h"
#include "MemoryResources.h"
#include "NetworkManager.h"
#include "PixLiteClient.h"
#include "DisplayUi.h"
#include "WebApi.h"

namespace advatek {

class App : public WebApiDelegate
#if defined(ADVATEK_DISPLAY_ST7796)
    , public DisplayInputSink
#endif
{
 public:
  App()
      : board_(activeBoardProfile()),
        log_(memory_),
        network_(board_, config_, log_),
        discovery_(network_, log_, memory_),
        pixlite_(config_, log_, memory_),
        web_(config_, board_, store_, discovery_, pixlite_, log_, memory_, *this) {}

  void begin() {
    Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
    // The USB serial log must never stall the firmware. When the board is
    // plugged into a PC that does not read the port, each write would
    // otherwise wait up to 20 x 100 ms for the full TX buffer, freezing the
    // touch UI and input handling. Unread output is dropped instead.
    Serial.setTxTimeoutMs(0);
#endif
    delay(100);
    const bool memoryReady = memory_.begin();
    log_.begin();
    log_.addf(
        LogLevel::Info,
        "Boot firmware=%s source=%s board=%s profile=%s",
        FIRMWARE_VERSION,
        SOURCE_REVISION,
        board_.id,
        board_.profileVersion);
    log_.addf(
        LogLevel::Info,
        "Hardware flash=%lu PSRAM=%lu freePSRAM=%lu mode=%s",
        static_cast<unsigned long>(ESP.getFlashChipSize()),
        static_cast<unsigned long>(ESP.getPsramSize()),
        static_cast<unsigned long>(ESP.getFreePsram()),
        memoryReady ? "normal" : "degraded-recovery");
    log_.addf(
        LogLevel::Info,
        "Reset reason=%s (%d)",
        resetReasonName(esp_reset_reason()),
        static_cast<int>(esp_reset_reason()));
    char suffix[7];
    const uint64_t chip = ESP.getEfuseMac();
    snprintf(suffix, sizeof(suffix), "%06llX", chip & 0xFFFFFFULL);
    // Ethernet commissioning uses a predictable first-run mDNS name. The
    // recovery AP keeps a unique SSID so installers can identify its unit.
    const char *hostname = "advatrigger";
    char apName[40];
    snprintf(apName, sizeof(apName), "Advatek-Trigger-%s", suffix);

    if (!store_.begin()) {
      log_.add(LogLevel::Error, "Configuration storage (NVS) could not be opened; settings will not persist");
    }
    const bool loaded = store_.load(config_, board_, hostname);
    size_t nvsUsed = 0;
    size_t nvsTotal = 0;
    if (!store_.usingDedicatedPartition()) {
      log_.add(
          LogLevel::Warning,
          "Partition cfgnvs missing (stock partition scheme); configuration stays in default NVS");
    } else if (store_.movedFromDefaultNvs()) {
      log_.add(LogLevel::Info, "Configuration moved to dedicated NVS partition cfgnvs");
    }
    if (store_.nvsUsage(nvsUsed, nvsTotal)) {
      // Each save rewrites one slot; warn early if NVS is running out of room.
      const bool tight = nvsTotal && nvsUsed * 100U / nvsTotal >= 85U;
      log_.addf(
          tight ? LogLevel::Warning : LogLevel::Info,
          "Config NVS usage %u of %u entries (%u bytes per slot)",
          static_cast<unsigned>(nvsUsed),
          static_cast<unsigned>(nvsTotal),
          static_cast<unsigned>(sizeof(AppConfig)));
    }
    // Preserve a clear release-to-ready sequence across the one-time direct
    // recovery restart: white means "recovery is starting"; cyan means the
    // isolated Ethernet service is ready for the computer to connect.
    if (NetworkManager::directEthernetRecoveryBootRequested()) {
      showRecoveryStartingWhite();
    } else {
      showStatusOrange();
    }
    log_.addf(
        LogLevel::Info,
        "%s configuration schema %u (%s)",
        loaded ? "Loaded" : "Created default",
        config_.schemaVersion,
        board_.id);
    if (!memoryReady) {
      log_.add(
          LogLevel::Error,
          "PSRAM workspace unavailable; recovery UI active and discovery/config imports disabled");
    }
    if (ESP.getFlashChipSize() <
        static_cast<uint32_t>(board_.minimumFlashMb) * 1024U * 1024U) {
      log_.addf(
          LogLevel::Error,
          "Expected at least %u MB flash was not detected",
          board_.minimumFlashMb);
    }
    if (board_.requiresPsram &&
        ESP.getPsramSize() <
            static_cast<uint32_t>(board_.minimumPsramMb) * 1024U * 1024U) {
      log_.addf(
          LogLevel::Error,
          "Expected at least %u MB PSRAM was not detected",
          board_.minimumPsramMb);
    }
    sampleMemory(true);
    configurePins();
    pinMode(board_.recoveryButtonPin, INPUT_PULLUP);
    network_.begin(apName);
    web_.begin();
    // Live industrial-board testing showed the combined HTTP, ADAR and PixLite
    // call path could leave less than 200 bytes free in the original 12 KB
    // task. The extra 8 KB remains well inside the internal-heap budget and
    // gives network failures enough headroom to unwind safely.
    xTaskCreatePinnedToCore(networkTaskEntry, "network", 20480, this, 1, &networkTask_, 0);
#if defined(ADVATEK_DISPLAY_ST7796)
    const bool displayExpanderOk = display_.begin();
    log_.add(
        displayExpanderOk ? LogLevel::Info : LogLevel::Warning,
        displayExpanderOk
            ? "Display started"
            : "Display started, but the TCA9554 panel reset did not respond");
    log_.add(
        display_.touchReady() ? LogLevel::Info : LogLevel::Warning,
        display_.touchReady()
            ? "Touch controller FT6336 detected"
            : "Touch controller FT6336 did not respond; on-screen buttons disabled");
    // Drawing takes a few milliseconds; keep it off the input-scanning loop.
    xTaskCreatePinnedToCore(displayTaskEntry, "display", 8192, this, 1, &displayTask_, 0);
#endif
  }

  // On-screen buttons (display task). Momentary buttons follow the finger;
  // maintained inputs toggle a latch on every tap.
  void setTouchInput(uint8_t index, bool pressed)
#if defined(ADVATEK_DISPLAY_ST7796)
      override
#endif
  {
    if (index >= MAX_INPUTS || !board_.touchInputs) return;
    // Push buttons (Next/Previous scene, Brighter/Darker which ramp while
    // held, ...) follow the finger and leave the current selection alone.
    if (touchPushInput(index)) {
      touchTapUntil_[index] = 0;
      touchActive_[index] = pressed;
      return;
    }
    // Playback actions form one selection group: a tap selects the input
    // and releases the previously selected one. The new selection is applied
    // by scanInputs() only after the old one has released, so its off action
    // always goes out before the new on action.
    if (!pressed || touchPending_ == index || touchSlider(index)) return;
    if (touchSelected_ == index) {
      touchActive_[index] = false;
      touchSelected_ = -1;
      return;
    }
    if (touchSelected_ >= 0) touchActive_[touchSelected_] = false;
    touchPendingSince_ = millis();
    touchPending_ = static_cast<int8_t>(index);
  }

  // "Set intensity" inputs are shown as a 0-100 % slider. Every value is
  // handed to scanInputs(), which publishes it as the input's on action.
  void setTouchIntensity(uint8_t index, uint8_t percent)
#if defined(ADVATEK_DISPLAY_ST7796)
      override
#endif
  {
    if (index >= MAX_INPUTS || !board_.touchInputs || !touchSlider(index)) return;
    touchIntensity_[index] = static_cast<uint8_t>((percent > 100 ? 100 : percent) + 1);
  }

  void tapTouchInput(uint8_t index)
#if defined(ADVATEK_DISPLAY_ST7796)
      override
#endif
  {
    if (index >= MAX_INPUTS || !board_.touchInputs || !touchPushInput(index)) return;
    // Hold the contact just past the debounce time so the tap registers.
    const uint32_t until = millis() + config_.inputs[index].debounceMs + 60U;
    touchTapUntil_[index] = until ? until : 1;
    touchActive_[index] = true;
  }

  // On-screen behaviour follows the on action (the contact type only applies
  // to wired contacts): actions that change what the PixLite outputs form one
  // selection group, everything else is a push button.
  bool touchSelectionInput(uint8_t index) const {
    switch (config_.inputs[index].onAction.kind) {
      case ActionKind::PlayScene:
      case ActionKind::PlayPlaylist:
      case ActionKind::StopPlayback:
      case ActionKind::BlankOutputs:
      case ActionKind::TestColor:
      case ActionKind::TestColorFade:
        return true;
      default:
        return false;
    }
  }

  bool touchPushInput(uint8_t index) const {
    return !touchSelectionInput(index) && !touchSlider(index);
  }

  bool touchSlider(uint8_t index) const {
    return config_.inputs[index].onAction.kind == ActionKind::SetIntensity;
  }

  bool touchHoldInput(uint8_t index) const {
    const ActionKind kind = config_.inputs[index].onAction.kind;
    return kind == ActionKind::IntensityBrighter || kind == ActionKind::IntensityDarker;
  }

  bool inputActive(uint8_t index) const {
    return index < MAX_INPUTS && runtime_[index].initialized && runtime_[index].stableActive;
  }

  void loop() {
    scanInputs();
    scanRecoveryButton();
    const uint32_t now = millis();
    updateStatusLed(now);
    if (factoryResetRequested_ && dueAt(now, factoryResetDueAt_)) {
      performFactoryReset();
    }
    delay(2);
  }

  String stateJson() override {
    const PixLiteStatus &status = pixlite_.primaryStatus();
    const PixLiteConfig *primary =
        config_.pixliteCount
            ? &config_.pixlites[
                  config_.primaryPixliteIndex < config_.pixliteCount
                      ? config_.primaryPixliteIndex
                      : 0]
            : nullptr;
    String json = "{\"firmwareVersion\":\"" + String(FIRMWARE_VERSION) + "\",";
    json += "\"webVersion\":\"" + String(WEB_UI_VERSION) + "\",";
    json += "\"sourceRevision\":\"" + String(SOURCE_REVISION) + "\",";
    json += "\"boardId\":\"" + jsonEscape(board_.id) + "\",";
    json += "\"boardProfileVersion\":\"" + jsonEscape(board_.profileVersion) + "\",";
    json += "\"hostname\":\"" + jsonEscape(config_.network.hostname) + "\",";
    json += "\"uplink\":\"" +
            String(config_.network.uplink == UplinkMode::Ethernet ? "ethernet" : "wifi") + "\",";
    json += "\"uplinkOnline\":" + String(network_.uplinkConnected() ? "true" : "false") + ",";
    json += "\"ip\":\"" + network_.localIP().toString() + "\",";
    json += "\"apRunning\":" + String(network_.accessPointRunning() ? "true" : "false") + ",";
    json += "\"ethernetRecoveryRunning\":" +
            String(network_.ethernetRecoveryRunning() ? "true" : "false") + ",";
    json += "\"statusLed\":{\"enabled\":" +
            String(config_.statusLed.enabled ? "true" : "false") +
            ",\"brightnessPercent\":" +
            String(config_.statusLed.brightnessPercent) + "},";
    json += "\"pinRemappingRequired\":" +
            String(configurationNeedsRemap(config_, board_) ? "true" : "false") + ",";
    json += "\"degradedMode\":" + String(memory_.ready ? "false" : "true") + ",";
    json += "\"memory\":{\"flashBytes\":" + String(ESP.getFlashChipSize()) + ",";
    json += "\"internalFree\":" + String(memorySnapshot_.internalFree) + ",";
    json += "\"internalMinimum\":" + String(memorySnapshot_.internalMinimum) + ",";
    json += "\"internalLargestBlock\":" + String(memorySnapshot_.internalLargestBlock) + ",";
    json += "\"psramTotal\":" + String(ESP.getPsramSize()) + ",";
    json += "\"psramFree\":" + String(ESP.getFreePsram()) + ",";
    json += "\"networkTaskStackWatermarkBytes\":" +
            String(memorySnapshot_.networkStackWatermarkBytes) + ",";
    json += "\"resetReason\":\"" + String(resetReasonName(esp_reset_reason())) + "\",";
    json += "\"resetReasonCode\":" + String(static_cast<int>(esp_reset_reason())) + ",";
    json += "\"uptimeMs\":" + String(millis()) + "},";
    json += "\"ethernet\":{\"initialized\":" +
            String(network_.ethernetInitialized() ? "true" : "false") + ",";
    json += "\"initAttempts\":" + String(network_.ethernetInitAttempts()) + ",";
    json += "\"linkUp\":" + String(network_.ethernetLinkUp() ? "true" : "false") + ",";
    json += "\"addressing\":\"" +
            String(config_.network.ethernet.mode == IpMode::Static ? "static" : "dhcp") + "\",";
    json += "\"linkSpeedMbps\":" + String(network_.ethernetLinkSpeedMbps()) + ",";
    json += "\"fullDuplex\":" +
            String(network_.ethernetFullDuplex() ? "true" : "false") + ",";
    json += "\"failureReason\":\"" +
            jsonEscape(network_.ethernetFailureReason()) + "\"},";
    json += "\"wifi\":{\"statusCode\":" +
            String(network_.wifiStatusCode()) +
            ",\"status\":\"" +
            jsonEscape(network_.wifiStatusName()) +
            "\",\"disconnectReasonCode\":" +
            String(network_.wifiDisconnectReason()) +
            ",\"disconnectReason\":\"" +
            jsonEscape(network_.wifiDisconnectReasonText()) +
            "\",\"rssiDbm\":" +
            String(network_.wifiRssiDbm()) + "},";
    json += "\"pixlite\":{\"online\":" + String(status.online ? "true" : "false") + ",";
    json += "\"host\":\"" + jsonEscape(primary ? primary->host : "") + "\",";
    json += "\"mode\":\"" + jsonEscape(status.mode) + "\",";
    json += "\"currentFile\":\"" + jsonEscape(status.currentFile) + "\",";
    json += "\"latencyMs\":" + String(status.latencyMs) + ",";
    json += "\"error\":\"" + jsonEscape(status.lastError) + "\"},\"pixlites\":[";
    for (uint8_t i = 0; i < config_.pixliteCount && i < MAX_PIXLITES; ++i) {
      if (i) json += ',';
      const PixLiteConfig &target = config_.pixlites[i];
      const PixLiteStatus &targetStatus = pixlite_.status(i);
      json += "{\"id\":\"" + jsonEscape(target.id) +
              "\",\"name\":\"" + jsonEscape(target.displayName) +
              "\",\"mac\":\"" + jsonEscape(target.macAddress) +
              "\",\"host\":\"" + jsonEscape(target.host) +
              "\",\"online\":" + String(targetStatus.online ? "true" : "false") +
              ",\"mode\":\"" + jsonEscape(targetStatus.mode) +
              "\",\"currentFile\":\"" + jsonEscape(targetStatus.currentFile) +
              "\",\"latencyMs\":" + String(targetStatus.latencyMs) +
              ",\"error\":\"" + jsonEscape(targetStatus.lastError) + "\"}";
    }
    json += "],\"inputs\":[";
    for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
      if (i) json += ',';
      json += "{\"active\":" + String(runtime_[i].stableActive ? "true" : "false") +
              ",\"ramping\":" + String(runtime_[i].rampActive ? "true" : "false") +
              ",\"eventSequence\":" + String(runtime_[i].eventSequence) + "}";
    }
    json += "]}";
    return json;
  }

  String inputStateJson() override {
    // This intentionally small response is polled more often than /api/state.
    // eventSequence prevents a complete press/release between polls being lost.
    String json = "{\"inputs\":[";
    json.reserve(420);
    for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
      if (i) json += ',';
      json += "{\"active\":" + String(runtime_[i].stableActive ? "true" : "false") +
              ",\"eventSequence\":" + String(runtime_[i].eventSequence) + "}";
    }
    json += "]}";
    return json;
  }

  bool pixliteOperationsAvailable() const override {
    return !network_.ethernetRecoveryRunning();
  }

  void configurationChanged() override {
    configurePins();
    triggerFlashActive_ = false;
    showStatusOrange();
    log_.add(LogLevel::Info, "Configuration saved");
  }

  void requestFactoryReset() override {
    factoryResetRequested_ = true;
    factoryResetDueAt_ = millis() + 750;
    recoveryLedIntent_ = RecoveryIntent::FactoryReset;
  }

 private:
#if defined(ADVATEK_DISPLAY_ST7796)
  // Touch is polled every 25 ms; the full model (Wi-Fi, status texts) is
  // refreshed twice per second. Drawing happens only when something changed.
  static void displayTaskEntry(void *context) {
    App *app = static_cast<App *>(context);
    uint32_t nextModelAt = 0;
    for (;;) {
      const uint32_t now = millis();
      if (dueAt(now, nextModelAt)) {
        app->fillDisplayModel(app->displayModel_);
        app->display_.update(app->displayModel_);
        nextModelAt = now + 500;
      }
      app->display_.pollTouch(*app);
      bool active[MAX_INPUTS];
      for (uint8_t i = 0; i < MAX_INPUTS; ++i) active[i] = app->inputActive(i);
      app->display_.updateInputActivity(active);
      app->display_.tickMarquee();
      vTaskDelay(pdMS_TO_TICKS(25));
    }
  }

  // What the primary PixLite currently outputs, as reported by its status:
  // the scene/playlist name during playback, otherwise the mode (Live,
  // Blank, Test ...). Empty while no PixLite is configured or reachable.
  void describePlayback(char *out, size_t capacity) {
    out[0] = '\0';
    if (!config_.pixliteCount) return;
    const PixLiteStatus &status = pixlite_.primaryStatus();
    if (!status.online) {
      copyText(out, capacity, "PixLite offline");
      return;
    }
    if (strcasecmp(status.mode, "playback") == 0 &&
        strcasecmp(status.playbackOp, "Blank") == 0) {
      copyText(out, capacity, "Blank");
      return;
    }
    if (strcasecmp(status.mode, "playback") == 0) {
      const char *file = status.currentFile[0] ? status.currentFile : status.lastScene;
      copyText(out, capacity, file);
      char *dot = strrchr(out, '.');
      if (dot && dot != out) *dot = '\0';  // drop .scn / .pll
      if (!out[0]) copyText(out, capacity, "Playback");
      return;
    }
    copyText(out, capacity, status.mode);
    if (out[0] >= 'a' && out[0] <= 'z') out[0] = static_cast<char>(out[0] - 'a' + 'A');
  }

  void fillDisplayModel(DisplayModel &model) {
    memset(&model, 0, sizeof(model));
    DisplayHeader &header = model.header;
    header.wifiConfigured = config_.network.wifiSsid[0] != '\0';
    copyText(header.ssid, sizeof(header.ssid), config_.network.wifiSsid);
    header.wifiConnected = header.wifiConfigured && network_.wifiConnected();
    if (header.wifiConnected) {
      header.signalBars = signalBarsForRssi(network_.wifiRssiDbm());
      copyText(header.deviceIp, sizeof(header.deviceIp), network_.localIP().toString().c_str());
    } else if (header.wifiConfigured) {
      copyText(header.wifiState, sizeof(header.wifiState), "connecting...");
    }
    header.apRunning = network_.accessPointRunning();
    if (header.apRunning) {
      copyText(header.apName, sizeof(header.apName), network_.accessPointName());
      copyText(header.apIp, sizeof(header.apIp), network_.accessPointIP().toString().c_str());
    }
    describePlayback(header.playback, sizeof(header.playback));

    uint8_t enabled = 0;
    for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
      const InputConfig &input = config_.inputs[i];
      DisplayInput &shown = model.inputs[i];
      shown.enabled = input.enabled;
      if (!input.enabled) continue;
      ++enabled;
      const uint8_t gpio = config_.hardware.inputGpios[i];
      shown.active = inputActive(i);
      shown.hasGpio = gpio != PIN_UNASSIGNED && pinAllowed(board_, gpio);
      shown.gpio = shown.hasGpio ? gpio : 0;
      shown.maintained = input.mode == InputMode::Maintained;
      shown.holdToRepeat = touchHoldInput(i);
      shown.selection = touchSelectionInput(i);
      shown.slider = touchSlider(i);
      shown.sliderDefault = input.onAction.intensityPercent;
      shown.normallyClosed = input.normallyClosed;
      copyText(shown.name, sizeof(shown.name), input.name);
      describeAction(input.onAction, shown.onText, sizeof(shown.onText));
      describeAction(input.offAction, shown.offText, sizeof(shown.offText));
    }

    // Same eight facts as the "Contact Trigger" overview of the web page.
    char (*values)[44] = model.status.values;
    const bool online = network_.uplinkConnected();
    copyText(values[0], sizeof(values[0]), online ? network_.localIP().toString().c_str() : "Unavailable");
    snprintf(values[1], sizeof(values[1]), "http://%s.local/", config_.network.hostname);
    uint8_t pixlitesOnline = 0;
    for (uint8_t i = 0; i < config_.pixliteCount && i < MAX_PIXLITES; ++i) {
      if (pixlite_.status(i).online) ++pixlitesOnline;
    }
    snprintf(values[2], sizeof(values[2]), "%u online / %u added", pixlitesOnline, config_.pixliteCount);
    snprintf(values[3], sizeof(values[3]), "%u configured%s", enabled,
             configurationNeedsRemap(config_, board_) ? " / remap required" : "");
    if (header.wifiConnected) {
      snprintf(values[4], sizeof(values[4]), "Connected  %ld dBm",
               static_cast<long>(network_.wifiRssiDbm()));
    } else if (header.apRunning && !header.wifiConfigured) {
      copyText(values[4], sizeof(values[4]), "Setup access point active");
    } else {
      copyText(values[4], sizeof(values[4]), network_.wifiStatusName());
    }
    if (memory_.ready) {
      snprintf(values[5], sizeof(values[5]), "%u KB internal free",
               static_cast<unsigned>(memorySnapshot_.internalFree / 1024));
    } else {
      copyText(values[5], sizeof(values[5]), "Degraded recovery mode");
    }
    copyText(values[6], sizeof(values[6]), FIRMWARE_VERSION);
    snprintf(values[7], sizeof(values[7]), "%lu minutes",
             static_cast<unsigned long>(millis() / 60000UL));
  }
#endif

  static void networkTaskEntry(void *context) {
    static_cast<App *>(context)->networkTask();
  }

  void networkTask() {
    // Each target owns a two-second due time. Poll at most one per task pass so
    // action mailboxes are serviced between HTTP requests; when many targets
    // are due, the loop naturally uses all available network throughput.
    uint32_t pollDue[MAX_PIXLITES];
    uint32_t mediaRefreshDue[MAX_PIXLITES]{};
    uint32_t mediaPrimedIdentity[MAX_PIXLITES]{};
    uint32_t mediaAttemptedIdentity[MAX_PIXLITES]{};
    bool lastStatusPollOnline[MAX_PIXLITES]{};
    const uint32_t pollStartedAt = millis();
    for (uint8_t i = 0; i < MAX_PIXLITES; ++i) {
      pollDue[i] = pollStartedAt + (i * (STATUS_POLL_MS / MAX_PIXLITES));
    }
    uint32_t memoryDue = millis() + 5000;
    uint8_t pollIndex = 0;
    uint8_t mediaIndex = 0;
    for (;;) {
      network_.loop();
      web_.loop();
      const bool uplinkConnected = network_.uplinkConnected();
      // A directly connected recovery computer creates physical Ethernet link
      // but cannot reach the configured PixLite LAN. Keep the recovery UI
      // responsive by suppressing all PixLite HTTP work in this mode.
      const bool pixliteNetworkReady =
          uplinkConnected && !network_.ethernetRecoveryRunning();
      if (!pixliteNetworkReady) {
        // Ensure that restoring Ethernet/Wi-Fi also refreshes every saved
        // controller after its first successful status poll.
        memset(lastStatusPollOnline, 0, sizeof(lastStatusPollOnline));
      }
      PendingAction pending{};
      if (pixliteNetworkReady) {
        for (uint8_t target = 0; target < MAX_PIXLITES; ++target) {
          if (mailboxes_[target].take(pending, millis())) {
            pixlite_.execute(target, pending.action);
            // Ask the controller what it plays now (header, scene steps).
            pollDue[target] = millis() + 300;
          }
        }
      }
      bool mediaRequestAttempted = false;
      if (pixliteNetworkReady && config_.pixliteCount) {
        const uint32_t mediaNow = millis();
        for (uint8_t checked = 0;
             checked < config_.pixliteCount && checked < MAX_PIXLITES;
             ++checked) {
          const uint8_t candidate =
              (mediaIndex + checked) % config_.pixliteCount;
          const uint32_t identity =
              pixliteTargetIdentity(config_.pixlites[candidate]);
          if (mediaAttemptedIdentity[candidate] != identity) {
            // A changed target should load immediately, while a failed load
            // of the same target remains bounded by the retry interval.
            mediaAttemptedIdentity[candidate] = identity;
            mediaRefreshDue[candidate] = mediaNow;
          }
          const bool identityChanged =
              mediaPrimedIdentity[candidate] != identity;
          if (config_.pixlites[candidate].enabled &&
              config_.pixlites[candidate].host[0] &&
              dueAt(mediaNow, mediaRefreshDue[candidate])) {
            mediaIndex = (candidate + 1) % config_.pixliteCount;
            mediaRequestAttempted = true;
            const bool loaded = identityChanged
                ? pixlite_.connectAndLoad(candidate)
                : pixlite_.refreshMedia(candidate);
            if (loaded) {
              mediaPrimedIdentity[candidate] = identity;
              // A successful version/media exchange already proves this
              // target is reachable; do not make the first status poll cause
              // a duplicate media refresh on a normal boot.
              lastStatusPollOnline[candidate] = true;
            }
            mediaRefreshDue[candidate] =
                mediaNow + (loaded ? MEDIA_REFRESH_MS : MEDIA_RETRY_MS);
            break;
          }
        }
      }
      // Do not issue a status poll in the same pass as version/media loading;
      // action mailboxes get another scheduling opportunity between requests.
      if (!mediaRequestAttempted &&
          pixliteNetworkReady &&
          config_.pixliteCount) {
        const uint32_t pollNow = millis();
        for (uint8_t checked = 0;
             checked < config_.pixliteCount && checked < MAX_PIXLITES;
             ++checked) {
          const uint8_t candidate =
              (pollIndex + checked) % config_.pixliteCount;
          if (config_.pixlites[candidate].enabled &&
              config_.pixlites[candidate].host[0] &&
              dueAt(pollNow, pollDue[candidate])) {
            pollIndex = (candidate + 1) % config_.pixliteCount;
            pollDue[candidate] = pollNow + STATUS_POLL_MS;
            const bool previouslyOnline = lastStatusPollOnline[candidate];
            const bool pollSucceeded = pixlite_.pollStatus(candidate);
            lastStatusPollOnline[candidate] = pollSucceeded;
            if (mediaRefreshRequiredAfterPoll(
                    previouslyOnline, pollSucceeded)) {
              // The next task pass performs the serialized fileList request,
              // leaving this pass free to return to trigger action handling.
              mediaRefreshDue[candidate] = pollNow;
              log_.addf(
                  LogLevel::Info,
                  "%s reconnected; refreshing media",
                  config_.pixlites[candidate].displayName);
            }
            break;
          }
        }
      }
      if (dueAt(millis(), memoryDue)) {
        memoryDue = millis() + 5000;
        sampleMemory(false);
      }
      vTaskDelay(pdMS_TO_TICKS(2));
    }
  }

  static uint32_t pixliteTargetIdentity(const PixLiteConfig &target) {
    // A small stable fingerprint detects target changes without retaining
    // another copy of every hostname on the already-bounded network stack.
    uint32_t hash = 2166136261UL;
    const char *parts[] = {target.id, target.macAddress, target.host};
    for (const char *part : parts) {
      while (*part) {
        hash ^= static_cast<uint8_t>(*part++);
        hash *= 16777619UL;
      }
      hash ^= 0xFF;
      hash *= 16777619UL;
    }
    return hash ? hash : 1;
  }

  void configurePins() {
    for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
      runtime_[i].initialized = false;
      touchActive_[i] = false;
      touchTapUntil_[i] = 0;
      touchSelected_ = -1;
      touchPending_ = -1;
      const uint8_t gpio = config_.hardware.inputGpios[i];
      if (config_.inputs[i].enabled && gpio != PIN_UNASSIGNED && pinAllowed(board_, gpio)) {
        pinMode(gpio, INPUT_PULLUP);
      }
    }
  }

  void publishTouchIntensities(uint32_t now) {
    for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
      const uint8_t requested = touchIntensity_[i];
      if (!requested) continue;
      touchIntensity_[i] = 0;
      if (!config_.inputs[i].enabled || !touchSlider(i)) continue;
      ActionConfig action = config_.inputs[i].onAction;
      action.intensityPercent = static_cast<uint8_t>(requested - 1);
      publishAction(i, true, action, now);
    }
  }

  // Releases the on-screen selection without an off action (the selected
  // scene is no longer what plays after Next/Previous scene).
  void clearTouchSelectionSilently(uint32_t now) {
    if (!board_.touchInputs) return;
    touchPending_ = -1;
    const int8_t selected = touchSelected_;
    if (selected < 0) return;
    touchSelected_ = -1;
    touchActive_[selected] = false;
    InputRuntime &runtime = runtime_[selected];
    runtime.lastRawActive = false;
    runtime.stableActive = false;
    runtime.rawChangedAt = now;
    runtime.rampActive = false;
  }

  void applyPendingTouchSelection(uint32_t now) {
    const int8_t pending = touchPending_;
    if (pending < 0) return;
    const int8_t previous = touchSelected_;
    if (previous >= 0) {
      const InputRuntime &old = runtime_[previous];
      const bool released = !old.initialized || !old.stableActive;
      // A wired contact may keep the old input active; do not wait forever.
      const uint32_t limit = config_.inputs[previous].debounceMs + 50U;
      if (!released && static_cast<uint32_t>(now - touchPendingSince_) < limit) return;
    }
    touchActive_[pending] = true;
    touchSelected_ = pending;
    touchPending_ = -1;
  }

  void scanInputs() {
    const uint32_t now = millis();
    if (board_.touchInputs) {
      for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
        const uint32_t until = touchTapUntil_[i];
        if (until && dueAt(now, until)) {
          touchTapUntil_[i] = 0;
          touchActive_[i] = false;
        }
      }
      applyPendingTouchSelection(now);
      publishTouchIntensities(now);
    }
    for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
      const InputConfig &input = config_.inputs[i];
      InputRuntime &runtime = runtime_[i];
      if (!input.enabled) {
        runtime.rampActive = false;
        continue;
      }
      const uint8_t gpio = config_.hardware.inputGpios[i];
      const bool hasGpio = gpio != PIN_UNASSIGNED && pinAllowed(board_, gpio);
      const bool touch = board_.touchInputs && touchActive_[i];
      if (!hasGpio && !board_.touchInputs) {
        runtime.rampActive = false;
        continue;
      }
      // An on-screen button acts like a closed contact; it is OR-ed with a
      // wired contact on the same input and passes the same debounce/actions.
      bool active = touch;
      if (hasGpio) {
        const bool pinLow = digitalRead(gpio) == LOW;
        active = active || (input.normallyClosed ? !pinLow : pinLow);
      }
      const InputEvent event = InputEngine::update(runtime, active, input.debounceMs, now);
      if (event.occurred) {
        flashStatusLed(now);
        // An inverse edge always stops a held ramp before its own action.
        runtime.rampActive = false;
        const ActionConfig &configured = event.active ? input.onAction : input.offAction;
        ActionConfig action = configured;
        prepareIntensityAction(runtime, action, event.active, now);
        publishAction(i, event.active, action, now);
        if (configured.kind == ActionKind::NextScene ||
            configured.kind == ActionKind::PreviousScene) {
          clearTouchSelectionSilently(now);
        }
      }
      if (runtime.rampActive && dueAt(now, runtime.rampDueAt)) {
        ActionConfig repeated = input.onAction;
        applyRampStep(runtime, repeated);
        runtime.rampDueAt = now + repeated.repeatIntervalMs;
        publishAction(i, true, repeated, now);
      }
    }
  }

  void prepareIntensityAction(
      InputRuntime &runtime,
      ActionConfig &action,
      bool activeEdge,
      uint32_t now) {
    if (!activeEdge ||
        (action.kind != ActionKind::IntensityBrighter &&
         action.kind != ActionKind::IntensityDarker)) {
      return;
    }
    const PixLiteStatus &status = pixlite_.statusForAction(action);
    runtime.rampPercent =
        status.outputCount ? factorToPercent(status.outputs[0].programmedFactor) : action.intensityPercent;
    applyRampStep(runtime, action);
    runtime.rampActive = true;
    runtime.rampDueAt = now + action.holdDelayMs;
  }

  void applyRampStep(InputRuntime &runtime, ActionConfig &action) {
    runtime.rampPercent = nextRampPercent(
        runtime.rampPercent,
        action.intensityStepPercent,
        action.kind == ActionKind::IntensityDarker);
    action.intensityPercent = runtime.rampPercent;
  }

  void publishAction(
      uint8_t inputIndex,
      bool activeEdge,
      const ActionConfig &action,
      uint32_t now) {
    if (action.kind == ActionKind::None) return;
    const int8_t target = pixLiteIndexById(config_, action.targetId);
    if (target < 0) {
      log_.addf(
          LogLevel::Warning,
          "Input %u action ignored because its PixLite target is unavailable",
          inputIndex + 1);
      return;
    }
    // Latest-event-wins is maintained independently for every PixLite so two
    // contacts aimed at different controllers cannot discard one another.
    mailboxes_[target].publish(inputIndex, activeEdge, action, now);
  }

  void scanRecoveryButton() {
    const bool pressed = digitalRead(board_.recoveryButtonPin) == LOW;
    const uint32_t now = millis();
    if (pressed && !recoveryPressed_) {
      recoveryPressed_ = true;
      recoveryStartedAt_ = now;
    } else if (pressed) {
      recoveryLedIntent_ = recoveryIntentForDuration(now - recoveryStartedAt_);
    } else if (!pressed && recoveryPressed_) {
      recoveryPressed_ = false;
      const uint32_t duration = now - recoveryStartedAt_;
      const RecoveryIntent intent = recoveryIntentForDuration(duration);
      if (intent == RecoveryIntent::FactoryReset) {
        requestFactoryReset();
      } else if (intent == RecoveryIntent::ClearAuthentication) {
        // End the orange/white hold indication deterministically on white.
        // The WS2812 retains this state through the short software restart,
        // and begin() restores white before direct recovery reaches cyan.
        showRecoveryStartingWhite();
        store_.clearAuthentication(config_);
        const bool recoveryStarted = network_.openRecoveryNetwork();
        if (recoveryStarted) {
          recoveryLedIntent_ = RecoveryIntent::None;
          recoveryFeedbackUntil_ = 0;
        } else {
          recoveryLedIntent_ = RecoveryIntent::None;
          recoveryFailureUntil_ = now + 5000;
        }
        log_.add(
            LogLevel::Warning,
            recoveryStarted
                ? "BOOT recovery cleared local authentication and opened the selected recovery connection"
                : "BOOT recovery cleared local authentication but the selected recovery connection was refused");
      } else {
        recoveryLedIntent_ = RecoveryIntent::None;
        if (intent == RecoveryIntent::Cancelled) {
          log_.add(LogLevel::Info, "BOOT recovery cancelled after 20-second hold");
        }
        showStatusOrange();
      }
    }
  }

  void performFactoryReset() {
    log_.add(LogLevel::Warning, "Factory reset requested");
    store_.clearAll();
    delay(200);
    ESP.restart();
  }

  void showStatusOrange() {
    if (board_.statusLedPin < 0) return;
    if (!config_.statusLed.enabled) {
      writeStatusLed(0, 0, 0);
      return;
    }
    // Tuned on the fitted WS2812 so the status color reads as orange rather
    // than pink through the board and enclosure.
    writeStatusLed(
        scaleStatusLedChannel(255),
        scaleStatusLedChannel(48),
        0);
  }

  void showRecoveryStartingWhite() {
    if (board_.statusLedPin < 0) return;
    // Recovery feedback must remain visible even if the normal status LED was
    // disabled or dimmed in the web interface.
    writeStatusLed(255, 255, 255);
  }

  void flashStatusLed(uint32_t now) {
    if (board_.statusLedPin < 0 || !config_.statusLed.enabled) return;
    const uint8_t white = scaleStatusLedChannel(255);
    writeStatusLed(white, white, white);
    triggerFlashActive_ = true;
    triggerFlashUntil_ = now + 120;
  }

  void updateStatusLed(uint32_t now) {
    if (board_.statusLedPin < 0) return;
    // Recovery feedback overrides the user brightness/off preference so a
    // person holding BOOT can safely see which release zone is armed.
    if (recoveryFailureUntil_) {
      if (dueAt(now, recoveryFailureUntil_)) {
        recoveryFailureUntil_ = 0;
        showStatusOrange();
      } else {
        writeStatusLed(((now / 250U) & 1U) == 0 ? 255 : 0, 0, 0);
        return;
      }
    }
    if (recoveryLedIntent_ == RecoveryIntent::FactoryReset) {
      writeStatusLed(255, 0, 0);
      return;
    }
    if (recoveryLedIntent_ == RecoveryIntent::ClearAuthentication) {
      if (!recoveryPressed_ && dueAt(now, recoveryFeedbackUntil_)) {
        recoveryLedIntent_ = RecoveryIntent::None;
        recoveryFeedbackUntil_ = 0;
      } else if (((now / 250U) & 1U) == 0) {
        writeStatusLed(255, 48, 0);
      } else {
        writeStatusLed(255, 255, 255);
        return;
      }
      if (recoveryLedIntent_ == RecoveryIntent::ClearAuthentication) return;
    }
    if (recoveryPressed_ &&
        recoveryLedIntent_ == RecoveryIntent::Cancelled) {
      showStatusOrange();
      return;
    }
    if (network_.accessPointRunning()) {
      const uint8_t blue = ((now / 500U) & 1U) == 0 ? 255 : 32;
      writeStatusLed(0, 0, blue);
      return;
    }
    if (network_.ethernetRecoveryRunning()) {
      const uint8_t cyan = ((now / 500U) & 1U) == 0 ? 255 : 32;
      writeStatusLed(0, cyan, cyan);
      return;
    }
    if (triggerFlashActive_ && dueAt(now, triggerFlashUntil_)) {
      triggerFlashActive_ = false;
      showStatusOrange();
    }
  }

  void writeStatusLed(uint8_t red, uint8_t green, uint8_t blue) {
    if (board_.statusLedPin < 0) return;
    const rgb_led_color_order_t order =
        board_.statusLedColorOrder == StatusLedColorOrder::Rgb
            ? LED_COLOR_ORDER_RGB
            : LED_COLOR_ORDER_GRB;
    rgbLedWriteOrdered(board_.statusLedPin, order, red, green, blue);
  }

  uint8_t scaleStatusLedChannel(uint8_t channel) const {
    const uint8_t brightness =
        config_.statusLed.brightnessPercent > 100
            ? 100
            : config_.statusLed.brightnessPercent;
    return static_cast<uint8_t>(
        (static_cast<uint16_t>(channel) * brightness + 50U) / 100U);
  }

  void sampleMemory(bool initial) {
    memorySnapshot_.internalFree =
        heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    memorySnapshot_.internalMinimum =
        heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    memorySnapshot_.internalLargestBlock =
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    // ESP-IDF reports this value in bytes, unlike upstream FreeRTOS where the
    // value is expressed in StackType_t words.
    memorySnapshot_.networkStackWatermarkBytes =
        networkTask_ ? uxTaskGetStackHighWaterMark(networkTask_) : 0;
    if ((initial || memorySnapshot_.internalFree < 64U * 1024U) && !warnedFreeHeap_) {
      if (memorySnapshot_.internalFree < 64U * 1024U) {
        log_.add(LogLevel::Warning, "Internal free heap crossed below 64 KB");
        warnedFreeHeap_ = true;
      }
    }
    if (memorySnapshot_.internalLargestBlock < 32U * 1024U && !warnedLargestBlock_) {
      log_.add(LogLevel::Warning, "Largest internal heap block crossed below 32 KB");
      warnedLargestBlock_ = true;
    }
    if (networkTask_ && memorySnapshot_.networkStackWatermarkBytes < 3U * 1024U &&
        !warnedNetworkStack_) {
      log_.add(LogLevel::Warning, "Network task stack watermark crossed below 3 KB");
      warnedNetworkStack_ = true;
    }
  }

  static const char *resetReasonName(esp_reset_reason_t reason) {
    switch (reason) {
      case ESP_RST_POWERON: return "power-on";
      case ESP_RST_EXT: return "external";
      case ESP_RST_SW: return "software";
      case ESP_RST_PANIC: return "panic";
      case ESP_RST_INT_WDT: return "interrupt-watchdog";
      case ESP_RST_TASK_WDT: return "task-watchdog";
      case ESP_RST_WDT: return "watchdog";
      case ESP_RST_DEEPSLEEP: return "deep-sleep";
      case ESP_RST_BROWNOUT: return "brownout";
      case ESP_RST_SDIO: return "sdio";
      default: return "unknown";
    }
  }

  struct MemorySnapshot {
    size_t internalFree = 0;
    size_t internalMinimum = 0;
    size_t internalLargestBlock = 0;
    size_t networkStackWatermarkBytes = 0;
  };

  const BoardProfile &board_;
  AppConfig config_{};
  InputRuntime runtime_[MAX_INPUTS]{};
  MemoryResources memory_;
  Diagnostics log_;
  ConfigStore store_;
  NetworkManager network_;
  AdarDiscovery discovery_;
  PixLiteClient pixlite_;
  ActionMailbox mailboxes_[MAX_PIXLITES];
  WebApi web_;
  TaskHandle_t networkTask_ = nullptr;
  volatile bool touchActive_[MAX_INPUTS]{};
  volatile int8_t touchSelected_ = -1;
  volatile uint32_t touchTapUntil_[MAX_INPUTS]{};  // 0 = no tap pulse running
  volatile uint8_t touchIntensity_[MAX_INPUTS]{};  // 0 = none, else percent + 1
  volatile int8_t touchPending_ = -1;
  volatile uint32_t touchPendingSince_ = 0;
#if defined(ADVATEK_DISPLAY_ST7796)
  DisplayUi display_{WAVESHARE_TOUCH_LCD_35_DISPLAY};
  DisplayModel displayModel_{};
  TaskHandle_t displayTask_ = nullptr;
#endif
  bool recoveryPressed_ = false;
  bool factoryResetRequested_ = false;
  uint32_t recoveryStartedAt_ = 0;
  uint32_t recoveryFeedbackUntil_ = 0;
  uint32_t recoveryFailureUntil_ = 0;
  uint32_t factoryResetDueAt_ = 0;
  RecoveryIntent recoveryLedIntent_ = RecoveryIntent::None;
  uint32_t triggerFlashUntil_ = 0;
  bool triggerFlashActive_ = false;
  MemorySnapshot memorySnapshot_{};
  bool warnedFreeHeap_ = false;
  bool warnedLargestBlock_ = false;
  bool warnedNetworkStack_ = false;
};

}  // namespace advatek
