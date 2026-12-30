#include "LibraryBookActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "manga/MangaWorker.h"

using namespace manga;

void LibraryBookActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock;
    if (!worker::readCoverFile(coverFile, cover)) cover = Picture();
  }
  requestUpdate();
}

void LibraryBookActivity::loop() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  int x = 0, y = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      (mappedInput.wasScreenTapped(x, y) && x < renderer.getScreenWidth() / 2 && y < metrics.topPadding + metrics.headerHeight))
    finish();
}

void LibraryBookActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth(), side = metrics.contentSidePadding;
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, width, metrics.headerHeight}, "Library card", nullptr);
  const int top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;

  int left = side, y = top;
  const auto say = [&](const std::string& text, const int font, const int lines, const EpdFontFamily::Style style, const int after) {
    if (text.empty()) return;
    for (const auto& line : renderer.wrappedText(font, text.c_str(), width - side - left, lines, style)) {
      renderer.drawText(font, left, y, line.c_str(), true, style);
      y += renderer.getLineHeight(font);
    }
    y += after;
  };
  if (cover) {
    const bool dark = SETTINGS.screenInverted != 0;  // the panel turns everything over: a cover stays as it is
    for (int row = 0; row < cover.height; ++row)
      for (int column = 0; column < cover.width; ++column)
        if ((cover.at(column, row) < 2) != dark) renderer.drawPixel(side + column, top + row);
    renderer.drawRect(side, top, cover.width, cover.height);
    left += cover.width + 18;
  }
  say(book.title.str(), UI_12_FONT_ID, 4, EpdFontFamily::BOLD, 4);
  say(book.subtitle.str(), UI_10_FONT_ID, 2, EpdFontFamily::REGULAR, 4);
  say(book.author.str(), UI_10_FONT_ID, 2, EpdFontFamily::REGULAR, 0);
  left = side;
  y = std::max(y, cover ? top + cover.height : y) + metrics.verticalSpacing * 2;

  std::string state = "Free to borrow now";
  if (!book.free) {
    const int weeks = (book.days + 3) / 7;
    state = book.days <= 0   ? "Lent out"
            : book.days < 14 ? "Lent out, about " + std::to_string(book.days) + (book.days == 1 ? " day to wait" : " days to wait")
                             : "Lent out, about " + std::to_string(weeks) + " weeks to wait";
  }
  say(state, UI_12_FONT_ID, 2, EpdFontFamily::BOLD, 2);
  say("Borrowing works in Libby only.", UI_10_FONT_ID, 2, EpdFontFamily::REGULAR, metrics.verticalSpacing * 2);
  const int room = (renderer.getScreenHeight() - y - 20) / std::max(1, renderer.getLineHeight(UI_12_FONT_ID));
  say(book.about.str(), UI_12_FONT_ID, std::max(1, room), EpdFontFamily::REGULAR, 0);
  renderer.displayBuffer();
}
