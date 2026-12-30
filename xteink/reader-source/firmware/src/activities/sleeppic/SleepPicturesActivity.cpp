#include "SleepPicturesActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <Logging.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;
namespace worker = manga::worker;
using sleeppictures::Kind;

namespace {
constexpr int AT_ONCE = 3;  // the page is drawn again after so many new pictures, or when the last one came
constexpr unsigned long LONGEST_TRY = 60000, WORTH_SAYING = 900;
constexpr const char* TABS[] = {"All", "Covers", "Manga", "Pictures"};
constexpr int TAB_COUNT = 4;

bool belongs(const Kind kind, const int tab) {
  return tab == 0 || (tab == 1 && kind == Kind::Cover) || (tab == 2 && kind == Kind::Manga) || (tab == 3 && kind == Kind::Picture);
}
}  // namespace

void SleepPicturesActivity::onEnter() {
  {
    RenderLock lock;
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  UiListActivity::onEnter();
  app.on(ACTION_BAR, &SleepPicturesActivity::barAction, this);
  app.on(ACTION_TAB, &SleepPicturesActivity::tabAction, this);
  look();
}

void SleepPicturesActivity::onExit() {
  for (const auto& ticket : {finding, pressing, opening, saving})
    if (ticket) ticket->stop = true;
  if (lightAgain) Frontlight.setOn(true);
  lightAgain = false;
  greycovers::clear();
  UiListActivity::onExit();
}

// ---------------------------------------------------------------------------------------------------- the pictures

void SleepPicturesActivity::look() {
  if (finding) return;
  foundNow = std::make_shared<Answer>();
  finding = worker::ask([answer = foundNow, shelf = RECENT_BOOKS.getBooks()](worker::Ticket&) {
    answer->found = sleeppictures::find(shelf);
    sleeppictures::tidy(answer->found, WIDTH, HEIGHT);
    return true;
  });
  requestUpdate();
}

void SleepPicturesActivity::sift() {
  shown.clear();
  for (size_t i = 0; i < items.size(); ++i)
    if (belongs(items[i].source.kind, tab)) shown.push_back(static_cast<int>(i));
  page = std::clamp(page, 0, pages() - 1);
}

void SleepPicturesActivity::choose(const int to) {
  if (to == tab || opening) return;
  {
    RenderLock lock;
    tab = to;
    saved = false;
    page = fresh = 0;
    trouble = nullptr;
    sift();
  }
  requestUpdate();
}

void SleepPicturesActivity::takeSmall() {
  if (!pressing || !pressing->done) return;
  RenderLock lock;
  pressing.reset();
  const int index = pressed;
  pressed = -1;
  if (index < 0 || index >= static_cast<int>(items.size())) return;
  Item& item = items[index];
  bool stays = smallNow->cover != nullptr;
  const int place = static_cast<int>(std::find(shown.begin(), shown.end(), index) - shown.begin()), before = pages();
  if (stays && !item.looked) {
    item.look = manga::coverLook(*smallNow->cover);
    item.looked = true;
    // An empty picture is nothing to choose.
    const auto [least, most] = std::minmax_element(std::begin(item.look.cells), std::end(item.look.cells));
    if (*least == *most && item.source.kind != Kind::Now) stays = false;
    // The same cover lies in several places: with the book, chosen for it, and in the owner's folder. Once is enough.
    if (stays && item.source.kind == Kind::Cover)
      stays = std::none_of(items.begin(), items.end(), [&](const Item& other) {
        return &other != &item && other.looked && other.source.kind == Kind::Cover && manga::sameCover(other.look, item.look);
      });
  }
  if (stays)
    item.cover = smallNow->cover;
  else
    items.erase(items.begin() + index);
  smallNow.reset();
  sift();
  // Every drawing flashes the panel, so what comes for the next page is no reason for one.
  if ((place >= page * perPage && place < (page + 1) * perPage) || pages() != before) ++fresh;
}

// Those of the page that is shown, and then those of the next one. Only the pages around it stay in memory.
void SleepPicturesActivity::askSmall() {
  if (finding || opening || saving || view != View::List) return;
  const int from = page * perPage, to = std::min(from + perPage, listCount()), ahead = std::min(to + perPage, listCount());
  bool waiting = false;
  int next = -1;
  for (int i = from; i < ahead && next < 0; ++i)
    if (!items[shown[i]].cover) {
      next = shown[i];
      waiting = i < to;
    }
  if (pressed >= 0) waiting = waiting || std::find(shown.begin() + from, shown.begin() + to, pressed) != shown.begin() + to;
  if (!pressing && next >= 0) {
    {
      RenderLock lock;
      for (int i = 0; i < listCount(); ++i)
        if (i < from - perPage || i >= ahead) items[shown[i]].cover.reset();
    }
    pressed = next;
    smallNow = std::make_shared<Answer>();
    pressing = worker::ask([answer = smallNow, source = items[next].source](worker::Ticket& ticket) {
      if (!ticket.stop) answer->cover = sleeppictures::small(source, WIDTH, HEIGHT);
      return answer->cover != nullptr;
    });
  }
  if (fresh >= AT_ONCE || (fresh > 0 && !waiting)) {
    fresh = 0;
    requestUpdate();
  }
}

void SleepPicturesActivity::loop() {
  if (finding && finding->done) {
    RenderLock lock;
    finding.reset();
    items.clear();
    for (auto& source : foundNow->found) items.push_back({std::move(source), nullptr, {}, false});
    foundNow.reset();
    sift();
    lock.unlock();
    requestUpdate();
  }
  takeSmall();
  askSmall();
  if (opening && opening->done) {
    RenderLock lock;
    opening.reset();
    trouble = largeNow->cover ? nullptr : "This picture cannot be shown";
    if (largeNow->cover) {
      large = largeNow->cover;
      odd = largeNow->odd;
      at = wanted;
      saved = false;
      view = View::Large;
    }
    largeNow.reset();
    lock.unlock();
    requestUpdate();
  }
  if (saving && saving->done) {
    const bool good = saving->good;
    if (good) {
      // Without these it would not be what is shown: the choice of sleep screen, its filter, and "keep the page".
      SETTINGS.sleepScreen = CrossPointSettings::SLEEP_SCREEN_MODE::CUSTOM;
      SETTINGS.sleepScreenCoverFilter = CrossPointSettings::SLEEP_SCREEN_COVER_FILTER::NO_FILTER;
      SETTINGS.quickResumeSleepScreen = CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_NEVER;
      SETTINGS.saveToFile();
    }
    RenderLock lock;
    saving.reset();
    trouble = good ? nullptr : "It could not be saved";
    if (good) {
      // Back to the same page by itself, with the picture marked; the first of the list is what the file is now.
      const Item& chosen = items[shown[at]];
      nowPath = chosen.source.path;
      for (Item& item : items)
        if (item.source.kind == Kind::Now && chosen.cover) item.cover = chosen.cover;
      saved = true;
      view = View::List;
      large.reset();
      LOG_INF("SLEEPPIC", "Kept, back to the list");
    }
    lock.unlock();
    requestUpdate();
  }
  if (opening && !slowOpening && millis() - openingSince > WORTH_SAYING) {
    slowOpening = true;
    requestUpdate();
  }
  if (view == View::Trying && millis() - tryingSince > LONGEST_TRY) tryIt(false);
  UiListActivity::loop();
}

// -------------------------------------------------------------------------------------------------------- the list

void SleepPicturesActivity::buildScreen(UiScreen& screen) {
  greycovers::clear();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  const auto& theme = screen.theme();
  auto& target = screen.target();
  auto text = theme.bodyText;
  text.maxLines = 1;
  text.align = fui::TextAlign::Center;
  const int16_t line = target.lineHeight(text.font);

  const fui::Rect tabs = screen.takeTop(static_cast<int16_t>(line + 12), 6);
  const int wide = (tabs.width - 28) / TAB_COUNT;
  for (int i = 0; i < TAB_COUNT; ++i) {
    const fui::Rect place{static_cast<int16_t>(tabs.x + 14 + i * wide), tabs.y, static_cast<int16_t>(wide), tabs.height};
    text.bold = i == tab;
    target.text(fui::Rect{place.x, static_cast<int16_t>(place.y + 2), place.width, line}, TABS[i], text);
    if (i == tab) target.fill(fui::Rect{static_cast<int16_t>(place.x + 16), static_cast<int16_t>(place.bottom() - 6), static_cast<int16_t>(place.width - 32), 3}, fui::Paint::solid(fui::Color::Black));
    screen.frame().hit(place, ACTION_TAB, static_cast<int16_t>(i), fui::InputTouch);
  }
  text.bold = false;

  const fui::Rect bar = screen.takeBottom(44, 0);
  target.fill(fui::Rect{bar.x, bar.y, bar.width, 1}, fui::Paint::solid(fui::Color::Black));
  const auto way = [&](const int from, const int width, const char* label, const int action) {
    const fui::Rect place{static_cast<int16_t>(bar.x + from), bar.y, static_cast<int16_t>(width), bar.height};
    target.text(fui::Rect{place.x, static_cast<int16_t>(place.y + (place.height - line) / 2), place.width, line}, label, text);
    if (action >= 0) screen.frame().hit(place, ACTION_BAR, static_cast<int16_t>(action), fui::InputTouch);
  };
  const int third = bar.width / 3;
  if (opening && slowOpening) {
    way(0, bar.width, "Opening the picture", -1);
  } else if (finding) {
    way(0, bar.width, "Looking for pictures", -1);
  } else if (trouble) {
    way(0, bar.width, trouble, -1);
  } else {
    char number[24];
    snprintf(number, sizeof(number), "%d / %d", page + 1, pages());
    way(saved ? 80 : third, saved ? bar.width - 160 : third, saved ? "Sleep screen saved" : number, -1);
    if (page > 0) way(0, third, "<", PREVIOUS_PAGE);
    if (page + 1 < pages()) way(third * 2, third, ">", NEXT_PAGE);
  }

  const fui::Rect body = screen.body();
  if (shown.empty()) {
    if (finding) return;
    text.maxLines = 3;
    const char* none = tab == 2 ? "No manga covers on the card" : tab == 1 ? "No book covers on the card" : "No pictures here yet. Put some in the folder wallpapers.";
    target.text(fui::Rect{static_cast<int16_t>(body.x + 40), static_cast<int16_t>(body.y + body.height / 3), static_cast<int16_t>(body.width - 80), static_cast<int16_t>(line * 3)}, none, text);
    return;
  }
  fui::CoverGridProps grid;
  grid.columns = COLUMNS;
  grid.gap = 16;
  grid.titleText = theme.smallText;
  grid.labelGap = 0;
  grid.labelHeight = 0;
  grid.coverSize = {WIDTH, HEIGHT};
  grid.rowHeight = HEIGHT;
  const int rows = std::max(1, (body.height + 6) / (HEIGHT + 6));
  grid.rowGap = static_cast<int16_t>(rows > 1 ? std::min(14, (body.height - rows * HEIGHT) / (rows - 1)) : 0);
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
    auto* self = static_cast<SleepPicturesActivity*>(user);
    const Item& item = self->items[self->shown[index]];
    if (item.cover) greycovers::place(self->renderer, item.cover, rect.x, rect.y);
    self->renderer.drawRect(rect.x - 1, rect.y - 1, rect.width + 2, rect.height + 2);
    if ((item.source.kind == Kind::Now || item.source.path == self->nowPath) && SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::CUSTOM) {
      auto style = refreshSharedUiThemeTokens(self->uiTarget).smallText;
      style.maxLines = 1;
      style.bold = true;
      style.align = fui::TextAlign::Center;
      style.color = fui::Color::White;
      const int16_t high = to.lineHeight(style.font);
      const fui::Rect badge{rect.x, static_cast<int16_t>(rect.bottom() - high - 6), rect.width, static_cast<int16_t>(high + 6)};
      if (item.cover) greycovers::spare(badge.x, badge.y, badge.width, badge.height);
      to.fill(badge, fui::Paint::solid(fui::Color::Black));
      to.text(fui::Rect{badge.x, static_cast<int16_t>(badge.y + 3), badge.width, high}, "Now", style);
    }
    return true;
  };
  fui::coverGrid(screen.frame(), fui::Rect{static_cast<int16_t>(body.x + 53), body.y, static_cast<int16_t>(body.width - 106), body.height}, grid);
}

void SleepPicturesActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount() || !items[shown[index]].cover) return;
  app.clearTapFlash();
  open(index, false);
}

void SleepPicturesActivity::turn(const int by) {
  const int to = std::clamp(page + by, 0, pages() - 1);
  if (to == page) return;
  {
    RenderLock lock;
    page = to;
    saved = false;
    fresh = 0;
    trouble = nullptr;
  }
  requestUpdate();
}

void SleepPicturesActivity::barAction(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<SleepPicturesActivity*>(user);
  self->app.clearTapFlash();
  self->turn(event.value == NEXT_PAGE ? 1 : -1);
}

void SleepPicturesActivity::tabAction(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<SleepPicturesActivity*>(user);
  self->app.clearTapFlash();
  self->choose(event.value);
}

// --------------------------------------------------------------------------------------------------- the large picture

void SleepPicturesActivity::open(const int index, const bool wholePicture) {
  if (opening || saving || index < 0 || index >= listCount()) return;
  {
    RenderLock lock;
    wanted = index;
    slowOpening = false;
    openingSince = millis();
    whole = wholePicture;
    trouble = nullptr;
    largeNow = std::make_shared<Answer>();
    opening = worker::ask([answer = largeNow, source = items[shown[index]].source, wholePicture](worker::Ticket& ticket) {
      if (!ticket.stop) answer->cover = sleeppictures::large(source, wholePicture, answer->odd);
      return answer->cover != nullptr;
    });
  }
}

void SleepPicturesActivity::tryIt(const bool on) {
  {
    RenderLock lock;
    view = on ? View::Trying : View::Large;
  }
  if (on) {
    tryingSince = millis();
    lightAgain = Frontlight.isOn();  // asleep there is none
    if (lightAgain) Frontlight.setOn(false);
  } else {
    if (lightAgain) Frontlight.setOn(true);
    lightAgain = false;
  }
  LOG_INF("SLEEPPIC", "%s, light %s", on ? "Trying" : "Back", Frontlight.isOn() ? "on" : "off");
  requestUpdate();
}

void SleepPicturesActivity::keep() {
  if (saving || !large) return;
  RenderLock lock;
  trouble = nullptr;
  saving = worker::ask([picture = large](worker::Ticket&) { return sleeppictures::use(*picture); });
}

void SleepPicturesActivity::button(const int x, const int width, const char* label, const bool filled) const {
  constexpr int Y = BAR_Y + 13, H = 50;
  if (filled)
    renderer.fillRoundedRect(x, Y, width, H, 14, Color::Black);
  else
    renderer.drawRoundedRect(x, Y, width, H, 2, 14, true);
  const int w = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, x + (width - w) / 2, Y + (H - renderer.getLineHeight(UI_12_FONT_ID)) / 2, label, !filled, EpdFontFamily::BOLD);
}

void SleepPicturesActivity::drawBar() const {
  renderer.fillRect(0, BAR_Y, sleeppictures::WIDTH, sleeppictures::HEIGHT - BAR_Y, false);
  renderer.fillRect(0, BAR_Y, sleeppictures::WIDTH, 2);
  const char* say = opening && slowOpening ? "Opening the picture" : trouble;
  if (say) {
    renderer.drawCenteredText(UI_12_FONT_ID, BAR_Y + 38 - renderer.getLineHeight(UI_12_FONT_ID) / 2, say, true, EpdFontFamily::BOLD);
    return;
  }
  if (odd) {
    button(16, 136, whole ? "Fill" : "Whole", false);
    button(164, 136, "Try it", false);
    button(312, 152, "Use this", true);
  } else {
    button(16, 216, "Try it", false);
    button(248, 216, "Use this", true);
  }
}

void SleepPicturesActivity::tapped(const int x, const int y) {
  if (view == View::Trying) return tryIt(false);
  if (opening || saving) return;
  if (trouble) {
    {
      RenderLock lock;
      trouble = nullptr;
    }
    return requestUpdate();
  }
  if (y < BAR_Y) return tryIt(true);
  if (odd && x < 158) return open(at, !whole);
  if (x < (odd ? 306 : 240)) return tryIt(true);
  keep();
}

bool SleepPicturesActivity::handleCustomInput() {
  using Swipe = MappedInputManager::SwipeDir;
  using Button = MappedInputManager::Button;
  const auto swipe = mappedInput.wasSwipe();
  const bool swiped = !mappedInput.wasBackGesture() && swipe != Swipe::None;
  const int by = (swiped && (swipe == Swipe::Up || swipe == Swipe::Left)) || mappedInput.wasPressed(Button::NavNext)            ? 1
                 : (swiped && (swipe == Swipe::Down || swipe == Swipe::Right)) || mappedInput.wasPressed(Button::NavPrevious) ? -1
                                                                                                                              : 0;
  if (view == View::List) {
    if (opening) return !mappedInput.wasReleased(Button::Back);  // it is there in a moment
    if (by == 0) return false;
    turn(by);
    return true;
  }
  int x, y;
  if (mappedInput.wasReleased(Button::Back)) {
    if (view == View::Trying) {
      tryIt(false);
    } else if (!opening && !saving) {
      {
        RenderLock lock;
        view = View::List;
        large.reset();
        trouble = nullptr;
      }
      requestUpdate();
    }
  } else if (by != 0) {
    if (view == View::Trying) tryIt(false);
    else open(at + by, false);
  } else if (mappedInput.wasScreenTapped(x, y)) {
    tapped(x, y);
  }
  return true;
}

bool SleepPicturesActivity::handleButtons() {
  if (!mappedInput.wasReleased(MappedInputManager::Button::Back)) return false;
  finish();
  return true;
}

void SleepPicturesActivity::render(RenderLock&&) {
  if (view == View::List) {
    drawList();
    const int from = page * perPage, to = std::min(from + perPage, listCount());
    const bool ready = !finding && std::all_of(shown.begin() + from, shown.begin() + to, [&](const int i) { return items[i].cover != nullptr; });
    // Black and white dots while pictures are still coming, the greys when the page is complete.
    if (!ready || !greycovers::show(renderer)) renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }
  greycovers::clear();
  renderer.clearScreen();
  greycovers::place(renderer, large, 0, 0);
  if (view == View::Large) {
    greycovers::spare(0, BAR_Y, sleeppictures::WIDTH, sleeppictures::HEIGHT - BAR_Y);
    drawBar();  // always with the whole page: a quick refresh of the bar alone leaves the old buttons behind the words
  }
  if (!greycovers::show(renderer)) renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}
