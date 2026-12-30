#include "MangaActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Natural.h>
#include <PageFiles.h>

#include <algorithm>
#include <cctype>

#include "CrossPointSettings.h"
#include "MangaReaderActivity.h"
#include "MangaSeriesActivity.h"
#include "MangaSiteActivity.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/settings/OpdsServerListActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/SoftInk.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
using namespace manga;

namespace {


const char* const DIRECTIONS[] = {"Right to left", "Left to right", "Downwards"};
const char* const TURNS[] = {"Upright", "On its side"};
const char* const ZOOMS[] = {"Smart", "Full width", "Full height", "Whole page", "Bigger"};
const char* const SORTINGS[] = {"Last read", "Last added", "By name"};
const char* const TURNINGS[] = {"Clean", "Cleanest, slower", "Soft, leaves shadows"};
enum Setting {
  WAY,
  HELD,
  SIZE,
  TURNING,
  TRIM,
  NUMBERS,
  ORDER,
  SORTING,
  CLEAR_HISTORY,
  RESET,
  ABOUT,
  SETTING_COUNT
};

constexpr int BOARD = 9;  // the board a row of manga stands on

// A bound book: a dark spine with a crease beside it, and a thin line around everything.
void bind(Picture& p) {
  const auto set = [&p](const int x, const int y, const int grey) {
    uint8_t& four = p.data.get()[p.rowBytes * y + x / 4];
    const int shift = 6 - x % 4 * 2;
    four = static_cast<uint8_t>((four & ~(3 << shift)) | grey << shift);
  };
  for (int y = 0; y < p.height; ++y) {
    for (int x = 0; x < 3; ++x) set(x, y, 0);
    set(3, y, 1);
    set(4, y, 2);
    set(p.width - 1, y, 0);
  }
  for (int x = 0; x < p.width; ++x) {
    set(x, 0, 0);
    set(x, p.height - 1, 0);
  }
}

bool contains(const std::string& text, const std::string& part) {
  return std::search(text.begin(), text.end(), part.begin(), part.end(), [](const unsigned char a, const unsigned char b) {
           return std::tolower(a) == std::tolower(b);
         }) != text.end();
}

}  // namespace

MangaActivity::MangaActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const int tab)
    : UiTabListActivity("Manga", renderer, mappedInput, /*wantsTouchLongPress=*/true), tab(tab) {}

const char* MangaActivity::tabLabel(const int index) const {
  static const char* const names[TABS] = {"Library", "Browse", "Recent", "Setup"};
  return names[index];
}

void MangaActivity::onEnter() {
  UiTabListActivity::onEnter();
  app.on(ACTION_BAR, &MangaActivity::barAction, this);
  for (auto& n : tabNavs) n.selected = 0;
  {
    RenderLock lock;
    if (MANGA.scan()) MANGA.save();
  }
  reload();
  wasOnline = worker::online();
  worker::retry();
}

void MangaActivity::onExit() {
  greycovers::clear();
  softink::leave();
  UiTabListActivity::onExit();
}

void MangaActivity::reload() {
  RenderLock lock;
  shelf.clear();
  for (const Series* s : MANGA.library())
    if (wanted.empty() || contains(s->name, wanted)) shelf.push_back(*s);
  history.clear();
  for (const Series* s : MANGA.history()) history.push_back(*s);
  websites = sites();
  shelfPages = std::max(1, (tiles() + perPage - 1) / perPage);
  shelfPage = std::clamp(shelfPage, 0, shelfPages - 1);
}

void MangaActivity::openTab(const int index) {
  if (index == tab && wanted.empty()) return;
  wanted.clear();
  tab = index;
  reload();
  requestUpdate();
}

int MangaActivity::listCount() const {
  switch (tab) {
    case LIBRARY:
      return tiles();
    case CATALOGS:
      return static_cast<int>(websites.size()) + 2;
    case HISTORY:
      return static_cast<int>(history.size());
    default:
      return SETTING_COUNT;
  }
}

// ---------------------------------------------------------------------------------------------------- drawing

void MangaActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  buildTabBar(screen);
  const char* empty = tab == LIBRARY     ? (wanted.empty() ? "Put manga into the folder Manga on the card, or open a website under Browse."
                                                           : "Nothing in the library has this in its name.")
                      : tab == HISTORY ? "What you read shows up here."
                                       : "";
  if (tab == LIBRARY) return buildLibrary(screen);
  if (listCount() == 0) {
    auto style = screen.theme().bodyText;
    style.maxLines = 3;
    screen.centeredText(empty, style);
    return;
  }
  fui::ListProps props;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  props.rowProvider = [](void* ctx, const uint16_t index, fui::ListItem& item) {
    static_cast<MangaActivity*>(ctx)->fillRow(index, item);
  };
  props.rowProviderCtx = this;
  syncTabListViewport(screen, props);
  screen.list(props);
}

void MangaActivity::buildLibrary(UiScreen& screen) {
  greycovers::clear();
  boards.clear();
  const auto& theme = screen.theme();
  auto& target = screen.target();
  constexpr int16_t BAR = 48;
  const fui::Rect bar = screen.takeBottom(BAR, 0);
  auto text = theme.bodyText;
  text.maxLines = 1;
  text.align = fui::TextAlign::Center;
  const auto way = [&](const int from, const int width, const char* name, const int action) {
    const fui::Rect place{static_cast<int16_t>(bar.x + from), bar.y, static_cast<int16_t>(width), bar.height};
    const auto high = target.lineHeight(text.font);
    target.text(fui::Rect{place.x, static_cast<int16_t>(place.y + (place.height - high) / 2), place.width, high}, name, text);
    screen.frame().hit(place, ACTION_BAR, static_cast<int16_t>(action), fui::InputTouch);
  };
  const int third = bar.width / 3;
  way(0, third, wanted.empty() ? "Search" : "Show all", FIND);
  if (shelfPages > 1) {
    char page[24];
    snprintf(page, sizeof(page), "%d / %d", shelfPage + 1, shelfPages);
    way(third + 40, third - 80, page, NEXT_PAGE);
    way(third, 40, "<", PREVIOUS_PAGE);
    way(third * 2 - 40, 40, ">", NEXT_PAGE);
  }
  way(third * 2, third, SORTINGS[MANGA.prefs.sorting], SORT);
  target.fill(fui::Rect{bar.x, bar.y, bar.width, 1}, fui::Paint::solid(fui::Color::Black));

  const fui::Rect body = screen.body();
  if (tiles() == 0) {
    auto style = theme.bodyText;
    style.maxLines = 4;
    screen.centeredText(wanted.empty() ? "Put manga into the folder Manga on the card, or open a website under Browse."
                                       : "Nothing in the library has this in its name.",
                        style);
    return;
  }
  fui::CoverGridProps grid;
  grid.columns = COLUMNS;
  grid.gap = 4;
  grid.titleText = theme.smallText;
  grid.titleText.maxLines = 2;
  grid.labelGap = BOARD + 6;  // the names are below the board
  grid.labelHeight = static_cast<int16_t>(2 * target.lineHeight(grid.titleText.font));
  grid.labelFollowsCover = true;
  grid.coverSize = {worker::COVER_WIDTH, worker::COVER_HEIGHT};
  grid.rowHeight = static_cast<int16_t>(worker::COVER_HEIGHT + grid.labelGap + grid.labelHeight + 2);
  const int rows = std::max(1, (body.height + 4) / (grid.rowHeight + 4));
  grid.rowGap = static_cast<int16_t>(rows > 1 ? std::min(24, (body.height - rows * grid.rowHeight) / (rows - 1)) : 0);
  perPage = rows * COLUMNS;
  shelfPages = std::max(1, (tiles() + perPage - 1) / perPage);
  shelfPage = std::clamp(shelfPage, 0, shelfPages - 1);
  grid.count = static_cast<uint16_t>(tiles());
  grid.topIndex = static_cast<uint16_t>(shelfPage * perPage);
  grid.selectedIndex = -1;
  grid.scrollIndicator = false;
  grid.action = ACTION_ROW;
  grid.inputMask = fui::InputTouch | fui::InputLongPress;
  grid.itemProvider = [](const uint16_t index, void* user) {
    const auto& shown = static_cast<MangaActivity*>(user)->shelf;
    return fui::coverGridItem(index < shown.size() ? shown[index].name.c_str() : "More manga", index);
  };
  grid.itemProviderUserData = this;
  grid.coverPainterUserData = this;
  grid.coverPainter = [](fui::DrawTarget& target, const fui::Rect rect, const fui::CoverGridItem&, const uint16_t index,
                         void* user) {
    auto* self = static_cast<MangaActivity*>(user);
    const GfxRenderer& r = self->renderer;
    if (index % COLUMNS == 0) self->boards.push_back(rect.y + rect.height);
    if (softink::on() && index < self->shelf.size()) {
      // What the book throws on the wall behind it.
      softink::fill(r, rect.x + rect.width, rect.y + 5, 3, rect.height - 5, 0.17f);
      softink::fill(r, rect.x + rect.width + 3, rect.y + 8, 3, rect.height - 8, softink::GREY);
    }
    if (index >= self->shelf.size()) {
      target.fill(rect, fui::Paint::solid(fui::Color::White));
      self->renderer.drawRect(rect.x, rect.y, rect.width, rect.height);
      const int x = rect.x + rect.width / 2, y = rect.y + rect.height / 2;
      self->renderer.fillRect(x - 24, y - 2, 48, 4);
      self->renderer.fillRect(x - 2, y - 24, 4, 48);
      return true;
    }
    const Series& s = self->shelf[index];
    const bool covered = self->drawCover(index, rect.x, rect.y);
    if (!covered) {
      // Its name takes the place of a cover.
      target.fill(rect, fui::Paint::solid(fui::Color::White));
      const auto lines = self->renderer.wrappedText(uiScaleSpec().bodyFontId, s.name.c_str(), rect.width - 16, 5);
      int y = rect.y + 14;
      for (const auto& line : lines) {
        self->renderer.drawText(uiScaleSpec().bodyFontId, rect.x + 8, y, line.c_str());
        y += self->renderer.getLineHeight(uiScaleSpec().bodyFontId);
      }
      self->renderer.drawRect(rect.x, rect.y, rect.width, rect.height);
      self->renderer.fillRect(rect.x, rect.y, 3, rect.height);
    }
    if (s.unread > 0) {
      // How many chapters are left to read.
      char left[8];
      snprintf(left, sizeof(left), "%u", s.unread);
      const int width = self->renderer.getTextWidth(SMALL_FONT_ID, left) + 12, high = self->renderer.getLineHeight(SMALL_FONT_ID) + 2;
      if (covered) greycovers::spare(rect.x + rect.width - width, rect.y, width, high);
      self->renderer.fillRect(rect.x + rect.width - width, rect.y, width, high);
      self->renderer.drawText(SMALL_FONT_ID, rect.x + rect.width - width + 6, rect.y + 1, left, false);
    }
    return true;
  };
  fui::coverGrid(screen.frame(), fui::Rect{static_cast<int16_t>(body.x + 14), body.y, static_cast<int16_t>(body.width - 28), body.height}, grid);
  // The boards, from side to side; last, because each manga empties its place first. The edge catches the light.
  const int wide = renderer.getScreenWidth() - 28;
  for (const int y : boards) {
    softink::fill(renderer, 14, y, wide, 1, 0);
    softink::fill(renderer, 14, y + BOARD - 3, wide, 1, 0);
    if (!softink::on()) continue;
    softink::fill(renderer, 14, y + 1, wide, BOARD - 4, softink::GREY);
    softink::fill(renderer, 18, y + BOARD - 2, wide - 8, 2, softink::GREY);
  }
}

bool MangaActivity::drawCover(const int index, const int x, const int y) {
  const std::string mark = shelf[index].mark();
  auto it = covers.find(mark);
  if (it == covers.end()) {
    Picture cover;
    if (!worker::readCover(shelf[index], cover)) return false;
    if (static_cast<int>(covers.size()) >= perPage * 2) covers.clear();
    bind(cover);
    it = covers.emplace(mark, std::make_shared<const Picture>(std::move(cover))).first;
  }
  greycovers::place(renderer, it->second, x, y);
  return true;
}

void MangaActivity::fillRow(const int row, fui::ListItem& item) {
  label.clear();
  value.clear();
  subtitle.clear();
  item.actionValue = static_cast<int16_t>(row);
  const Prefs& p = MANGA.prefs;
  if (tab == CATALOGS) {
    const int site = row, after = row - static_cast<int>(websites.size());
    if (after < 0) {
      label = websites[site].name;
      subtitle = "Browse, search and download";
    } else if (after == 0) {
      label = "Add a website";
      subtitle = "Type its address here, or paste it in Send to Xteink on the PC";
    } else {
      label = "My own server";
      subtitle = "Komga, Kavita, Calibre and others";
    }
  } else if (tab == HISTORY) {
    if (row >= static_cast<int>(history.size())) return;
    const Series& s = history[row];
    label = s.name;
    subtitle = s.chapterName == s.name ? "" : s.chapterName + ", ";
    subtitle += "page " + std::to_string(s.page + 1) + " of " + std::to_string(s.pages);
    if (subtitle[0] == 'p') subtitle[0] = 'P';
  } else {
    const auto toggle = [&](const char* name, const char* about, const bool on) {
      label = name;
      subtitle = about;
      item.toggle = true;
      item.toggleChecked = on;
    };
    const auto choice = [&](const char* name, const char* about, const char* now) {
      label = name;
      subtitle = about;
      value = now;
    };
    switch (row) {
      case WAY:
        choice("Reading direction", "", DIRECTIONS[static_cast<int>(p.view.direction) - 1]);
        break;
      case HELD:
        choice("How the reader is held", "", TURNS[static_cast<int>(p.view.turn) - 1]);
        break;
      case SIZE:
        choice("Size of the pages", "Bigger: half a page at a time, held sideways", ZOOMS[static_cast<int>(p.view.zoom) - 1]);
        break;
      case TURNING:
        choice("Turning pages", "Clean wipes the last page away", TURNINGS[p.turning]);
        break;
      case TRIM:
        toggle("Leave out empty borders", "Makes the page itself larger", p.trim);
        break;
      case NUMBERS:
        toggle("Page numbers", "Only where the page leaves room", p.numbers);
        break;
      case ORDER:
        choice("Order of the chapters", "", p.lastFirst ? "Last one first" : "First one first");
        break;
      case SORTING:
        choice("Order of the library", "", SORTINGS[p.sorting]);
        break;
      case CLEAR_HISTORY:
        choice("Clear the history", "Read marks stay", "");
        break;
      case RESET:
        choice("Reset these settings", "", "");
        break;
      default:
        choice("About", "", "");
    }
  }
  item.label = label.c_str();
  if (!subtitle.empty()) item.subtitle = subtitle.c_str();
  if (!value.empty()) item.value = value.c_str();
}

void MangaActivity::render(RenderLock&& lock) {
  if (popup.isActive() && behind != popup.number()) {
    behind = popup.number();
    greycovers::clear();
    drawList();
  }
  if (popup.processRender(renderer, mappedInput)) return;
  greycovers::clear();
  if (tab != LIBRARY) return UiListActivity::render(std::move(lock));
  {
    const softink::Scope soft(renderer);
    drawList();
  }
  if (!greycovers::show(renderer)) renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

// ---------------------------------------------------------------------------------------------------- doing

void MangaActivity::loop() {
  if (news != worker::news()) {
    news = worker::news();
    if (tab == LIBRARY) reload();
  }
  if (wasOnline != worker::online()) {
    wasOnline = !wasOnline;
    noCover.clear();
    if (wasOnline) worker::retry();
  }
  nextCover();
  UiListActivity::loop();
}

// Makes the covers that are missing, the ones on the screen first.
void MangaActivity::nextCover() {
  if (coverTicket) {
    if (!coverTicket->done) return;
    if (!coverTicket->good) noCover.insert(coverFor);
    bool here = false;  // on the page that is shown
    for (int i = shelfPage * perPage; i < std::min<int>(shelf.size(), (shelfPage + 1) * perPage); ++i)
      here = here || (tab == LIBRARY && coverTicket->good && shelf[i].mark() == coverFor);
    coverTicket.reset();
    if (here) requestUpdate();
  }
  if (tab != LIBRARY || popup.isActive()) return;
  const int count = static_cast<int>(shelf.size());
  for (int i = 0; i < count; ++i) {
    const Series& s = shelf[(i + shelfPage * perPage) % count];
    const std::string mark = s.mark();
    if (covers.count(mark) || noCover.count(mark)) continue;
    if (Picture there; worker::readCover(s, there)) {
      noCover.insert(mark);  // nothing to do
      continue;
    }
    coverFor = mark;
    coverTicket = worker::makeCover(s);
    return;
  }
}

bool MangaActivity::handleButtons() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (!wanted.empty()) {
      wanted.clear();
      reload();
      requestUpdate();
    } else {
      finish();
    }
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (ringPos() == 0)
      stepTab(1);
    else
      activateIndex(ringPos() - 1);
    return true;
  }
  return false;
}

void MangaActivity::turnShelf(const int by) {
  const int to = std::clamp(shelfPage + by, 0, shelfPages - 1);
  if (to == shelfPage) return;
  {
    RenderLock lock;
    shelfPage = to;
  }
  requestUpdate();
}

bool MangaActivity::handleCustomInput() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (tab != LIBRARY) return false;
  // The library turns its pages like a book.
  using Swipe = MappedInputManager::SwipeDir;
  const auto swipe = mappedInput.wasSwipe();
  if (!mappedInput.wasBackGesture() && swipe != Swipe::None) {
    turnShelf(swipe == Swipe::Up || swipe == Swipe::Left ? 1 : -1);
    return true;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::NavNext)) {
    turnShelf(1);
    return true;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::NavPrevious)) {
    turnShelf(-1);
    return true;
  }
  return false;
}

void MangaActivity::barAction(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<MangaActivity*>(user);
  self->app.clearTapFlash();
  switch (event.value) {
    case FIND:
      return self->find();
    case PREVIOUS_PAGE:
      return self->turnShelf(-1);
    case NEXT_PAGE:
      return self->turnShelf(1);
    default:
      return self->sort();
  }
}

void MangaActivity::choose(const char* title, std::vector<const char*> names, const int now, std::function<void(int)> then) {
  popup.show(title, names.data(), static_cast<int>(names.size()), now, [this, then = std::move(then)](const int chosen) {
    {
      RenderLock lock;
      then(chosen);
      MANGA.save();
    }
    reload();
    requestUpdate();
  });
  requestUpdate();
}

void MangaActivity::sort() {
  choose("Order of the library", {SORTINGS[0], SORTINGS[1], SORTINGS[2]}, MANGA.prefs.sorting,
         [this](const int i) {
           MANGA.prefs.sorting = static_cast<Prefs::Sorting>(i);
           shelfPage = 0;
         });
}

void MangaActivity::find() {
  if (!wanted.empty()) {
    wanted.clear();
    reload();
    return requestUpdate();
  }
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Search the library", "", 40, InputType::Text);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      wanted = std::get<KeyboardResult>(result.data).text;
      shelfPage = 0;
      reload();
    }
    requestUpdate();
  });
}

void MangaActivity::moreManga() {
  if (websites.size() == 1) return openSite(Site(websites.front()));
  openTab(CATALOGS);
}

void MangaActivity::openSeries(const Series& series) {
  auto page = makeUniqueNoThrow<MangaSeriesActivity>(renderer, mappedInput, series);
  if (!page) return;
  startActivityForResult(std::move(page), [this](const ActivityResult&) {
    {
      RenderLock lock;
      if (MANGA.scan()) MANGA.save();
    }
    reload();
    requestUpdate();
  });
}

void MangaActivity::openSite(const Site& site) {
  auto page = makeUniqueNoThrow<MangaSiteActivity>(renderer, mappedInput, site.url, site.name);
  if (!page) return;
  startActivityForResult(std::move(page), [this](const ActivityResult&) {
    reload();
    requestUpdate();
  });
}

void MangaActivity::typeSite() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Address of the website", "", 200, InputType::Url);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      const std::string url = addSite(std::get<KeyboardResult>(result.data).text);
      reload();
      if (!url.empty()) return openSite({url, web::hostOf(url)});
    }
    requestUpdate();
  });
}

void MangaActivity::openReader(const Series& series) {
  auto reader = makeUniqueNoThrow<MangaReaderActivity>(renderer, mappedInput, series);
  if (!reader) return;
  startActivityForResult(std::move(reader), [this](const ActivityResult&) {
    reload();
    requestUpdate();
  });
}

void MangaActivity::activateIndex(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  switch (tab) {
    case LIBRARY:
      if (index >= static_cast<int>(shelf.size())) return moreManga();
      return openSeries(Series(shelf[index]));
    case HISTORY:
      return openReader(Series(history[index]));
    case CATALOGS: {
      const int after = index - static_cast<int>(websites.size());
      if (after < 0) return openSite(Site(websites[index]));
      if (after == 0) return typeSite();
      auto servers = makeUniqueNoThrow<OpdsServerListActivity>(renderer, mappedInput, true, true);
      if (servers) activityManager.replaceActivity(std::move(servers));  // it comes back here by itself
      return;
    }
    default:
      return changeSetting(index);
  }
}

void MangaActivity::onRowLongPress(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  if (tab == CATALOGS && index < static_cast<int>(websites.size())) {
    app.clearTapFlash();
    const Site site = websites[index];
    choose(site.name.c_str(), {"Open", "Take this website away"}, 0, [this, site](const int i) {
      if (i == 1)
        dropSite(site.url);
      else
        openSite(site);
    });
    return;
  }
  if (tab != LIBRARY && tab != HISTORY) return activateIndex(index);
  app.clearTapFlash();
  if (tab == LIBRARY && index >= static_cast<int>(shelf.size())) return moreManga();
  const Series series = tab == LIBRARY ? shelf[index] : history[index];
  if (tab == HISTORY) {
    choose(series.name.c_str(), {"Chapters", "Take out of the history"}, 0, [this, series](const int i) {
      if (i == 1)
        MANGA.forgetReading(series.key());
      else
        openSeries(series);
    });
    return;
  }
  const bool online = !series.catalog.empty();
  std::vector<const char*> names{"Continue reading", "Chapters", "Make the cover again"};
  if (online) names.push_back("Take out of the library");
  choose(series.name.c_str(), names, 0, [this, series](const int i) {
    if (i == 0) openReader(series);
    if (i == 1) openSeries(series);
    if (i == 2) {
      Storage.remove(MangaStore::coverPath(series).c_str());
      covers.erase(series.mark());
      noCover.erase(series.mark());
    }
    if (i == 3) MANGA.toLibrary(series.key(), false);
  });
}

void MangaActivity::changeSetting(const int row) {
  Prefs& p = MANGA.prefs;
  const auto flip = [this](bool& what) {
    {
      RenderLock lock;
      what = !what;
      MANGA.save();
    }
    reload();
    requestUpdate();
  };
  switch (row) {
    case WAY:
      return choose("Reading direction", {DIRECTIONS[0], DIRECTIONS[1], DIRECTIONS[2]}, static_cast<int>(p.view.direction) - 1,
                    [&p](const int i) { p.view.direction = static_cast<Direction>(i + 1); });
    case HELD:
      return choose("How the reader is held", {TURNS[0], TURNS[1]}, static_cast<int>(p.view.turn) - 1,
                    [&p](const int i) { p.view.turn = static_cast<Turn>(i + 1); });
    case SIZE:
      return choose("Size of the pages", {ZOOMS[0], ZOOMS[1], ZOOMS[2], ZOOMS[3], ZOOMS[4]}, static_cast<int>(p.view.zoom) - 1,
                    [&p](const int i) { p.view.zoom = static_cast<Zoom>(i + 1); });
    case TURNING:
      return choose("Turning pages", {TURNINGS[0], TURNINGS[1], TURNINGS[2]}, p.turning,
                    [&p](const int i) { p.turning = static_cast<Prefs::Turning>(i); });
    case TRIM:
      return flip(p.trim);
    case NUMBERS:
      return flip(p.numbers);
    case ORDER:
      return flip(p.lastFirst);
    case SORTING:
      return sort();
    case CLEAR_HISTORY:
      return choose("Clear the history?", {tr(STR_CANCEL), "Clear"}, 0, [](const int i) {
        if (i != 1) return;
        std::vector<std::string> keys;
        for (const Series* s : MANGA.history()) keys.push_back(s->key());
        for (const auto& key : keys) MANGA.forgetReading(key);
      });
    case RESET:
      return choose("Reset the settings of the manga app?", {tr(STR_CANCEL), "Reset"}, 0, [&p](const int i) {
        if (i == 1) p = Prefs{};
      });
    default: {
      static const char* const options[] = {"OK"};
      popup.showMessage("About",
                        "Made after NoBoru, the manga reader for the PlayStation Vita by Creckeryop. "
                        "Manga go into the folder Manga on the card: a folder for each one, with chapters as folders, CBZ or ZIP. "
                        "Copying that folder saves everything, also how far you read.",
                        options, 1, 0, [](int) {});
      requestUpdate();
    }
  }
}
