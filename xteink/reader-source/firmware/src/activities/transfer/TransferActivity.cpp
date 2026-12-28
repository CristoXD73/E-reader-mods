#include "TransferActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include <algorithm>

#include "MappedInputManager.h"
#include "ScanArt.h"
#include "fontIds.h"
#include "maclink/MacLink.h"

using maclink::Arrival;
using Stage = maclink::Arrival::Stage;

namespace {
constexpr int WORDS_W = 440, WORDS_H = 230;

struct Words {
  const char* title;
  const char* line;
};

Words wordsFor(const Arrival& now) {
  if (now.update) {
    switch (now.stage) {
      case Stage::Installing:
        return {"Updating", "Installing. Please leave it on."};
      case Stage::Restarting:
        return {"Updated", "Starting again..."};
      case Stage::Failed:
        return {"Update failed", "Nothing was changed."};
      default:
        return {"Updating", "Touch is off until it is done."};
    }
  }
  switch (now.stage) {
    case Stage::Done:
      return {"Here it is", ""};
    case Stage::Failed:
      return {"It did not arrive", "Please send it again."};
    default:
      return {"Receiving", "Tap to go on reading meanwhile."};
  }
}

bool moves(const Stage stage) { return stage == Stage::Receiving || stage == Stage::Ready || stage == Stage::Installing; }
}  // namespace

bool TransferActivity::upright() const { return renderer.getScreenHeight() > renderer.getScreenWidth(); }

void TransferActivity::onEnter() {
  Activity::onEnter();
  startedAt = millis();
  requestUpdate();
}

void TransferActivity::onExit() {
  Activity::onExit();
  renderer.promoteNextRefresh(HalDisplay::HALF_REFRESH);  // no shadow of the black under the next page
  maclink::arrivalClosed();
}

bool TransferActivity::handleHomeGesture() {
  if (maclink::arrival().update) return true;  // it restarts by itself in a moment
  maclink::hideArrival();
  return false;
}

void TransferActivity::loop() {
  const Arrival now = maclink::arrival();
  if (now.over) {
    finish();
    return;
  }
  int x = 0, y = 0;
  if (!now.update && (mappedInput.wasScreenTapped(x, y) || mappedInput.wasReleased(MappedInputManager::Button::Back))) {
    maclink::hideArrival();
    finish();
    return;
  }
  // The next picture as soon as the last one stands.
  if (drawn && (moves(now.stage) || static_cast<int>(now.stage) != drawnStage)) {
    drawn = false;
    requestUpdate(true);
  }
}

void TransferActivity::picture(const int number) const {
  const int left = scanX(), top = scanY();
  renderer.fillRect(left, top, SCAN_W, SCAN_H, true);
  const uint8_t* at = SCAN + SCAN_AT[number];
  for (int y = 0; y < SCAN_H; ++y) {
    const int first = *at++, count = *at++;
    for (int i = 0; i < count; ++i) {
      const uint8_t dots = *at++;
      for (int bit = 0; dots != 0 && bit < 8; ++bit)
        if (dots & (0x80 >> bit)) renderer.drawPixel(left + (first + i) * 8 + bit, top + y, false);
    }
  }
}

void TransferActivity::words(const char* title, const char* line, const char* name, const int percent) const {
  const int middle = upright() ? renderer.getScreenWidth() / 2 : (scanX() + SCAN_W + renderer.getScreenWidth()) / 2;
  const int width = std::min(WORDS_W, 2 * (renderer.getScreenWidth() - middle) - 24);
  const int top = upright() ? scanY() + SCAN_H + 34 : (renderer.getScreenHeight() - WORDS_H) / 2;
  renderer.fillRect(middle - width / 2, top, width, WORDS_H, true);
  const auto centred = [&](const int font, const int y, const char* text, const EpdFontFamily::Style style) {
    const std::string fitted = renderer.truncatedText(font, text, width, style);
    renderer.drawText(font, middle - renderer.getTextWidth(font, fitted.c_str(), style) / 2, y, fitted.c_str(), false, style);
  };
  centred(NOTOSANS_18_FONT_ID, top, title, EpdFontFamily::BOLD);
  if (name[0]) centred(UI_12_FONT_ID, top + 50, name, EpdFontFamily::REGULAR);
  if (percent >= 0) {
    char text[8];
    snprintf(text, sizeof(text), "%d %%", percent);
    centred(UI_12_FONT_ID, top + 136, text, EpdFontFamily::BOLD);
  }
  centred(UI_12_FONT_ID, top + 182, line, EpdFontFamily::REGULAR);
}

void TransferActivity::render(RenderLock&& lock) {
  const Arrival now = maclink::arrival();
  const unsigned long from = millis();
  const bool first = drawnStage < 0, moving = moves(now.stage);
  const bool changed = static_cast<int>(now.stage) != drawnStage || now.percent >= drawnPercent + 5 || now.percent < drawnPercent;
  if (first) renderer.clearScreen(0x00);
  if (first || changed) {
    const Words say = wordsFor(now);
    words(say.title, say.line, now.update ? "" : now.name, now.stage == Stage::Failed ? -1 : now.percent);
    drawnStage = static_cast<int>(now.stage);
    drawnPercent = now.percent;
  }
  // The first picture is one from the middle: a head, not an ear.
  if (first)
    picture(SCAN_PICTURES / 2);
  else if (moving)
    picture((from - startedAt + lastPicture / 2 + SCAN_MS / 2) % SCAN_MS * SCAN_PICTURES / SCAN_MS);
  if (first) {
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  } else if (!moving) {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  } else {
    display.setAnimation(HalDisplay::Animation::Draw);
    changed ? renderer.displayBuffer(HalDisplay::FAST_REFRESH) : renderer.displayWindow(scanX(), scanY(), SCAN_W, SCAN_H);
    display.setAnimation(HalDisplay::Animation::Off);
  }
  lastPicture = millis() - from;
  drawn = true;
  if (now.stage != Stage::Installing) return;
  // The main loop is busy writing the program, so the pictures call each other. Nothing can take this screen away meanwhile.
  lock.unlock();
  vTaskDelay(1);
  activityManager.requestUpdate(true);
}