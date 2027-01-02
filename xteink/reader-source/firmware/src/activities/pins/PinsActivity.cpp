#include "PinsActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/sleeppic/SleepPictures.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;
namespace worker = manga::worker;

namespace {
constexpr int AT_ONCE = 3;  // the page is drawn again after so many new pictures, or when the last one came
constexpr unsigned long WORTH_SAYING = 900;
}  // namespace

void PinsActivity::onEnter() {
  {
    RenderLock lock;
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  UiListActivity::onEnter();
  app.on(ACTION_BAR, &PinsActivity::barAction, this);
  if (items.empty()) ask();
}

void PinsActivity::onExit() {
  for (const auto& ticket : {asking, pressing, opening, working})
    if (ticket) ticket->stop = true;
  greycovers::clear();
  UiListActivity::onExit();
}

// -------------------------------------------------------------------------------------------------------- the board

void PinsActivity::fill(std::vector<pins::Pin> from) {
  items.clear();
  for (auto& pin : from) items.push_back({std::move(pin), nullptr, false});
  page = fresh = 0;
}

void PinsActivity::ask() {
  if (asking) return;
  if (!worker::online()) {
    // What was there the last time is better than nothing, and needs no network.
    auto before = pins::kept(board.feed);
    if (!before.empty()) {
      RenderLock lock;
      fill(std::move(before));
      old = true;
      lock.unlock();
      return requestUpdate();
    }
    if (wifiAsked) {
      RenderLock lock;
      why = "There is no Wi-Fi.";
      lock.unlock();
      return requestUpdate();
    }
    wifiAsked = true;
    auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
    if (!wifi) return;
    startActivityForResult(std::move(wifi), [this](const ActivityResult&) {
      ask();
      requestUpdate();
    });
    return;
  }
  {
    RenderLock lock;
    why.clear();
    wifiAsked = false;
    answer = std::make_shared<Answer>();
    asking = worker::ask([answer = answer, feed = board.feed](worker::Ticket&) { return pins::load(feed, answer->pins, answer->why); });
  }
  requestUpdate();
}

void PinsActivity::takeSmall() {
  if (!pressing || !pressing->done) return;
  RenderLock lock;
  const bool stopped = pressing->stop;
  pressing.reset();
  const int index = pressed;
  pressed = -1;
  if (index >= 0 && index < listCount() && !stopped) {
    items[index].cover = smallNow->cover;
    items[index].failed = !smallNow->cover;
    // Every drawing flashes the panel, so what comes for the next page is no reason for one.
    if (index >= page * perPage && index < (page + 1) * perPage) ++fresh;
  }
  smallNow.reset();
}

// Those of the page that is shown, and then those of the next one. Only the pages around it stay in memory.
void PinsActivity::askSmall() {
  if (asking || opening || working || large) return;
  const int from = page * perPage, to = std::min(from + perPage, listCount()), ahead = std::min(to + perPage, listCount());
  int next = -1;
  for (int i = from; i < ahead && next < 0; ++i)
    if (!items[i].cover && !items[i].failed) next = i;
  const bool waiting = (next >= 0 && next < to) || (pressed >= from && pressed < to);
  if (!pressing && next >= 0) {
    RenderLock lock;
    for (int i = 0; i < listCount(); ++i)
      if (i < from - perPage || i >= ahead) items[i].cover.reset();
    pressed = next;
    smallNow = std::make_shared<Answer>();
    pressing = worker::ask([answer = smallNow, pin = items[next].pin](worker::Ticket& ticket) {
      if (!ticket.stop) answer->cover = pins::small(pin, WIDTH, HEIGHT, ticket.stop);
      return answer->cover != nullptr;
    });
  }
  if (fresh >= AT_ONCE || (fresh > 0 && !waiting)) {
    fresh = 0;
    requestUpdate();
  }
}

void PinsActivity::loop() {
  if (asking && asking->done) {
    const bool good = asking->good;
    RenderLock lock;
    asking.reset();
    if (good) {
      fill(std::move(answer->pins));
      old = false;
    } else {
      why = answer->why.empty() ? "That did not work." : answer->why;
    }
    answer.reset();
    lock.unlock();
    if (good) pins::add(board);
    requestUpdate();
  }
  takeSmall();
  askSmall();
  if (opening && opening->done) {
    RenderLock lock;
    opening.reset();
    say = largeNow->cover ? nullptr : "This picture did not come";
    if (largeNow->cover) {
      large = largeNow->cover;
      odd = largeNow->odd;
      kept = largeNow->kept;
      at = wanted;
      page = at / perPage;
    }
    largeNow.reset();
    lock.unlock();
    requestUpdate();
  }
  if (opening && !slowOpening && millis() - openingSince > WORTH_SAYING) {
    slowOpening = true;
    requestUpdate();
  }
  if (working && working->done) {
    const bool good = working->good;
    if (good && sleeping) {
      // Without these it would not be what is shown: the choice of sleep screen, its filter, and "keep the page".
      SETTINGS.sleepScreen = CrossPointSettings::SLEEP_SCREEN_MODE::CUSTOM;
      SETTINGS.sleepScreenCoverFilter = CrossPointSettings::SLEEP_SCREEN_COVER_FILTER::NO_FILTER;
      SETTINGS.quickResumeSleepScreen = CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_NEVER;
      SETTINGS.saveToFile();
      LOG_INF("PINS", "The sleep screen is this pin now");
    }
    RenderLock lock;
    working.reset();
    if (good && !sleeping) kept = true;
    say = !good ? "It could not be saved" : sleeping ? "This is your sleep picture now" : nullptr;
    lock.unlock();
    requestUpdate();
  }
  UiListActivity::loop();
}

void PinsActivity::buildScreen(UiScreen& screen) {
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

  const fui::Rect bottom = screen.takeBottom(44, 0);
  target.fill(fui::Rect{bottom.x, bottom.y, bottom.width, 1}, fui::Paint::solid(fui::Color::Black));
  const auto way = [&](const int from, const int width, const char* label, const int action) {
    const fui::Rect place{static_cast<int16_t>(bottom.x + from), bottom.y, static_cast<int16_t>(width), bottom.height};
    target.text(fui::Rect{place.x, static_cast<int16_t>(place.y + (place.height - line) / 2), place.width, line}, label, text);
    if (action >= 0) screen.frame().hit(place, ACTION_BAR, static_cast<int16_t>(action), fui::InputTouch);
  };
  const int third = bottom.width / 3;
  if (opening && slowOpening) {
    way(0, bottom.width, "Getting the picture", -1);
  } else if (say) {
    way(0, bottom.width, say, -1);
  } else if (!items.empty()) {
    char number[40];
    snprintf(number, sizeof(number), old ? "%d / %d, kept" : "%d / %d", page + 1, pages());
    way(third, third, number, -1);
    if (page > 0) way(0, third, "<", PREVIOUS_PAGE);
    if (page + 1 < pages()) way(third * 2, third, ">", NEXT_PAGE);
  }

  const fui::Rect body = screen.body();
  if (items.empty()) {
    text.maxLines = 4;
    const std::string words = asking ? "Getting the pins" : why.empty() ? "" : why + " Tap to try again.";
    target.text(fui::Rect{static_cast<int16_t>(body.x + 40), static_cast<int16_t>(body.y + body.height / 3), static_cast<int16_t>(body.width - 80), static_cast<int16_t>(line * 4)}, words.c_str(), text);
    if (!asking) screen.frame().hit(body, ACTION_BAR, AGAIN, fui::InputTouch);
    return;
  }
  fui::CoverGridProps grid;
  grid.columns = COLUMNS;
  grid.gap = 14;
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
    auto* self = static_cast<PinsActivity*>(user);
    const Item& item = self->items[index];
    if (item.cover) {
      greycovers::place(self->renderer, item.cover, rect.x, rect.y);
    } else {
      // Its words take the place of a picture that is not there yet.
      to.fill(rect, fui::Paint::solid(fui::Color::White));
      int y = rect.y + 10;
      const std::string& words = item.pin.title.empty() && item.failed ? std::string("No picture") : item.pin.title;
      for (const auto& row : self->renderer.wrappedText(SMALL_FONT_ID, words.c_str(), rect.width - 16, 5)) {
        self->renderer.drawText(SMALL_FONT_ID, rect.x + 8, y, row.c_str());
        y += self->renderer.getLineHeight(SMALL_FONT_ID);
      }
    }
    self->renderer.drawRect(rect.x - 1, rect.y - 1, rect.width + 2, rect.height + 2);
    return true;
  };
  const int wide = COLUMNS * WIDTH + (COLUMNS - 1) * grid.gap;
  fui::coverGrid(screen.frame(), fui::Rect{static_cast<int16_t>(body.x + (body.width - wide) / 2), body.y, static_cast<int16_t>(wide), body.height}, grid);
}

void PinsActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount() || asking) return;
  app.clearTapFlash();
  bar = true;
  open(index, true);
}

void PinsActivity::turn(const int by) {
  const int to = std::clamp(page + by, 0, pages() - 1);
  if (to == page) return;
  {
    RenderLock lock;
    page = to;
    fresh = 0;
    say = nullptr;
  }
  requestUpdate();
}

void PinsActivity::barAction(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<PinsActivity*>(user);
  self->app.clearTapFlash();
  if (event.value == AGAIN) return self->ask();
  self->turn(event.value == NEXT_PAGE ? 1 : -1);
}

// --------------------------------------------------------------------------------------------------- the large picture

void PinsActivity::open(const int index, const bool wholePicture) {
  if (opening || working || index < 0 || index >= listCount()) return;
  if (pressing) pressing->stop = true;  // the large one comes first
  RenderLock lock;
  wanted = index;
  slowOpening = false;
  openingSince = millis();
  whole = wholePicture;
  say = nullptr;
  largeNow = std::make_shared<Answer>();
  opening = worker::ask([answer = largeNow, pin = items[index].pin, wholePicture](worker::Ticket& ticket) {
    if (ticket.stop) return false;
    const std::string path = pins::large(pin);
    if (path.empty()) return false;
    answer->cover = sleeppictures::large({sleeppictures::Kind::Picture, path, false}, wholePicture, answer->odd);
    answer->kept = pins::saved(pin);
    return answer->cover != nullptr;
  });
}

void PinsActivity::keep(const bool asSleepScreen) {
  if (working || !large) return;
  RenderLock lock;
  sleeping = asSleepScreen;
  say = nullptr;
  working = worker::ask([picture = large, pin = items[at].pin, asSleepScreen](worker::Ticket&) {
    return asSleepScreen ? sleeppictures::use(*picture) : pins::save(pin);
  });
}

void PinsActivity::button(const int x, const int width, const char* label, const bool filled) const {
  constexpr int Y = BAR_Y + 13, H = 50;
  if (filled)
    renderer.fillRoundedRect(x, Y, width, H, 14, Color::Black);
  else
    renderer.drawRoundedRect(x, Y, width, H, 2, 14, true);
  const int w = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, x + (width - w) / 2, Y + (H - renderer.getLineHeight(UI_12_FONT_ID)) / 2, label, !filled, EpdFontFamily::BOLD);
}

void PinsActivity::drawBar() const {
  renderer.fillRect(0, BAR_Y, sleeppictures::WIDTH, sleeppictures::HEIGHT - BAR_Y, false);
  renderer.fillRect(0, BAR_Y, sleeppictures::WIDTH, 2);
  const char* words = opening && slowOpening ? "Getting the picture" : say;
  if (words) {
    renderer.drawCenteredText(UI_12_FONT_ID, BAR_Y + 38 - renderer.getLineHeight(UI_12_FONT_ID) / 2, words, true, EpdFontFamily::BOLD);
    return;
  }
  if (odd) button(16, 120, whole ? "Fill" : "Whole", false);
  button(odd ? 148 : 16, odd ? 130 : 216, kept ? "Saved" : "Save", false);
  button(odd ? 290 : 248, odd ? 174 : 216, "Sleep picture", true);
}

void PinsActivity::tapped(const int x, const int y) {
  if (opening || working) return;
  if (say || !bar || y < BAR_Y) {
    // A tap on the picture takes the buttons away, and the next one brings them back.
    {
      RenderLock lock;
      if (!say) bar = !bar;
      say = nullptr;
    }
    return requestUpdate();
  }
  if (odd && x < 142) return open(at, !whole);
  if (x < (odd ? 284 : 240)) {
    if (!kept) keep(false);
    return;
  }
  keep(true);
}

bool PinsActivity::handleCustomInput() {
  using Swipe = MappedInputManager::SwipeDir;
  using Button = MappedInputManager::Button;
  const auto swipe = mappedInput.wasSwipe();
  const bool swiped = !mappedInput.wasBackGesture() && swipe != Swipe::None;
  const int by = (swiped && (swipe == Swipe::Up || swipe == Swipe::Left)) || mappedInput.wasPressed(Button::NavNext)            ? 1
                 : (swiped && (swipe == Swipe::Down || swipe == Swipe::Right)) || mappedInput.wasPressed(Button::NavPrevious) ? -1
                                                                                                                              : 0;
  if (!large) {
    if (opening) return !mappedInput.wasReleased(Button::Back);  // it is there in a moment
    if (by == 0) return false;
    turn(by);
    return true;
  }
  int x, y;
  if (mappedInput.wasReleased(Button::Back)) {
    if (!working) {
      {
        RenderLock lock;
        if (opening) opening->stop = true;
        opening.reset();
        largeNow.reset();
        large.reset();
        say = nullptr;
        fresh = 0;
      }
      requestUpdate();
    }
  } else if (by != 0) {
    open(at + by, true);
  } else if (mappedInput.wasScreenTapped(x, y)) {
    tapped(x, y);
  }
  return true;
}

bool PinsActivity::handleButtons() {
  if (!mappedInput.wasReleased(MappedInputManager::Button::Back)) return false;
  finish();
  return true;
}

void PinsActivity::render(RenderLock&&) {
  if (!large) {
    drawList();
    const int from = page * perPage, to = std::min(from + perPage, listCount());
    const bool ready = !asking && std::all_of(items.begin() + std::min(from, to), items.begin() + to, [](const Item& i) { return i.cover || i.failed; });
    // Black and white dots while pictures are still coming, the greys when the page is complete.
    if (!ready || !greycovers::show(renderer)) renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }
  greycovers::clear();
  renderer.clearScreen();
  greycovers::place(renderer, large, 0, 0);
  if (bar || say) {
    greycovers::spare(0, BAR_Y, sleeppictures::WIDTH, sleeppictures::HEIGHT - BAR_Y);
    drawBar();
  }
  if (!greycovers::show(renderer)) renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}
