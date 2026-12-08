#pragma once

#include "DisplayDriver.h"

#if defined(ADVATEK_HAS_DISPLAY)

namespace advatek {

// ---------------------------------------------------------------------------
// Display model: plain copies of what the screen shows. The app fills it on
// the display task; drawing never touches network or configuration state.
// All members are byte-sized, so the structs have no padding and memcmp is
// a reliable change test.
// ---------------------------------------------------------------------------
struct DisplayHeader {
  bool wifiConfigured;
  bool wifiConnected;
  uint8_t signalBars;  // 0-4
  char ssid[33];
  char deviceIp[16];
  char wifiState[40];
  bool apRunning;
  char apName[40];
  char apIp[16];
  char playback[48];  // what the primary PixLite outputs (scene, Live, ...)
};

struct DisplayInput {
  bool enabled;
  bool active;
  bool hasGpio;
  bool maintained;
  bool holdToRepeat;  // Brighter/Darker: active while touched
  bool selection;     // playback action: one selected at a time
  bool slider;        // Set intensity: shown as a 0-100 % slider
  uint8_t sliderDefault;
  bool normallyClosed;
  uint8_t gpio;
  char name[24];
  char onText[48];
  char offText[48];
};

inline constexpr uint8_t DISPLAY_STATUS_ITEMS = 8;

struct DisplayStatusPage {
  char values[DISPLAY_STATUS_ITEMS][44];
};

struct DisplayModel {
  DisplayHeader header;
  DisplayInput inputs[MAX_INPUTS];
  DisplayStatusPage status;
};

template <typename T>
inline bool sameBytes(const T &a, const T &b) {
  return memcmp(&a, &b, sizeof(T)) == 0;
}

inline uint8_t signalBarsForRssi(int32_t rssiDbm) {
  if (rssiDbm >= -55) return 4;
  if (rssiDbm >= -65) return 3;
  if (rssiDbm >= -75) return 2;
  if (rssiDbm >= -85) return 1;
  return 0;
}

inline const char *actionKindText(ActionKind kind) {
  switch (kind) {
    case ActionKind::None: return "-";
    case ActionKind::PlayScene: return "Play scene";
    case ActionKind::PlayPlaylist: return "Play playlist";
    case ActionKind::StopPlayback: return "Stop / live";
    case ActionKind::BlankOutputs: return "Blank";
    case ActionKind::IntensityBrighter: return "Brighter";
    case ActionKind::IntensityDarker: return "Darker";
    case ActionKind::SetIntensity: return "Set intensity";
    case ActionKind::ReleaseIntensityOverride: return "Release intensity";
    case ActionKind::TestColor: return "Test colour";
    case ActionKind::NextScene: return "Next scene";
    case ActionKind::PreviousScene: return "Previous scene";
    case ActionKind::TestColorFade: return "Test colour fade";
  }
  return "?";
}

inline void describeAction(const ActionConfig &action, char *out, size_t capacity) {
  if ((action.kind == ActionKind::PlayScene || action.kind == ActionKind::PlayPlaylist) &&
      action.mediaName[0]) {
    snprintf(out, capacity, "%s", action.mediaName);
  } else if (action.kind == ActionKind::SetIntensity) {
    snprintf(out, capacity, "Intensity %u%%", action.intensityPercent);
  } else {
    snprintf(out, capacity, "%s", actionKindText(action.kind));
  }
}

// Receives on-screen button presses (implemented by the app).
class DisplayInputSink {
 public:
  virtual void setTouchInput(uint8_t index, bool pressed) = 0;
  virtual void setTouchIntensity(uint8_t index, uint8_t percent) = 0;
  // Short tap on a push button: the app holds the input long enough to pass
  // its debounce time, then releases it.
  virtual void tapTouchInput(uint8_t index) = 0;
};

// ---------------------------------------------------------------------------
// Screen layout (landscape 480 x 320):
//   header row (Wi-Fi) + optional orange AP row
//   content page on the left, static menu with three buttons on the right
// ---------------------------------------------------------------------------
class DisplayUi {
 public:
  enum class Page : uint8_t { Control = 0, Status = 1, Inputs = 2 };

  explicit DisplayUi(const DisplayPins &pins) : lcd_(pins), touch_(pins) {}

  bool begin() {
    const bool expanderOk = lcd_.begin();
    touchReady_ = touch_.begin();
    auto &gfx = lcd_.device();
    screenW_ = gfx.width();
    screenH_ = gfx.height();
    row_.setColorDepth(16);
    row_.setPsram(true);
    ready_ = row_.createSprite(gfx.width(), ROW_HEIGHT) != nullptr;
    content_.setColorDepth(16);
    content_.setPsram(true);
    return expanderOk;
  }

  bool touchReady() const { return touchReady_; }

  // Sends what was drawn to the panel (no-op on directly drawn panels).
  // Called once per display task cycle after all drawing.
  void present() { lcd_.present(); }

  // Full model refresh (twice per second). Redraws only what changed.
  void update(const DisplayModel &model) {
    if (!ready_) return;
    const bool layoutChanged = !drawn_ || model.header.apRunning != model_.header.apRunning;
    const bool headerChanged = !drawn_ || !sameBytes(model.header, model_.header);
    const bool inputsChanged = !drawn_ || !sameBytes(model.inputs, model_.inputs);
    const bool statusChanged = !drawn_ || !sameBytes(model.status, model_.status);
    model_ = model;
    if (layoutChanged) {
      layoutContent();
      drawMenu();
      marqueeStartedAt_ = millis();
    } else if (inputsChanged) {
      layoutItems();
    }
    if (headerChanged) drawHeader();
    if (layoutChanged ||
        (page_ == Page::Status && statusChanged) ||
        (page_ != Page::Status && inputsChanged)) {
      drawPage();
    }
    drawn_ = true;
  }

  // Fast refresh of the input activity flags (every touch poll).
  void updateInputActivity(const bool (&active)[MAX_INPUTS]) {
    if (!drawn_) return;
    bool changed = false;
    for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
      if (model_.inputs[i].active != active[i]) {
        model_.inputs[i].active = active[i];
        changed = true;
      }
    }
    if (changed && page_ == Page::Control) drawPage();
  }

  // Scrolls button names that are wider than their button (Control page).
  void tickMarquee() {
    if (!drawn_ || page_ != Page::Control || !nameStrip_.getBuffer() || gesture_.scrolling) return;
    const uint32_t now = millis();
    if (static_cast<uint32_t>(now - lastMarqueeAt_) < 50) return;
    lastMarqueeAt_ = now;
    nameStrip_.setFont(&lgfx::fonts::DejaVu18);
    for (uint8_t n = 0; n < itemCount_; ++n) {
      const Item &item = items_[n];
      if (item.slider) continue;
      const DisplayInput &input = model_.inputs[item.input];
      const int16_t width = nameStrip_.textWidth(input.name);
      if (width <= nameStrip_.width()) continue;
      const Rect r = onScreen(item.rect);
      const int16_t top = nameTop(r);
      // Only draw names that are completely inside the visible content area.
      if (top < 0 || top + NAME_STRIP_HEIGHT > contentHeight()) continue;
      renderName(input, marqueeOffset(width, now));
      nameStrip_.pushSprite(&lcd_.device(), r.x + NAME_PADDING, contentTop() + top);
      lcd_.markDirty();
    }
  }

  // Polls the touch controller (every 25 ms) and runs the gesture logic.
  void pollTouch(DisplayInputSink &sink) {
    if (!touchReady_ || !drawn_) return;
    TouchPoint point{};
    uint16_t rawX = 0;
    uint16_t rawY = 0;
    const bool touching = touch_.read(point, rawX, rawY);
    const uint32_t now = millis();
    if (touching) lastTouchX_ = point.x;
    if (touching && !touching_) {
      touchDown(point, now);
    } else if (touching && touching_) {
      touchMove(point, now, sink);
    } else if (!touching && touching_) {
      touchUp(now, sink);
    }
    touching_ = touching;
  }

 private:
  static constexpr int16_t ROW_HEIGHT = 36;
  static constexpr int16_t MENU_WIDTH = 110;
  static constexpr int16_t MARGIN = 10;
  static constexpr int16_t GAP = 8;
  static constexpr int16_t ICON_WIDTH = 26;
  static constexpr int16_t ITEM_HEIGHT = 62;
  static constexpr int16_t SCROLL_START_PX = 12;
  static constexpr int16_t SLIDE_START_PX = 8;
  static constexpr uint32_t HOLD_DELAY_MS = 150;
  static constexpr uint32_t SLIDER_SEND_MS = 150;

  // ---------------------------------------------------------------- layout
  int16_t contentTop() const { return model_.header.apRunning ? ROW_HEIGHT * 2 : ROW_HEIGHT; }
  int16_t contentWidth() const { return screenW_ - MENU_WIDTH; }
  int16_t contentHeight() const { return screenH_ - contentTop(); }

  struct Rect {
    int16_t x, y, w, h;
    bool contains(int16_t px, int16_t py) const {
      return px >= x && px < x + w && py >= y && py < y + h;
    }
  };

  // One control element per enabled input. Rect is in "virtual" list
  // coordinates; scrollY_ selects the visible part.
  struct Item {
    uint8_t input;
    bool slider;
    Rect rect;
  };

  int16_t halfWidth() const { return (contentWidth() - GAP * 3) / 2; }

  void layoutContent() {
    content_.deleteSprite();
    content_.createSprite(contentWidth(), contentHeight());
    nameStrip_.deleteSprite();
    nameStrip_.setColorDepth(16);
    nameStrip_.setPsram(true);
    nameStrip_.createSprite(halfWidth() - NAME_PADDING * 2, NAME_STRIP_HEIGHT);
    layoutItems();
  }

  // Buttons fill two columns; a slider always takes a full row.
  void layoutItems() {
    itemCount_ = 0;
    int16_t y = GAP;
    uint8_t column = 0;
    const int16_t half = halfWidth();
    for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
      const DisplayInput &input = model_.inputs[i];
      if (!input.enabled) {
        sliderKnown_[i] = false;
        continue;
      }
      Item &item = items_[itemCount_++];
      item.input = i;
      item.slider = input.slider;
      if (input.slider) {
        if (column) {
          y += ITEM_HEIGHT + GAP;
          column = 0;
        }
        item.rect = {GAP, y, static_cast<int16_t>(contentWidth() - GAP * 2), ITEM_HEIGHT};
        y += ITEM_HEIGHT + GAP;
        if (!sliderKnown_[i]) {
          sliderValue_[i] = input.sliderDefault;
          sliderKnown_[i] = true;
        }
      } else {
        sliderKnown_[i] = false;
        item.rect = {static_cast<int16_t>(GAP + column * (half + GAP)), y, half, ITEM_HEIGHT};
        if (column) {
          y += ITEM_HEIGHT + GAP;
          column = 0;
        } else {
          column = 1;
        }
      }
    }
    if (column) y += ITEM_HEIGHT + GAP;
    listHeight_ = y;
    clampScroll();
  }

  static constexpr int16_t INPUT_ROW_HEIGHT = 40;

  int16_t pageListHeight() const {
    if (page_ == Page::Inputs) {
      uint8_t count = 0;
      for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
        if (model_.inputs[i].enabled) ++count;
      }
      return count * INPUT_ROW_HEIGHT;
    }
    return page_ == Page::Control ? listHeight_ : 0;
  }

  int16_t maxScroll() const {
    const int16_t overflow = pageListHeight() - contentHeight();
    return overflow > 0 ? overflow : 0;
  }

  void drawScrollbar() {
    if (maxScroll() <= 0) return;
    const int16_t viewH = content_.height();
    const int16_t trackH = viewH - GAP * 2;
    const int16_t thumbH = trackH * viewH / pageListHeight();
    const int16_t thumbY = GAP + static_cast<int16_t>(
        static_cast<long>(trackH - thumbH) * scrollY_ / maxScroll());
    content_.fillRect(content_.width() - 3, GAP, 2, trackH, rgb565::PANEL);
    content_.fillRoundRect(content_.width() - 4, thumbY, 4, thumbH, 2, rgb565::GREY);
  }

  void clampScroll() {
    if (scrollY_ > maxScroll()) scrollY_ = maxScroll();
    if (scrollY_ < 0) scrollY_ = 0;
  }

  Rect onScreen(const Rect &r) const {
    return {r.x, static_cast<int16_t>(r.y - scrollY_), r.w, r.h};
  }

  Rect menuButton(uint8_t index) const {
    const int16_t top = contentTop() + GAP;
    const int16_t height = (screenH_ - top - GAP * 3) / 3;
    return {static_cast<int16_t>(contentWidth() + 4),
            static_cast<int16_t>(top + index * (height + GAP)),
            static_cast<int16_t>(MENU_WIDTH - 4 - GAP), height};
  }

  // Enabled inputs in configuration order (Inputs page).
  uint8_t enabledInputs(uint8_t (&indices)[MAX_INPUTS]) const {
    uint8_t count = 0;
    for (uint8_t i = 0; i < MAX_INPUTS; ++i) {
      if (model_.inputs[i].enabled) indices[count++] = i;
    }
    return count;
  }

  int8_t itemAt(int16_t screenX, int16_t screenY) const {
    const int16_t y = screenY - contentTop();
    if (screenX >= contentWidth() || y < 0) return -1;
    for (uint8_t n = 0; n < itemCount_; ++n) {
      if (items_[n].rect.contains(screenX, y + scrollY_)) return static_cast<int8_t>(n);
    }
    return -1;
  }

  // ----------------------------------------------------------------- touch
  // Buttons act on release (a swipe never triggers them), hold buttons after
  // the finger rested HOLD_DELAY_MS, sliders follow horizontal drags, and a
  // vertical drag scrolls the list.
  struct Gesture {
    bool active;
    int16_t startX;
    int16_t startY;
    int16_t startScroll;
    uint32_t startedAt;
    int8_t item;  // index into items_, -1 if none
    bool scrolling;
    bool sliding;
    bool holdActive;
    uint32_t lastSentAt;
    uint8_t lastSent;
  };

  void touchDown(const TouchPoint &p, uint32_t now) {
    gesture_ = Gesture{};
    for (uint8_t i = 0; i < 3; ++i) {
      if (menuButton(i).contains(p.x, p.y)) {
        const Page next = static_cast<Page>(i);
        if (next != page_) {
          page_ = next;
          scrollY_ = 0;
          marqueeStartedAt_ = now;
          drawMenu();
          drawPage();
        }
        return;
      }
    }
    if (page_ == Page::Status) return;
    gesture_.active = true;
    gesture_.startX = p.x;
    gesture_.startY = p.y;
    gesture_.startScroll = scrollY_;
    gesture_.startedAt = now;
    gesture_.item = page_ == Page::Control ? itemAt(p.x, p.y) : -1;
    gesture_.lastSent = 255;
  }

  void touchMove(const TouchPoint &p, uint32_t now, DisplayInputSink &sink) {
    if (!gesture_.active) return;
    const int16_t dx = p.x - gesture_.startX;
    const int16_t dy = p.y - gesture_.startY;
    const Item *item = gesture_.item >= 0 ? &items_[gesture_.item] : nullptr;
    if (!gesture_.scrolling && !gesture_.sliding) {
      if (item && item->slider && abs(dx) >= SLIDE_START_PX && abs(dx) > abs(dy)) {
        gesture_.sliding = true;
      } else if (abs(dy) >= SCROLL_START_PX && maxScroll() > 0) {
        gesture_.scrolling = true;
        if (gesture_.holdActive && item) {
          sink.setTouchInput(item->input, false);
          gesture_.holdActive = false;
        }
      }
    }
    if (gesture_.scrolling) {
      const int16_t before = scrollY_;
      scrollY_ = gesture_.startScroll - dy;
      clampScroll();
      if (scrollY_ != before) drawPage();
      return;
    }
    if (gesture_.sliding && item) {
      slideTo(*item, p.x, now, sink, false);
      return;
    }
    // Push buttons act once the finger rests briefly without scrolling.
    if (item && !item->slider && pushButton(model_.inputs[item->input]) &&
        !gesture_.holdActive &&
        static_cast<uint32_t>(now - gesture_.startedAt) >= HOLD_DELAY_MS) {
      sink.setTouchInput(item->input, true);
      gesture_.holdActive = true;
    }
  }

  // Display behaviour follows the on action: playback actions (scene,
  // playlist, live, blank, test modes) select one at a time, all other
  // buttons are push buttons; Brighter/Darker repeat while held.
  static bool pushButton(const DisplayInput &input) {
    return !input.selection;
  }

  void touchUp(uint32_t now, DisplayInputSink &sink) {
    if (!gesture_.active) return;
    const Item *item = gesture_.item >= 0 ? &items_[gesture_.item] : nullptr;
    if (gesture_.holdActive && item) {
      sink.setTouchInput(item->input, false);
    } else if (item && gesture_.sliding) {
      slideTo(*item, lastTouchX_, now, sink, true);  // final value
    } else if (item && !gesture_.scrolling) {
      if (item->slider) {
        slideTo(*item, gesture_.startX, now, sink, true);  // tap jumps to value
      } else if (pushButton(model_.inputs[item->input])) {
        sink.tapTouchInput(item->input);  // short press
      } else {
        sink.setTouchInput(item->input, true);  // select / deselect
      }
    }
    gesture_ = Gesture{};
  }

  void sliderTrack(const Rect &r, int16_t &x0, int16_t &x1) const {
    x0 = r.x + 22;
    x1 = r.x + r.w - 22;
  }

  void slideTo(const Item &item, int16_t x, uint32_t now, DisplayInputSink &sink, bool final) {
    int16_t x0, x1;
    sliderTrack(item.rect, x0, x1);
    long value = (static_cast<long>(x - x0) * 100L + (x1 - x0) / 2) / (x1 - x0);
    if (value < 0) value = 0;
    if (value > 100) value = 100;
    const uint8_t percent = static_cast<uint8_t>(value);
    if (percent != sliderValue_[item.input]) {
      sliderValue_[item.input] = percent;
      drawPage();
    }
    // Send at most every SLIDER_SEND_MS while dragging, always on release.
    if (percent != gesture_.lastSent &&
        (final || static_cast<uint32_t>(now - gesture_.lastSentAt) >= SLIDER_SEND_MS)) {
      sink.setTouchIntensity(item.input, percent);
      gesture_.lastSent = percent;
      gesture_.lastSentAt = now;
    }
  }

  // ---------------------------------------------------------------- header
  static void fitText(lgfx::LovyanGFX &gfx, const char *text, char *out, size_t capacity, int16_t maxWidth) {
    snprintf(out, capacity, "%s", text ? text : "");
    if (gfx.textWidth(out) <= maxWidth) return;
    size_t length = strlen(out);
    while (length > 0) {
      out[--length] = '\0';
      char candidate[96];
      snprintf(candidate, sizeof(candidate), "%s...", out);
      if (gfx.textWidth(candidate) <= maxWidth) {
        snprintf(out, capacity, "%s", candidate);
        return;
      }
    }
  }

  void drawSignalIcon(int16_t x, uint8_t bars, bool connected) {
    static constexpr int16_t BAR_W = 4;
    static constexpr int16_t BAR_GAP = 2;
    const int16_t bottom = ROW_HEIGHT - 8;
    for (uint8_t i = 0; i < 4; ++i) {
      const int16_t barHeight = 5 + i * 5;
      const uint16_t color = connected && i < bars ? rgb565::WHITE : rgb565::DARK_GREY;
      row_.fillRoundRect(x + i * (BAR_W + BAR_GAP), bottom - barHeight, BAR_W, barHeight, 1, color);
    }
    if (!connected) row_.fillCircle(x + 22, 10, 4, rgb565::RED);
  }

  void drawHeader() {
    const DisplayHeader &h = model_.header;
    const int16_t width = row_.width();
    const int16_t middle = ROW_HEIGHT / 2;

    row_.fillScreen(rgb565::PANEL);
    drawSignalIcon(MARGIN, h.signalBars, h.wifiConnected);
    row_.setFont(&lgfx::fonts::DejaVu18);
    const char *right = h.wifiConnected ? h.deviceIp : h.wifiState;
    row_.setTextColor(h.wifiConnected ? rgb565::GREY : rgb565::ORANGE, rgb565::PANEL);
    row_.setTextDatum(lgfx::middle_right);
    row_.drawString(right, width - MARGIN, middle);
    const int16_t leftX = MARGIN + ICON_WIDTH + 10;
    const int16_t rightStart = width - MARGIN - row_.textWidth(right);
    // With a playback name in the middle the SSID gets a fixed share.
    const int16_t leftLimit = h.playback[0] ? 120 : rightStart - 16 - leftX;
    char left[48];
    fitText(row_, h.wifiConfigured ? h.ssid : "Wi-Fi not configured", left, sizeof(left),
            leftLimit);
    row_.setTextColor(h.wifiConnected ? rgb565::WHITE : rgb565::GREY, rgb565::PANEL);
    row_.setTextDatum(lgfx::middle_left);
    row_.drawString(left, leftX, middle);
    if (h.playback[0]) {
      // Current scene / mode, centred in the space between SSID and IP.
      const int16_t gapStart = leftX + row_.textWidth(left) + 14;
      const int16_t gapEnd = rightStart - 14;
      char playback[64];
      fitText(row_, h.playback, playback, sizeof(playback), gapEnd - gapStart);
      row_.setTextColor(rgb565::ORANGE, rgb565::PANEL);
      row_.setTextDatum(lgfx::middle_center);
      row_.drawString(playback, (gapStart + gapEnd) / 2, middle);
    }
    row_.pushSprite(&lcd_.device(), 0, 0);
    lcd_.markDirty();

    if (!h.apRunning) return;
    row_.fillScreen(rgb565::ORANGE);
    row_.setTextColor(rgb565::WHITE, rgb565::ORANGE);
    row_.setTextDatum(lgfx::middle_right);
    row_.drawString(h.apIp, width - MARGIN, middle);
    char label[48];
    snprintf(label, sizeof(label), "AP  %s", h.apName);
    row_.setTextDatum(lgfx::middle_left);
    row_.drawString(label, MARGIN, middle);
    row_.pushSprite(&lcd_.device(), 0, ROW_HEIGHT);
    lcd_.markDirty();
  }

  // ------------------------------------------------------------------ menu
  void drawMenu() {
    auto &gfx = lcd_.device();
    lcd_.markDirty();
    const int16_t top = contentTop();
    gfx.fillRect(contentWidth(), top, MENU_WIDTH, gfx.height() - top, rgb565::BLACK);
    static const char *const LABELS[3] = {"Control", "Status", "Inputs"};
    gfx.setFont(&lgfx::fonts::DejaVu18);
    gfx.setTextDatum(lgfx::middle_center);
    for (uint8_t i = 0; i < 3; ++i) {
      const Rect r = menuButton(i);
      const bool selected = static_cast<uint8_t>(page_) == i;
      const uint16_t fill = selected ? rgb565::ORANGE : rgb565::PANEL;
      gfx.fillRoundRect(r.x, r.y, r.w, r.h, 8, fill);
      if (!selected) gfx.drawRoundRect(r.x, r.y, r.w, r.h, 8, rgb565::DARK_GREY);
      gfx.setTextColor(selected ? rgb565::WHITE : rgb565::GREY, fill);
      gfx.drawString(LABELS[i], r.x + r.w / 2, r.y + r.h / 2);
    }
  }

  // ----------------------------------------------------------------- pages
  void drawPage() {
    if (!content_.getBuffer()) return;
    content_.fillScreen(rgb565::BLACK);
    switch (page_) {
      case Page::Control: drawControlPage(); break;
      case Page::Status: drawStatusPage(); break;
      case Page::Inputs: drawInputsPage(); break;
    }
    content_.pushSprite(&lcd_.device(), 0, contentTop());
    lcd_.markDirty();
  }

  void drawEmptyHint(const char *line1, const char *line2) {
    content_.setTextDatum(lgfx::middle_center);
    content_.setFont(&lgfx::fonts::DejaVu18);
    content_.setTextColor(rgb565::GREY, rgb565::BLACK);
    content_.drawString(line1, content_.width() / 2, content_.height() / 2 - 14);
    content_.setFont(&lgfx::fonts::DejaVu12);
    content_.setTextColor(rgb565::DARK_GREY, rgb565::BLACK);
    content_.drawString(line2, content_.width() / 2, content_.height() / 2 + 14);
  }

  // ------------------------------------------------------- control page
  static constexpr int16_t NAME_STRIP_HEIGHT = 24;
  static constexpr int16_t NAME_PADDING = 10;
  static constexpr uint32_t MARQUEE_PAUSE_MS = 1500;
  static constexpr uint32_t MARQUEE_MS_PER_PIXEL = 25;  // 40 px/s
  static constexpr int16_t MARQUEE_GAP = 40;

  int16_t nameTop(const Rect &r) const { return r.y + r.h / 2 - 10 - NAME_STRIP_HEIGHT / 2; }

  uint16_t buttonFill(const DisplayInput &input) const {
    return input.active ? rgb565::ORANGE : rgb565::PANEL;
  }

  // Horizontal offset of a scrolling name: pause, then scroll one full cycle.
  int16_t marqueeOffset(int16_t textWidth, uint32_t now) const {
    if (textWidth <= nameStrip_.width()) return 0;
    const uint32_t distance = static_cast<uint32_t>(textWidth + MARQUEE_GAP);
    const uint32_t cycle = MARQUEE_PAUSE_MS + distance * MARQUEE_MS_PER_PIXEL;
    const uint32_t t = static_cast<uint32_t>(now - marqueeStartedAt_) % cycle;
    if (t < MARQUEE_PAUSE_MS) return 0;
    return static_cast<int16_t>((t - MARQUEE_PAUSE_MS) / MARQUEE_MS_PER_PIXEL);
  }

  // Renders a button name into the strip sprite at the given scroll offset.
  void renderName(const DisplayInput &input, int16_t offset) {
    const uint16_t fill = buttonFill(input);
    nameStrip_.fillScreen(fill);
    nameStrip_.setFont(&lgfx::fonts::DejaVu18);
    nameStrip_.setTextColor(rgb565::WHITE, fill);
    const int16_t width = nameStrip_.textWidth(input.name);
    const int16_t middle = NAME_STRIP_HEIGHT / 2;
    if (width <= nameStrip_.width()) {
      nameStrip_.setTextDatum(lgfx::middle_center);
      nameStrip_.drawString(input.name, nameStrip_.width() / 2, middle);
      return;
    }
    nameStrip_.setTextDatum(lgfx::middle_left);
    nameStrip_.drawString(input.name, -offset, middle);
    nameStrip_.drawString(input.name, -offset + width + MARQUEE_GAP, middle);
  }

  void drawButton(const DisplayInput &input, const Rect &r) {
    const uint16_t fill = buttonFill(input);
    content_.fillRoundRect(r.x, r.y, r.w, r.h, 10, fill);
    content_.drawRoundRect(r.x, r.y, r.w, r.h, 10,
                           input.active ? rgb565::ORANGE : rgb565::DARK_GREY);
    nameStrip_.setFont(&lgfx::fonts::DejaVu18);
    renderName(input, marqueeOffset(nameStrip_.textWidth(input.name), millis()));
    nameStrip_.pushSprite(&content_, r.x + NAME_PADDING, nameTop(r));
    char subtitle[64];
    if (input.holdToRepeat) snprintf(subtitle, sizeof(subtitle), "Hold: %s", input.onText);
    else if (input.selection) snprintf(subtitle, sizeof(subtitle), "Select: %s", input.onText);
    else snprintf(subtitle, sizeof(subtitle), "%s", input.onText);
    char fitted[64];
    content_.setFont(&lgfx::fonts::DejaVu12);
    fitText(content_, subtitle, fitted, sizeof(fitted), r.w - NAME_PADDING * 2);
    content_.setTextDatum(lgfx::middle_center);
    content_.setTextColor(input.active ? rgb565::WHITE : rgb565::GREY, fill);
    content_.drawString(fitted, r.x + r.w / 2, r.y + r.h / 2 + 14);
  }

  void drawSlider(uint8_t index, const Rect &r) {
    const DisplayInput &input = model_.inputs[index];
    const uint8_t value = sliderValue_[index];
    content_.fillRoundRect(r.x, r.y, r.w, r.h, 10, rgb565::PANEL);
    content_.drawRoundRect(r.x, r.y, r.w, r.h, 10, rgb565::DARK_GREY);
    content_.setFont(&lgfx::fonts::DejaVu18);
    content_.setTextColor(rgb565::WHITE, rgb565::PANEL);
    char label[40];
    char percent[8];
    snprintf(percent, sizeof(percent), "%u %%", value);
    fitText(content_, input.name, label, sizeof(label), r.w - 120);
    content_.setTextDatum(lgfx::top_left);
    content_.drawString(label, r.x + 14, r.y + 7);
    content_.setTextDatum(lgfx::top_right);
    content_.setTextColor(rgb565::ORANGE, rgb565::PANEL);
    content_.drawString(percent, r.x + r.w - 14, r.y + 7);
    int16_t x0, x1;
    sliderTrack(r, x0, x1);
    const int16_t trackY = r.y + r.h - 18;
    const int16_t knobX = x0 + static_cast<int16_t>((static_cast<long>(x1 - x0) * value) / 100);
    content_.fillRoundRect(x0, trackY - 3, x1 - x0, 6, 3, rgb565::DARK_GREY);
    content_.fillRoundRect(x0, trackY - 3, knobX - x0 + 1, 6, 3, rgb565::ORANGE);
    content_.fillCircle(knobX, trackY, 10, rgb565::WHITE);
    content_.drawCircle(knobX, trackY, 10, rgb565::ORANGE);
  }

  void drawControlPage() {
    if (!itemCount_) {
      drawEmptyHint("No inputs configured", "Add inputs in the web interface");
      return;
    }
    const int16_t viewH = content_.height();
    for (uint8_t n = 0; n < itemCount_; ++n) {
      const Item &item = items_[n];
      const Rect r = onScreen(item.rect);
      if (r.y + r.h <= 0 || r.y >= viewH) continue;
      if (item.slider) drawSlider(item.input, r);
      else drawButton(model_.inputs[item.input], r);
    }
    drawScrollbar();
  }

  void drawStatusPage() {
    static const char *const LABELS[DISPLAY_STATUS_ITEMS] = {
        "Device IP", "Local address", "PixLite Mk3", "Inputs",
        "Wi-Fi", "Memory", "Firmware", "Uptime"};
    const int16_t rowH = content_.height() / DISPLAY_STATUS_ITEMS;
    for (uint8_t i = 0; i < DISPLAY_STATUS_ITEMS; ++i) {
      const int16_t y = i * rowH;
      const int16_t middle = y + rowH / 2;
      if (i) content_.drawFastHLine(MARGIN, y, content_.width() - MARGIN * 2, rgb565::PANEL);
      content_.fillRect(MARGIN, y + 6, 3, rowH - 12, rgb565::ORANGE);
      content_.setFont(&lgfx::fonts::DejaVu12);
      content_.setTextDatum(lgfx::middle_left);
      content_.setTextColor(rgb565::GREY, rgb565::BLACK);
      content_.drawString(LABELS[i], MARGIN + 10, middle);
      content_.setFont(&lgfx::fonts::DejaVu18);
      char value[64];
      fitText(content_, model_.status.values[i], value, sizeof(value), content_.width() - 140);
      content_.setTextDatum(lgfx::middle_right);
      content_.setTextColor(rgb565::WHITE, rgb565::BLACK);
      content_.drawString(value, content_.width() - MARGIN, middle);
    }
  }

  void drawInputsPage() {
    uint8_t indices[MAX_INPUTS];
    const uint8_t count = enabledInputs(indices);
    if (!count) {
      drawEmptyHint("No inputs configured", "Add inputs in the web interface");
      return;
    }
    const int16_t rowH = INPUT_ROW_HEIGHT;
    for (uint8_t row = 0; row < count; ++row) {
      const DisplayInput &input = model_.inputs[indices[row]];
      const int16_t y = row * rowH - scrollY_;
      if (y + rowH <= 0 || y >= content_.height()) continue;
      if (row) content_.drawFastHLine(MARGIN, y, content_.width() - MARGIN * 2, rgb565::PANEL);
      // Activity dot, as on the web page.
      content_.fillCircle(MARGIN + 5, y + rowH / 2, 5,
                          input.active ? rgb565::ORANGE : rgb565::DARK_GREY);
      char source[40];
      if (input.hasGpio) {
        snprintf(source, sizeof(source), "GPIO %u  %s", input.gpio,
                 input.normallyClosed ? "NC" : "NO");
      } else {
        snprintf(source, sizeof(source), "Touch only");
      }
      content_.setFont(&lgfx::fonts::DejaVu12);
      content_.setTextDatum(lgfx::top_right);
      content_.setTextColor(rgb565::GREY, rgb565::BLACK);
      content_.drawString(source, content_.width() - MARGIN, y + 3);
      const int16_t nameX = MARGIN + 18;
      char name[32];
      content_.setFont(&lgfx::fonts::DejaVu12);
      const int16_t sourceWidth = content_.textWidth(source);
      fitText(content_, input.name, name, sizeof(name),
              content_.width() - MARGIN - sourceWidth - 12 - nameX);
      content_.setTextDatum(lgfx::top_left);
      content_.setTextColor(rgb565::WHITE, rgb565::BLACK);
      content_.drawString(name, nameX, y + 3);
      char actions[112];
      // Display behaviour (by action): Select = one at a time, Button = push,
      // Hold = Brighter/Darker, Slider = Set intensity.
      const char *kind = input.slider         ? "Slider"
                         : input.holdToRepeat ? "Hold"
                         : input.selection    ? "Select"
                                              : "Button";
      snprintf(actions, sizeof(actions), "%s  On: %s  Off: %s",
               kind, input.onText, input.offText);
      char fitted[112];
      fitText(content_, actions, fitted, sizeof(fitted), content_.width() - MARGIN - nameX);
      content_.setTextColor(rgb565::GREY, rgb565::BLACK);
      content_.drawString(fitted, nameX, y + rowH / 2 + 1);
    }
    drawScrollbar();
  }

  DisplayPanel lcd_;
  DisplayTouch touch_;
  LGFX_Sprite row_{};
  LGFX_Sprite content_{};
  LGFX_Sprite nameStrip_{};
  uint32_t marqueeStartedAt_ = 0;
  uint32_t lastMarqueeAt_ = 0;
  DisplayModel model_{};
  Page page_ = Page::Control;
  bool ready_ = false;
  bool drawn_ = false;
  bool touchReady_ = false;
  bool touching_ = false;
  Item items_[MAX_INPUTS]{};
  uint8_t itemCount_ = 0;
  int16_t listHeight_ = 0;
  int16_t scrollY_ = 0;
  Gesture gesture_{};
  int16_t lastTouchX_ = 0;
  uint8_t sliderValue_[MAX_INPUTS]{};
  bool sliderKnown_[MAX_INPUTS]{};
  int16_t screenW_ = 480;
  int16_t screenH_ = 320;
};

}  // namespace advatek

#endif  // ADVATEK_HAS_DISPLAY
