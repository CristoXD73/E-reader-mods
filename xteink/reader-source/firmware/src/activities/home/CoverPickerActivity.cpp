#include "CoverPickerActivity.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <esp_heap_caps.h>

#include <algorithm>

#include "activities/network/WifiSelectionActivity.h"
#include "components/HomeCoverCache.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
namespace worker = manga::worker;

namespace {
constexpr int COVERS_AT_ONCE = 3;  // the page is drawn again after so many new covers, or when the last one came
}


void CoverPickerActivity::onEnter() {
  UiListActivity::onEnter();
  app.on(ACTION_BAR, &CoverPickerActivity::barAction, this);
  if (choices.empty()) {
    RenderLock lock;
    choices.emplace_back();  // the book's own
    // Mostly it lies ready, as large as on the shelf.
    const bool other = Storage.exists(Epub::chosenCoverPath(book.path).c_str());
    choices[0].cover = HomeCoverCache::read(HomeCoverCache::pathFor(book.coverBmpPath, WIDTH, HEIGHT) + (other ? ".own" : ""), WIDTH, HEIGHT);
    if (choices[0].cover) choices[0].look = manga::coverLook(*choices[0].cover);
    for (auto& found : coversearch::own(book.path)) choices.push_back({std::move(found), nullptr});
    hasOwn = choices.size() > 1;
    wifiAsked = hasOwn;  // there is something to choose from without the internet
  }
  if (!answer) search();
}

void CoverPickerActivity::onExit() {
  for (const auto& ticket : {searching, pressing, keeping})
    if (ticket) ticket->stop = true;
  coming.clear();
  loader.reset();
  quick.reset();
  greycovers::clear();
  UiListActivity::onExit();
}

// ------------------------------------------------------------------------------------------------ getting the pictures

void CoverPickerActivity::search() {
  if (searching) return;
  if (!worker::online()) {
    if (wifiAsked) {
      RenderLock lock;
      why = "No Wi-Fi. Tap here for covers from the internet.";
      wifiAsked = false;
      return requestUpdate();
    }
    wifiAsked = true;
    auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
    if (!wifi) return;
    startActivityForResult(std::move(wifi), [this](const ActivityResult&) {
      search();
      requestUpdate();
    });
    return;
  }
  {
    RenderLock lock;
    why.clear();
    answer = std::make_shared<Answer>();
    since = millis();
    searching = worker::ask([title = book.title, author = book.author, answer = answer](worker::Ticket& ticket) {
      return coversearch::find(title, author, [&answer](std::vector<coversearch::Found>&& found) {
        std::lock_guard<std::mutex> lock(answer->guard);
        for (auto& f : found) answer->found.push_back(std::move(f));
      }, ticket.stop);
    });
    if (!choices[0].cover && choices[0].found.small.empty())
      pressing = worker::ask([book = book, answer = answer](worker::Ticket&) {
        answer->own = HomeCoverCache::press(book, WIDTH, HEIGHT, false);
        HalFile file;
        if (answer->own && !book.coverBmpPath.empty() &&
            Storage.openFileForWrite("COVER", HomeCoverCache::pathFor(book.coverBmpPath, WIDTH, HEIGHT) + ".own", file))
          file.write(answer->own->data.get(), answer->own->bytes());
        return answer->own != nullptr;
      });
  }
  requestUpdate();
}

// What the collections sent since the last look goes on the list.
void CoverPickerActivity::takeFound() {
  if (!answer) return;
  std::vector<coversearch::Found> found;
  {
    std::lock_guard<std::mutex> lock(answer->guard);
    found.swap(answer->found);
  }
  if (found.empty()) return;
  RenderLock lock;
  const bool shown = listCount() < (page + 1) * perPage;  // there is room for them on this page
  for (auto& f : found) choices.push_back({std::move(f), nullptr});
  lock.unlock();
  if (shown) requestUpdate();
}

void CoverPickerActivity::loop() {
  const bool found = searching && searching->done;  // looked at first: what it found is there by then
  takeFound();
  if (found) {
    RenderLock lock;
    if (!keeping && listCount() < 2)
      why = searching->good ? "No other covers were found for this book." : "The cover libraries did not answer. Tap here to try again.";
    searching.reset();
    lock.unlock();
    requestUpdate();
  }
  if (keeping && keeping->done) {
    const bool good = keeping->good;
    keeping.reset();
    if (good) return taken();
    static const char* const options[] = {"OK"};
    popup.showMessage("Change cover", "That cover could not be downloaded. Please take another one.", options, 1, 0, [](int) {});
    requestUpdate();
  }
  takePictures();
  askForPictures();
  UiListActivity::loop();
}

bool CoverPickerActivity::pageReady() const {
  const int from = page * perPage, to = std::min(from + perPage, listCount());
  for (int i = from; i < to; ++i)
    if (!choices[i].cover) return false;
  return !searching || to - from == perPage;
}

// A picture is there, or it does not come: then it is taken off the list. True: it changes the page that is shown.
bool CoverPickerActivity::came(const std::string& url, greycovers::Cover cover) {
  RenderLock lock;
  const auto it = std::find_if(choices.begin(), choices.end(), [&](const Choice& c) { return c.found.small == url; });
  if (it == choices.end()) return false;
  const int index = static_cast<int>(it - choices.begin());
  // Several editions and collections have the same cover: once is enough. What the owner put there always stays.
  manga::CoverLook look;
  if (cover) look = manga::coverLook(*cover);
  const auto same = [&](const Choice& c) { return c.cover && manga::sameCover(c.look, look); };
  const bool owners = url.empty() || url[0] == '/';
  if (cover && (owners || std::none_of(choices.begin(), choices.end(), same))) {
    it->cover = std::move(cover);
    it->look = look;
    // An own picture can come after the same one from the internet.
    if (owners)
      choices.erase(std::remove_if(choices.begin(), choices.end(), [&](const Choice& c) {
                      return !c.found.small.empty() && c.found.small[0] != '/' && same(c);
                    }), choices.end());
  } else {
    choices.erase(it);
  }
  page = std::min(page, pages() - 1);
  return index < (page + 1) * perPage;
}

void CoverPickerActivity::takePictures() {
  if (pressing && pressing->done) {
    if (came("", answer->own)) ++fresh;
    pressing.reset();
  }
  for (size_t i = 0; i < coming.size();) {
    if (!coming[i]->done) {
      ++i;
      continue;
    }
    const auto job = coming[i];
    coming.erase(coming.begin() + i);
    greycovers::Cover cover;
    if (job->picture) cover = std::make_shared<const manga::Picture>(std::move(job->picture));
    if (came(job->url, std::move(cover))) ++fresh;
  }
}

// The pictures of the page that is shown, several at a time, and then those of the next page.
void CoverPickerActivity::askForPictures() {
  if (keeping || popup.isActive()) return;
  const int from = page * perPage, to = std::min(from + perPage, listCount()), ahead = std::min(to + perPage, listCount());
  bool waiting = false;
  for (int i = from; i < ahead; ++i) {
    if (choices[i].cover) continue;
    if (i < to) waiting = true;
    const std::string& url = choices[i].found.small;
    if (url.empty() || coming.size() >= coversearch::Loader::AT_ONCE ||
        std::any_of(coming.begin(), coming.end(), [&](const auto& job) { return job->url == url; }))
      continue;
    if (!loader) loader = std::make_unique<coversearch::Loader>();
    if (!quick) quick = std::make_unique<WifiPowerSaveGuard>();
    coming.push_back(loader->get(url, WIDTH, HEIGHT));
  }
  if (!waiting && !timed && listCount() > 1) {
    timed = true;
    LOG_INF("COVER", "The first page is there after %lu ms; free memory %u KB", millis() - since,
            static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
  }
  if (fresh >= COVERS_AT_ONCE || (fresh > 0 && !waiting)) {
    fresh = 0;
    requestUpdate();
  }
}

void CoverPickerActivity::activateIndex(const int index) {
  if (popup.isActive() || keeping || index < 0 || index >= listCount() || !choices[index].cover) return;
  app.clearTapFlash();
  const coversearch::Found found = choices[index].found;
  if (found.small.empty()) {
    const std::string chosen = Epub::chosenCoverPath(book.path);
    if (!Storage.exists(chosen.c_str())) return finish();  // it has it already
    Storage.remove(chosen.c_str());
    return taken();
  }
  {
    RenderLock lock;
    if (searching) searching->stop = true;  // enough was found
    keeping = worker::ask([found, path = book.path](worker::Ticket&) { return coversearch::keep(found, path); });
  }
  requestUpdate();
}

void CoverPickerActivity::taken() {
  if (FsHelpers::hasReflowableBookExtension(book.path)) {
    if (auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint")) Epub::forgetCovers(epub->getCachePath());
  } else if (const size_t slash = book.coverBmpPath.rfind('/'); slash != std::string::npos) {
    Epub::forgetCovers(book.coverBmpPath.substr(0, slash));
  }
  *changed = true;
  finish();
}

// ---------------------------------------------------------------------------------------------------------- drawing

void CoverPickerActivity::buildScreen(UiScreen& screen) {
  greycovers::clear();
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
  const int16_t line = target.lineHeight(text.font);
  const auto way = [&](const int from, const int width, const char* label, const int action) {
    const fui::Rect place{static_cast<int16_t>(bar.x + from), bar.y, static_cast<int16_t>(width), bar.height};
    target.text(fui::Rect{place.x, static_cast<int16_t>(place.y + (place.height - line) / 2), place.width, line}, label, text);
    if (action >= 0) screen.frame().hit(place, ACTION_BAR, static_cast<int16_t>(action), fui::InputTouch);
  };
  target.fill(fui::Rect{bar.x, bar.y, bar.width, 1}, fui::Paint::solid(fui::Color::Black));
  const int third = bar.width / 3;
  if (keeping) {
    way(0, bar.width, "Getting the cover", -1);
  } else if (searching && listCount() <= perPage) {
    way(0, bar.width, "Looking for covers", -1);
  } else if (!why.empty()) {
    way(0, bar.width, why.c_str(), AGAIN);
  } else {
    char number[24];
    snprintf(number, sizeof(number), "%d / %d", page + 1, pages());
    way(third, third, number, -1);
    if (page > 0) way(0, third, "<", PREVIOUS_PAGE);
    if (page + 1 < pages()) way(third * 2, third, ">", NEXT_PAGE);
  }

  auto title = theme.bodyText;
  title.bold = true;
  title.maxLines = 1;
  title.align = fui::TextAlign::Center;
  const auto name = screen.takeTop(static_cast<int16_t>(line + 6), 4);
  target.text(fui::Rect{static_cast<int16_t>(name.x + 14), name.y, static_cast<int16_t>(name.width - 28), line}, book.title.c_str(), title);

  const fui::Rect body = screen.body();
  fui::CoverGridProps grid;
  grid.columns = COLUMNS;
  grid.gap = 4;
  grid.titleText = theme.smallText;
  grid.titleText.maxLines = 1;
  grid.titleText.align = fui::TextAlign::Center;
  grid.labelGap = 0;
  grid.labelHeight = 0;
  grid.coverSize = {WIDTH, HEIGHT};
  grid.rowHeight = HEIGHT + 4;
  const int rows = std::max(1, (body.height + 6) / (grid.rowHeight + 6));
  grid.rowGap = static_cast<int16_t>(rows > 1 ? std::min(20, (body.height - rows * grid.rowHeight) / (rows - 1)) : 0);
  perPage = rows * COLUMNS;
  page = std::clamp(page, 0, pages() - 1);
  grid.count = static_cast<uint16_t>(listCount());
  grid.topIndex = static_cast<uint16_t>(page * perPage);
  grid.selectedIndex = -1;
  grid.scrollIndicator = false;
  grid.action = ACTION_ROW;
  grid.inputMask = fui::InputTouch;
  grid.itemProvider = [](const uint16_t index, void*) { return fui::coverGridItem(nullptr, index); };
  grid.itemProviderUserData = this;
  grid.coverPainterUserData = this;
  grid.coverPainter = [](fui::DrawTarget& to, const fui::Rect rect, const fui::CoverGridItem&, const uint16_t index, void* user) {
    auto* self = static_cast<CoverPickerActivity*>(user);
    const Choice& choice = self->choices[index];
    if (choice.cover)
      greycovers::place(self->renderer, choice.cover, rect.x, rect.y);
    else
      self->renderer.drawRect(rect.x, rect.y, rect.width, rect.height);
    if (choice.found.small.empty()) {
      auto style = refreshSharedUiThemeTokens(self->uiTarget).smallText;
      style.maxLines = 1;
      style.bold = true;
      style.align = fui::TextAlign::Center;
      style.color = fui::Color::White;
      const int16_t high = to.lineHeight(style.font);
      const fui::Rect badge{rect.x, static_cast<int16_t>(rect.bottom() - high - 4), rect.width, static_cast<int16_t>(high + 4)};
      if (choice.cover) greycovers::spare(badge.x, badge.y, badge.width, badge.height);
      to.fill(badge, fui::Paint::solid(fui::Color::Black));
      to.text(fui::Rect{badge.x, static_cast<int16_t>(badge.y + 2), badge.width, high}, "From the book", style);
    }
    return true;
  };
  fui::coverGrid(screen.frame(), fui::Rect{static_cast<int16_t>(body.x + 14), body.y, static_cast<int16_t>(body.width - 28), body.height}, grid);
}

void CoverPickerActivity::render(RenderLock&&) {
  if (popup.processRender(renderer, mappedInput)) return;
  drawList();
  // Black and white dots while covers are still coming, the greys when the page is complete.
  if (keeping || !pageReady() || !greycovers::show(renderer)) renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

// ------------------------------------------------------------------------------------------------------------ doing

void CoverPickerActivity::turn(const int by) {
  const int to = std::clamp(page + by, 0, pages() - 1);
  if (to == page || keeping) return;
  {
    RenderLock lock;
    page = to;
    fresh = 0;
  }
  requestUpdate();
}

bool CoverPickerActivity::handleCustomInput() {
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

bool CoverPickerActivity::handleButtons() {
  if (!mappedInput.wasReleased(MappedInputManager::Button::Back)) return false;
  // A cover that is just being kept is there in a moment; leaving now would lose track of it.
  if (!keeping) finish();
  return true;
}

void CoverPickerActivity::barAction(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<CoverPickerActivity*>(user);
  self->app.clearTapFlash();
  if (self->popup.isActive() || self->keeping) return;
  if (event.value == PREVIOUS_PAGE) self->turn(-1);
  if (event.value == NEXT_PAGE) self->turn(1);
  if (event.value == AGAIN) self->search();
}
