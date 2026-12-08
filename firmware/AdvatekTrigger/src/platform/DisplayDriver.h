#pragma once

#include "Axs15231bDisplay.h"
#include "Axs15231bTouch.h"
#include "Ft6336Touch.h"
#include "St7796Display.h"

namespace advatek {

// Display and touch driver of the active board. Every driver offers the same
// small interface: begin(), device() (a LovyanGFX drawing target), markDirty()
// and present() for the display; begin(), read() and the two log messages for the touch.
#if defined(ADVATEK_DISPLAY_ST7796)
using DisplayPins = St7796DisplayPins;
using DisplayPanel = St7796Display;
using DisplayTouch = Ft6336Touch;
inline const DisplayPins &activeDisplayPins() { return WAVESHARE_TOUCH_LCD_35_DISPLAY; }
#elif defined(ADVATEK_DISPLAY_AXS15231B)
using DisplayPins = Axs15231bDisplayPins;
using DisplayPanel = Axs15231bDisplay;
using DisplayTouch = Axs15231bTouch;
inline const DisplayPins &activeDisplayPins() { return WAVESHARE_TOUCH_LCD_35B_DISPLAY; }
#endif

}  // namespace advatek
