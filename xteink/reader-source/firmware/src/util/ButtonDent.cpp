#include "ButtonDent.h"

#include <Arduino.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <Logging.h>

#include <cmath>
#include <cstring>

#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"

namespace buttondent {
namespace {

// In the panel's own rows and columns: its rows run along the short side of the reader, its columns down the long one.
constexpr int DEEP = 20, ROWS = 24, REACH = 100, FLAT = 24, CENTRE = 237, WIDE = 800, HIGH_ROWS = 480;
constexpr unsigned long AT_LEAST = 160;     // a short click has to be seen too
constexpr unsigned long NEXT_PAGE = 1500;   // the next page of a manga wipes the dent; if none came, the page is drawn again

enum class State : unsigned char { None, In, Waiting };
State state = State::None;
bool left = false, overPicture = false;
unsigned long since = 0, heldUntil = 0;
uint32_t drawsBefore = 0;
uint8_t strip[ROWS * WIDE / 8];

int depthAt(const int away) {  // how far it goes in, so many dots from the middle of the button
  static uint8_t depth[REACH + 1];
  if (depth[0] == 0)
    for (int d = 0; d <= REACH; ++d)
      depth[d] = d <= FLAT ? DEEP
                           : static_cast<uint8_t>(std::lround(DEEP * (0.5 - 0.5 * std::cos(M_PI * (REACH - d) / (REACH - FLAT)))));
  return away > REACH ? 0 : depth[away];
}

bool noDentHere() {
  const char* const name = activityManager.currentScreenName();
  return strcmp(name, "Transfer") == 0 || strcmp(name, "FindMy") == 0 || strcmp(name, "UsbDrive") == 0;  // these move or own the panel
}
bool picturePage() { return strcmp(activityManager.currentScreenName(), "MangaReader") == 0; }  // greys: the buffer is not what is seen

// The dots to push: in the shape, and, where the picture is known, only those of the other colour. in: towards the dent's
// colour, which is black, or white in the dark mode.
bool push(const bool in) {
  const bool dark = display.isInverted();
  const uint8_t* const seen = display.getFrameBuffer();
  const int top = left ? HIGH_ROWS - ROWS : 0;
  memset(strip, 0, sizeof(strip));
  bool any = false;
  for (int x = CENTRE - REACH; x <= CENTRE + REACH; ++x) {
    const int deep = depthAt(std::abs(x - CENTRE));
    for (int r = 0; r < deep; ++r) {
      const int row = left ? ROWS - 1 - r : r;
      // Of the buffer, 1 is paper; in the dark mode paper is black. A dot that has the dent's colour anyway stays alone.
      const bool paper = (seen[(top + row) * (WIDE / 8) + (x >> 3)] >> (7 - (x & 7))) & 1;
      if (!overPicture && !paper) continue;
      strip[row * (WIDE / 8) + (x >> 3)] |= 0x80 >> (x & 7);
      any = true;
    }
  }
  return any && display.pushEdge(strip, static_cast<uint16_t>(top), ROWS, in == dark, overPicture ? 9 : 13);
}

}  // namespace

void press(const bool leftOne) {
  if (state != State::None) return;
  left = leftOne;
  heldUntil = millis() + 400;
}

void tick(GfxRenderer&) {
  const bool one = gpio.isPressed(HalGPIO::BTN_UP), other = gpio.isPressed(HalGPIO::BTN_DOWN);
  const bool trying = heldUntil != 0 && static_cast<long>(heldUntil - millis()) > 0;
  if (state == State::None) {
    const bool pressed = gpio.wasPressed(HalGPIO::BTN_UP) || gpio.wasPressed(HalGPIO::BTN_DOWN);
    if (!pressed && !trying) return;
    if (gpio.isPressed(HalGPIO::BTN_POWER) || noDentHere()) return;
    RenderLock lock(RenderLock::Mode::Try);
    if (!lock.ownsLock() || display.refreshBusy()) return;  // a page is being drawn: that comes first
    if (pressed) left = gpio.wasPressed(HalGPIO::BTN_UP);
    overPicture = picturePage();
    const unsigned long from = millis();
    drawsBefore = display.drawCount();
    if (!push(true)) {
      heldUntil = 0;
      return;
    }
    since = millis();
    state = State::In;
    LOG_INF("DENT", "in, on its way after %lu ms", since - from);
    return;
  }
  if (trying || (left ? one : other) || millis() - since < AT_LEAST) return;
  heldUntil = 0;
  if (noDentHere()) {
    state = State::None;
    return;
  }
  if (overPicture) {
    if (display.drawCount() != drawsBefore) {
      state = State::None;
      LOG_INF("DENT", "gone with the page");
    } else if (millis() - since > NEXT_PAGE) {
      state = State::None;
      activityManager.requestUpdate();
      LOG_INF("DENT", "no next page: drawn again");
    }
    return;
  }
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock() || display.refreshBusy()) return;
  overPicture = picturePage();  // a manga may have been opened meanwhile: its page wiped everything
  if (!overPicture) push(false);
  state = State::None;
  LOG_INF("DENT", "out after %lu ms", millis() - since);
}

}  // namespace buttondent