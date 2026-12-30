#include "MangaSiteActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "MangaSeriesActivity.h"
#include "activities/ActivityManager.h"
#include "activities/books/LibraryBookActivity.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
using namespace manga;

namespace {

constexpr int COVERS_AT_ONCE = 3;  // the screen is drawn again after so many new covers, or when the last one came

std::string coverFile(const web::Tile& tile) { return worker::coverPath(hashOf(tile.url.str())); }
uint64_t numberOf(const web::Tile& tile) { return std::strtoull(hashOf(tile.url.str()).c_str(), nullptr, 16); }

}  // namespace

MangaSiteActivity::MangaSiteActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string url, std::string name, const bool library)
    : UiListActivity(library ? "Library" : "MangaSite", renderer, mappedInput, /*wantsTouchLongPress=*/true), home(std::move(url)), name(std::move(name)), library(library) {
  shelf.heading = this->name;
}

void MangaSiteActivity::onEnter() {
  UiListActivity::onEnter();
  app.on(ACTION_BAR, &MangaSiteActivity::barAction, this);
  if (shelf.manga.empty() && !asking && why.empty()) open(home, name, false);
}

void MangaSiteActivity::onExit() {
  if (asking) asking->stop = true;
  if (coverTicket) coverTicket->stop = true;
  UiListActivity::onExit();
}

// -------------------------------------------------------------------------------------------------- asking the website

void MangaSiteActivity::open(const std::string& url, const std::string& heading, const bool addToList) {
  if (asking) return;
  if (!worker::online()) {
    if (wifiAsked) {
      RenderLock lock;
      why = "There is no Wi-Fi.";
      return requestUpdate();
    }
    wifiAsked = true;
    auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
    if (!wifi) return;
    startActivityForResult(std::move(wifi), [this, url, heading, addToList](const ActivityResult&) {
      open(url, heading, addToList);
      requestUpdate();
    });
    return;
  }
  if (coverTicket) coverTicket->stop = true;  // the list comes first
  {
    RenderLock lock;
    wifiAsked = false;
    why.clear();
    more = addToList;
    wanted = Shelf{};
    wanted.url = url;
    wanted.heading = heading;
    answer = std::make_shared<Answer>();
    if (library)
      asking = worker::ask([url, words = looking, answer = answer](worker::Ticket&) {
        return words.empty() ? library::open(url, answer->look, answer->books, answer->why) : library::search(words, answer->look, answer->books, answer->why);
      });
    else if (looking.empty())
      asking = worker::ask([url, answer = answer](worker::Ticket&) { return openPage(url, answer->look, answer->why); });
    else
      asking = worker::ask([ways = searches, words = looking, answer = answer](worker::Ticket&) {
        return searchSite(ways, words, answer->look, answer->why);
      });
  }
  requestUpdate();
}

// The website answered.
void MangaSiteActivity::take() {
  const bool good = asking->good;
  Series single;
  {
    RenderLock lock;
    asking.reset();
    web::Look& look = answer->look;
    if (!look.lists.empty()) lists = std::move(look.lists);
    if (!look.searches.empty()) searches = std::move(look.searches);
    const bool found = !looking.empty();
    looking.clear();
    if (!good) {
      why = answer->why.empty() ? "That did not work." : answer->why;
      if (more || found) {
        // The list that is shown stays; the words come as a question that only has to be closed.
        static const char* const options[] = {"OK"};
        popup.showMessage(name.c_str(), why.c_str(), options, 1, 0, [](int) {});
        why.clear();
        if (more) shelf.next.clear();
      }
    } else if (!look.chapters.empty()) {
      single.catalog = WEB;
      single.id = look.at;
      single.name = look.title.empty() ? name : look.title;
      single.path = std::string(ROOT) + "/" + fileName(single.name);
      single.inLibrary = false;
    } else if (more) {
      const size_t from = shelf.manga.size();
      for (auto& m : look.manga)
        if (std::none_of(shelf.manga.begin(), shelf.manga.end(), [&](const web::Tile& t) { return t.url == m.url; }))
          shelf.manga.push_back(std::move(m));
      // A next page with nothing new is the last one.
      shelf.next = shelf.manga.size() > from && shelf.manga.size() < 1500 ? look.next : "";
      if (shelf.manga.size() > from && (shelf.page + 1) * perPage < listCount()) ++shelf.page;
    } else {
      wanted.manga = std::move(look.manga);
      wanted.books = std::move(answer->books);
      wanted.next = std::move(look.next);
      if (!shelf.manga.empty()) before.push_back(std::move(shelf));
      shelf = std::move(wanted);
      covers.clear();
    }
    answer.reset();
  }
  if (single.catalog.empty()) return requestUpdate();
  auto page = makeUniqueNoThrow<MangaSeriesActivity>(renderer, mappedInput, single);
  if (!page) return;
  // The address was that of one manga: there is nothing here to come back to.
  const bool alone = shelf.manga.empty();
  startActivityForResult(std::move(page), [this, alone](const ActivityResult&) {
    if (alone) return finish();
    requestUpdate();
  });
}

void MangaSiteActivity::again() {
  const std::string url = shelf.manga.empty() && !wanted.url.empty() ? wanted.url : home, heading = wanted.heading;
  open(url, heading.empty() ? name : heading, false);
}

void MangaSiteActivity::loop() {
  if (asking && asking->done) take();
  nextCover();
  UiListActivity::loop();
}

// Gets the covers of the page that is shown, one after the other. They are kept on the card.
void MangaSiteActivity::nextCover() {
  if (coverTicket) {
    if (!coverTicket->done) return;
    if (coverTicket->good)
      ++fresh;
    else if (!coverTicket->stop)
      noCover.insert(coverFor);
    coverTicket.reset();
  }
  if (asking || popup.isActive() || shelf.manga.empty()) return;
  const int from = shelf.page * perPage, to = std::min(from + perPage, listCount());
  for (int i = from; i < to; ++i) {
    const web::Tile& tile = shelf.manga[i];
    const uint64_t number = numberOf(tile);
    if (covers.count(number) || noCover.count(number) || tile.cover.empty()) continue;
    const std::string path = coverFile(tile);
    if (Storage.exists(path.c_str())) continue;
    if (fresh >= COVERS_AT_ONCE) break;
    coverFor = number;
    coverTicket = worker::getCover(tile.cover.str(), shelf.url, path);
    return;
  }
  if (fresh > 0) {
    fresh = 0;
    requestUpdate();
  }
}

// ---------------------------------------------------------------------------------------------------------- drawing

void MangaSiteActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  const auto& theme = screen.theme();
  auto& target = screen.target();
  constexpr int16_t BAR = 48;
  const fui::Rect bar = screen.takeBottom(BAR, 0);
  auto text = theme.bodyText;
  text.maxLines = 1;
  text.align = fui::TextAlign::Center;
  const auto way = [&](const int from, const int width, const char* label, const int action) {
    const fui::Rect place{static_cast<int16_t>(bar.x + from), bar.y, static_cast<int16_t>(width), bar.height};
    const auto high = target.lineHeight(text.font);
    target.text(fui::Rect{place.x, static_cast<int16_t>(place.y + (place.height - high) / 2), place.width, high}, label, text);
    screen.frame().hit(place, ACTION_BAR, static_cast<int16_t>(action), fui::InputTouch);
  };
  target.fill(fui::Rect{bar.x, bar.y, bar.width, 1}, fui::Paint::solid(fui::Color::Black));
  const int third = bar.width / 3;
  if (!searches.empty() && !asking) way(0, third, "Search", FIND);
  if (asking) {
    way(third, third, more ? "Getting more" : "One moment", -1);
  } else if (!shelf.manga.empty()) {
    char page[24];
    snprintf(page, sizeof(page), shelf.next.empty() ? "%d / %d" : "%d / %d+", shelf.page + 1, pages());
    way(third + 40, third - 80, page, NEXT_PAGE);
    if (shelf.page > 0) way(third, 40, "<", PREVIOUS_PAGE);
    if (shelf.page + 1 < pages() || !shelf.next.empty()) way(third * 2 - 40, 40, ">", NEXT_PAGE);
  }
  if (!lists.empty() && !asking) way(third * 2, third, "Lists", LISTS);

  const fui::Rect body = screen.body();
  if (shelf.manga.empty() || (asking && !more)) {
    auto style = theme.bodyText;
    style.maxLines = 6;
    std::string words = asking ? (looking.empty() ? "Opening " + wanted.heading : "Searching for \xE2\x80\x9C" + looking + "\xE2\x80\x9D")
                               : why + " Tap to try again.";
    screen.centeredText(words.c_str(), style);
    if (!asking) screen.frame().hit(body, ACTION_BAR, AGAIN, fui::InputTouch);
    return;
  }
  fui::CoverGridProps grid;
  grid.columns = COLUMNS;
  grid.gap = 4;
  grid.titleText = theme.smallText;
  grid.titleText.maxLines = 2;
  grid.labelGap = 5;
  grid.labelHeight = static_cast<int16_t>(2 * target.lineHeight(grid.titleText.font));
  grid.labelFollowsCover = true;
  grid.coverSize = {worker::COVER_WIDTH, worker::COVER_HEIGHT};
  grid.rowHeight = static_cast<int16_t>(worker::COVER_HEIGHT + grid.labelGap + grid.labelHeight + 2);
  const int rows = std::max(1, (body.height + 4) / (grid.rowHeight + 4));
  grid.rowGap = static_cast<int16_t>(rows > 1 ? std::min(24, (body.height - rows * grid.rowHeight) / (rows - 1)) : 0);
  perPage = rows * COLUMNS;
  shelf.page = std::clamp(shelf.page, 0, pages() - 1);
  grid.count = static_cast<uint16_t>(listCount());
  grid.topIndex = static_cast<uint16_t>(shelf.page * perPage);
  grid.selectedIndex = -1;
  grid.scrollIndicator = false;
  grid.action = ACTION_ROW;
  grid.inputMask = fui::InputTouch | fui::InputLongPress;
  grid.itemProvider = [](const uint16_t index, void* user) {
    return fui::coverGridItem(static_cast<MangaSiteActivity*>(user)->shelf.manga[index].name.c_str(), index);
  };
  grid.itemProviderUserData = this;
  grid.coverPainterUserData = this;
  grid.coverPainter = [](fui::DrawTarget& to, const fui::Rect rect, const fui::CoverGridItem&, const uint16_t index, void* user) {
    auto* self = static_cast<MangaSiteActivity*>(user);
    if (!self->drawCover(index, rect.x, rect.y)) {
      // Its name takes the place of a cover that is not there yet.
      to.fill(rect, fui::Paint::solid(fui::Color::White));
      const int font = uiScaleSpec().bodyFontId;
      int y = rect.y + 14;
      for (const auto& line : self->renderer.wrappedText(font, self->shelf.manga[index].name.c_str(), rect.width - 16, 5)) {
        self->renderer.drawText(font, rect.x + 8, y, line.c_str());
        y += self->renderer.getLineHeight(font);
      }
    }
    self->renderer.drawRect(rect.x, rect.y, rect.width, rect.height);
    return true;
  };
  fui::coverGrid(screen.frame(), fui::Rect{static_cast<int16_t>(body.x + 14), body.y, static_cast<int16_t>(body.width - 28), body.height}, grid);
}

bool MangaSiteActivity::drawCover(const int index, const int x, const int y) {
  const web::Tile& tile = shelf.manga[index];
  const uint64_t number = numberOf(tile);
  auto it = covers.find(number);
  if (it == covers.end()) {
    Picture cover;
    if (!worker::readCoverFile(coverFile(tile), cover)) return false;
    if (static_cast<int>(covers.size()) >= perPage * 3) covers.clear();
    it = covers.emplace(number, std::move(cover)).first;
  }
  const Picture& cover = it->second;
  const bool dark = SETTINGS.screenInverted != 0;  // the panel turns everything over: a cover stays as it is
  for (int row = 0; row < cover.height; ++row)
    for (int column = 0; column < cover.width; ++column)
      if ((cover.at(column, row) < 2) != dark) renderer.drawPixel(x + column, y + row);
  return true;
}

void MangaSiteActivity::render(RenderLock&& lock) {
  if (popup.isActive() && behind != popup.number()) {
    behind = popup.number();
    drawList();
  }
  if (popup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

// ------------------------------------------------------------------------------------------------------------ doing

void MangaSiteActivity::turn(const int by) {
  if (asking || shelf.manga.empty()) return;
  if (by > 0 && shelf.page + 1 >= pages()) {
    if (!shelf.next.empty()) open(shelf.next, shelf.heading, true);
    return;
  }
  const int to = std::clamp(shelf.page + by, 0, pages() - 1);
  if (to == shelf.page) return;
  if (coverTicket) coverTicket->stop = true;
  {
    RenderLock lock;
    shelf.page = to;
    fresh = 0;
  }
  requestUpdate();
}

bool MangaSiteActivity::handleCustomInput() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  using Swipe = MappedInputManager::SwipeDir;
  const auto swipe = mappedInput.wasSwipe();
  if (!mappedInput.wasBackGesture() && swipe != Swipe::None) {
    turn(swipe == Swipe::Up || swipe == Swipe::Left ? 1 : -1);
    return true;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::NavNext)) {
    turn(1);
    return true;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::NavPrevious)) {
    turn(-1);
    return true;
  }
  return false;
}

bool MangaSiteActivity::handleButtons() {
  if (!mappedInput.wasReleased(MappedInputManager::Button::Back)) return false;
  onBackButton();
  return true;
}

// Out of a search or a list back to what was there before it, then out of the website.
void MangaSiteActivity::onBackButton() {
  if (asking) {
    asking->stop = true;
    RenderLock lock;
    asking.reset();
    answer.reset();
    looking.clear();
    if (!shelf.manga.empty()) return requestUpdate();
  } else if (!before.empty()) {
    RenderLock lock;
    shelf = std::move(before.back());
    before.pop_back();
    covers.clear();
    why.clear();
    return requestUpdate();
  }
  finish();
}

void MangaSiteActivity::barAction(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<MangaSiteActivity*>(user);
  self->app.clearTapFlash();
  if (self->popup.isActive() || self->asking) return;
  switch (event.value) {
    case FIND:
      return self->find();
    case PREVIOUS_PAGE:
      return self->turn(-1);
    case NEXT_PAGE:
      return self->turn(1);
    case LISTS:
      return self->chooseList();
    case AGAIN:
      return self->again();
    default:
      return;
  }
}

void MangaSiteActivity::find() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, library ? "Search your library" : "Search " + name, "", 60, InputType::Text);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      looking = std::get<KeyboardResult>(result.data).text;
      if (!looking.empty()) open(searches.front(), "\xE2\x80\x9C" + looking + "\xE2\x80\x9D", false);
    }
    requestUpdate();
  });
}

void MangaSiteActivity::chooseList() {
  std::vector<const char*> names;
  for (const auto& l : lists) names.push_back(l.name.c_str());
  if (library) names.push_back("Get a book I borrowed");
  popup.show(name.c_str(), names.data(), static_cast<int>(names.size()), 0, [this](const int chosen) {
    if (chosen >= static_cast<int>(lists.size())) return activityManager.goToLibraryCard();
    const web::Way way = lists[chosen];
    open(way.url.str(), way.name.str(), false);
  });
  requestUpdate();
}

Series MangaSiteActivity::seriesOf(const web::Tile& tile) const {
  Series s;
  s.catalog = WEB;
  s.id = tile.url;
  s.name = tile.name;
  s.path = std::string(ROOT) + "/" + fileName(tile.name.str());
  s.inLibrary = false;
  return s;
}

void MangaSiteActivity::openSeries(const Series& series) {
  if (coverTicket) coverTicket->stop = true;
  auto page = makeUniqueNoThrow<MangaSeriesActivity>(renderer, mappedInput, series);
  if (!page) return;
  startActivityForResult(std::move(page), [this](const ActivityResult&) { requestUpdate(); });
}

void MangaSiteActivity::activateIndex(const int index) {
  if (popup.isActive() || asking || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  const web::Tile& tile = shelf.manga[index];
  if (library) {
    if (index >= static_cast<int>(shelf.books.size())) return;
    if (coverTicket) coverTicket->stop = true;
    auto page = makeUniqueNoThrow<LibraryBookActivity>(renderer, mappedInput, shelf.books[index], coverFile(tile));
    if (page) startActivityForResult(std::move(page), [this](const ActivityResult&) { requestUpdate(); });
    return;
  }
  const Series series = seriesOf(tile);
  // The cover is here already: the library can have it.
  if (Picture cover; !Storage.exists(MangaStore::coverPath(series).c_str()) && worker::readCoverFile(coverFile(tile), cover)) {
    HalFile file;
    if (Storage.openFileForWrite("MANGA", MangaStore::coverPath(series), file)) file.write(cover.data.get(), cover.bytes());
  }
  openSeries(series);
}

void MangaSiteActivity::onRowLongPress(const int index) {
  if (popup.isActive() || asking || index < 0 || index >= listCount()) return;
  if (library) return activateIndex(index);
  app.clearTapFlash();
  const Series series = seriesOf(shelf.manga[index]);
  const Series* known = MANGA.find(series.key());
  const bool in = known && known->inLibrary;
  static const char* const put[] = {"Chapters", "Put into the library"};
  static const char* const out[] = {"Chapters", "Take out of the library"};
  popup.show(series.name.c_str(), in ? out : put, 2, 0, [this, series, in, index](const int chosen) {
    if (chosen == 0) return activateIndex(index);
    RenderLock lock;
    MANGA.toLibrary(MANGA.put(series).key(), !in);
    MANGA.save();
  });
  requestUpdate();
}
