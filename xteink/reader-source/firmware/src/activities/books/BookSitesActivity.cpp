#include "BookSitesActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>

#include "BookSiteActivity.h"
#include "activities/manga/MangaSiteActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "manga/Library.h"

namespace fui = freeink::ui;
using namespace manga;

BookSitesActivity::BookSitesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("BookSites", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void BookSitesActivity::onEnter() {
  reload();
  UiListActivity::onEnter();
}

void BookSitesActivity::reload() {
  auto now = sites(For::Books);
  RenderLock lock;
  websites = std::move(now);
}

void BookSitesActivity::fillRow(const int row, fui::ListItem& item) {
  item.actionValue = static_cast<int16_t>(row);
  subtitle.clear();
  if (row < static_cast<int>(websites.size())) {
    label = websites[row].name;
    subtitle = web::hostOf(websites[row].url);
    if (subtitle == label) subtitle.clear();
  } else if (row == static_cast<int>(websites.size())) {
    label = "Library card";
    subtitle = "Look through your library";
  } else {
    label = "Add a website";
    subtitle = "Or add it in Send to Xteink on your PC";
  }
  item.label = label.c_str();
  if (!subtitle.empty()) item.subtitle = subtitle.c_str();
}

void BookSitesActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  props.rowProvider = [](void* ctx, const uint16_t index, fui::ListItem& item) {
    static_cast<BookSitesActivity*>(ctx)->fillRow(index, item);
  };
  props.rowProviderCtx = this;
  syncListViewport(screen, props);
  screen.list(props);
}

void BookSitesActivity::render(RenderLock&& lock) {
  if (popup.isActive() && behind != popup.number()) {
    behind = popup.number();
    drawList();
  }
  if (popup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

bool BookSitesActivity::handleCustomInput() {
  return popup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void BookSitesActivity::open(const Site& site) {
  auto page = makeUniqueNoThrow<BookSiteActivity>(renderer, mappedInput, site.url, site.name);
  if (!page) return;
  startActivityForResult(std::move(page), [this](const ActivityResult&) {
    reload();
    requestUpdate();
  });
}

void BookSitesActivity::openLibrary() {
  const std::string home = library::home();
  if (!home.empty()) {
    auto page = makeUniqueNoThrow<MangaSiteActivity>(renderer, mappedInput, home, "Library card", /*library=*/true);
    if (page) startActivityForResult(std::move(page), [this](const ActivityResult&) { requestUpdate(); });
    return;
  }
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Your library: name.overdrive.com", "", 100, InputType::Url);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled && library::setHome(std::get<KeyboardResult>(result.data).text)) return openLibrary();
    requestUpdate();
  });
}

void BookSitesActivity::type() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Address of the website", "", 200, InputType::Url);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      const std::string url = addSite(std::get<KeyboardResult>(result.data).text, For::Books);
      reload();
      if (!url.empty()) return open({url, web::hostOf(url)});
    }
    requestUpdate();
  });
}

void BookSitesActivity::activateIndex(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  if (index == static_cast<int>(websites.size())) return openLibrary();
  if (index > static_cast<int>(websites.size())) return type();
  open(Site(websites[index]));
}

void BookSitesActivity::onRowLongPress(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  if (index >= static_cast<int>(websites.size())) return activateIndex(index);
  app.clearTapFlash();
  const Site site = websites[index];
  static const char* const options[] = {"Open", "Take this website away"};
  popup.show(site.name.c_str(), options, 2, 0, [this, site](const int chosen) {
    if (chosen == 0) return open(site);
    dropSite(site.url, For::Books);
    reload();
  });
  requestUpdate();
}
