#include "PairPhoneActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <cstdio>
#include <string>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "maclink/MacLink.h"
#include "util/QrUtils.h"

namespace {
struct Box {
  int x, y, w, h;
  bool holds(const int px, const int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

constexpr int MARGIN = 40, BUTTON_HEIGHT = 96, BUTTON_GAP = 32;

int contentTop() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return metrics.topPadding + metrics.headerHeight + 24;
}

Box allowBox(const GfxRenderer& renderer) {
  return {MARGIN, contentTop() + 210, renderer.getScreenWidth() - 2 * MARGIN, BUTTON_HEIGHT};
}

Box denyBox(const GfxRenderer& renderer) {
  Box box = allowBox(renderer);
  box.y += BUTTON_HEIGHT + BUTTON_GAP;
  return box;
}

void drawChoice(GfxRenderer& renderer, const Box& box, const char* label, const bool filled) {
  if (filled) renderer.fillRect(box.x, box.y, box.w, box.h, true);
  else renderer.drawRect(box.x, box.y, box.w, box.h, 3, true);
  const int textY = box.y + (box.h - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
  renderer.drawCenteredText(UI_12_FONT_ID, textY, label, !filled, EpdFontFamily::BOLD);
}
}  // namespace

void PairPhoneActivity::onEnter() {
  Activity::onEnter();
  maclink::beginPairing();
  seenSerial = 0;
  seenStage = -1;
  drawnOffer = 0;
  requestUpdate();
}

void PairPhoneActivity::onExit() {
  maclink::endPairing();
  Activity::onExit();
}

void PairPhoneActivity::loop() {
  const maclink::PairView view = maclink::pairView();
  if (view.serial != seenSerial || static_cast<int>(view.stage) != seenStage) {
    seenSerial = view.serial;
    seenStage = view.stage;
    requestUpdate();
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  int x = 0, y = 0;
  const bool tapped = mappedInput.wasScreenTapped(x, y);
  if (view.stage == 3) {
    // The X4 Pro has no confirm button, so Allow and No are on the screen. Its page buttons are Up and Down.
    using Button = MappedInputManager::Button;
    if ((tapped && denyBox(renderer).holds(x, y)) || mappedInput.wasPressed(Button::Left) ||
        mappedInput.wasPressed(Button::Right) || mappedInput.wasPressed(Button::Up) ||
        mappedInput.wasPressed(Button::Down)) {
      maclink::denyPairing();
      return;
    }
    // Allow counts only once this offer's own number is on the screen, never from a tap made before it.
    if (drawnOffer == view.serial &&
        ((tapped && allowBox(renderer).holds(x, y)) || mappedInput.wasPressed(Button::Confirm))) {
      maclink::allowPairing();
    }
    return;
  }
  if (tapped) finish();
}

void PairPhoneActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const maclink::PairView view = maclink::pairView();

  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, "Pair iPhone");

  const int top = contentTop();
  if (view.stage == 1) {
    renderer.drawCenteredText(UI_12_FONT_ID, top + 80, "Waiting for Wi-Fi", true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, top + 120, "Join Wi-Fi first, then come back here.");
  } else if (view.stage == 3) {
    renderer.drawCenteredText(UI_12_FONT_ID, top + 20, "An iPhone wants to pair", true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, top + 60, "Allow only if the iPhone shows this number:");
    renderer.drawCenteredText(NOTOSANS_18_FONT_ID, top + 130, view.code, true, EpdFontFamily::BOLD);
    drawChoice(renderer, allowBox(renderer), "Allow", true);
    drawChoice(renderer, denyBox(renderer), "No", false);
  } else if (view.stage == 4) {
    renderer.drawCenteredText(UI_12_FONT_ID, top + 80, "iPhone paired", true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, top + 120, "The iPhone app can talk to this reader now.");
  } else if (view.stage == 5) {
    renderer.drawCenteredText(UI_12_FONT_ID, top + 80, "Pairing did not finish", true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, top + 120, "Try again from the iPhone.");
  } else {
    renderer.drawCenteredText(UI_12_FONT_ID, top, "On the iPhone, open Xteink and tap Pair", true,
                              EpdFontFamily::BOLD);
    const std::string address = view.address[0] ? view.address : "Waiting for Wi-Fi";
    renderer.drawCenteredText(NOTOSANS_18_FONT_ID, top + 44, address.c_str(), true, EpdFontFamily::BOLD);
    if (view.address[0]) {
      const std::string payload = std::string("xteink://pair?host=") + view.address + "&port=8137";
      QrUtils::drawQrCode(renderer, Rect{(pageWidth - 260) / 2, top + 90, 260, 260}, payload);
    }
    renderer.drawCenteredText(UI_10_FONT_ID, top + 370, "Or type this address in the app.");
    renderer.drawCenteredText(UI_10_FONT_ID, top + 398, "The link key is not shown here.");
  }

  const bool offered = view.stage == 3;
  const auto labels = mappedInput.mapLabels("Back", offered ? "Allow" : "", offered ? "No" : "", offered ? "No" : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
  drawnOffer = offered ? view.serial : 0;
}
