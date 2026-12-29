#include "FinishedActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <LibraryText.h>

#include <ctime>

#include "activities/ActivityManager.h"
#include "components/UITheme.h"
#include "util/BookPace.h"

namespace fui = freeink::ui;

FinishedActivity::FinishedActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Finished", renderer, mappedInput, /*wantsTouchLongPress=*/false) {}

void FinishedActivity::onEnter() {
  UiListActivity::onEnter();
  RenderLock lock;
  paths.clear();
  titles.clear();
  notes.clear();
  rows.clear();
  for (const auto& book : bookpace::books()) {
    if (!book.finished() || !library::isLibraryBookFile(book.path) || !Storage.exists(book.path.c_str())) continue;
    std::string title = book.title, author;
    if (title.empty()) title = book.path.substr(book.path.rfind('/') + 1);
    library::tidyTitle(title, author);
    const time_t when = static_cast<time_t>(book.last);
    struct tm day;
    localtime_r(&when, &day);
    char text[32];
    strftime(text, sizeof(text), "%B %e, %Y", &day);
    paths.push_back(book.path);
    titles.push_back(title);
    notes.push_back(std::string(text) + ", read in " + bookpace::spoken(book.seconds));
  }
  rows.resize(paths.size());
  for (size_t i = 0; i < rows.size(); ++i) {
    rows[i].label = titles[i].c_str();
    rows[i].subtitle = notes[i].c_str();
    rows[i].actionValue = static_cast<int16_t>(i);
  }
}

void FinishedActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  activityManager.goToReader(paths[index]);
}

void FinishedActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  if (rows.empty()) {
    screen.centeredText("Books you finish will be listed here.", screen.theme().bodyText);
    return;
  }
  fui::ListProps props;
  props.items = rows.data();
  props.count = static_cast<uint16_t>(rows.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}
