#include "CoverGridHomeUi.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "ClockDigits.h"
#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "SoftInk.h"
#include "UITheme.h"
#include "icons/blocks.h"
#include "icons/book.h"
#include "icons/folder.h"
#include "icons/library.h"
#include "icons/manga.h"
#include "icons/settings2.h"
#include "icons/transfer.h"
#include "icons/apps.h"
#include "icons/cards.h"
#include "icons/wordle.h"
#include "icons/words.h"
#include "fontIds.h"
#include "util/BookPace.h"
#include "util/BookProgress.h"
#include "util/ReadingDays.h"
#include "util/SunTimes.h"

namespace fui = freeink::ui;
namespace {
constexpr fui::ActionId SELECT = 1;
// Grid cell padding around each cover; also feeds the screen's horizontal
// inset so the cover columns land on the header chrome's inset line.
constexpr int16_t COVER_CELL_INSET = 6;
constexpr int COVER_ROW_EXTRA_HEIGHT = 8;
// The slot height from the last Home visit, so the first draw of the next one
// already has the cover paths instead of drawing twice.
int rememberedThumbHeight = 0;
int rememberedBarThumbHeight[2] = {0, 0};  // on the Bookshelf, on the Desk
// Ways between the two pages; far above any book or menu number.
constexpr int GO_DESK = 1000;
constexpr int GO_SHELF = 1001;

// The part of a bar that is still to come.
void restOfBar(GfxRenderer& renderer, fui::DrawTarget& target, const fui::Rect rect) {
  if (softink::on())
    softink::fill(renderer, rect.x, rect.y, rect.width, rect.height, softink::GREY);
  else
    target.fill(rect, fui::Paint::dither(fui::Color::LightGray));
}

struct tm localNow(bool& known) {
  struct tm now{};
  known = halClock.localTime(now) && now.tm_year >= 125;
  return now;
}
}  // namespace

CoverGridHomeUi::CoverGridHomeUi(GfxRenderer& renderer)
    : UiAppHost(renderer), coverCache(renderer), renderer(renderer) {}

void CoverGridHomeUi::begin(const std::vector<RecentBook>& recent, const SlotTab slot, bool continuing) {
  books = &recent;
  slotTab = slot;
  hasContinueReading = continuing;
  resetUi();
  app.on(SELECT, &CoverGridHomeUi::onAction, this);
  app.setScreen(&CoverGridHomeUi::screenFn, this);
  thumbHeight = rememberedThumbHeight;
  barThumbHeight = rememberedBarThumbHeight[onDesk()];
  refreshCoverPaths();
  loadProgress();
  progress = hasContinueReading && !books->empty() ? bookProgress[0] : -1;
  doneText.clear();
  if (progress >= 0) {
    const std::string left = bookpace::timeLeft(books->front().path, progress, doneText);
    snprintf(progressText, sizeof(progressText), left.empty() ? "%d%%" : "%d%%, %s", progress, left.c_str());
  }
}

void CoverGridHomeUi::loadProgress() {
  bookProgress.fill(-1);
  for (size_t i = 0; first + i < books->size() && i < bookProgress.size(); ++i)
    bookProgress[i] = static_cast<int8_t>(loadBookProgressCached((*books)[first + i].path));
}

void CoverGridHomeUi::refreshCoverPaths() {
  // Do not drop every snapshot here. HomeCoverCache::paint() redraws a slot only
  // when its path, file size, rectangle, orientation or night mode changed, so
  // unchanged covers stay cached across redraws and across visits to Home.
  for (size_t i = 0; i < MAX_BOOKS; ++i) refreshCoverPath(i);
  coverPaths[BAR_COVER] = barThumbHeight > 0 && !books->empty()
                              ? HomeCoverCache::pathFor(books->front().coverBmpPath, barThumbWidthFor(), barThumbHeight)
                              : std::string();
}

void CoverGridHomeUi::refreshCoverPath(size_t index) {
  if (index >= MAX_BOOKS) return;
  const size_t book = first + index;
  coverPaths[index] = thumbHeight > 0 && book < books->size()
                          ? HomeCoverCache::pathFor((*books)[book].coverBmpPath, thumbWidthFor(), thumbHeight)
                          : std::string();
}

int CoverGridHomeUi::thumbHeightFor() const { return thumbHeight > 0 ? thumbHeight : THUMB_HEIGHT; }

bool CoverGridHomeUi::takeThumbHeightChanged() { return std::exchange(thumbHeightChanged, false); }

void CoverGridHomeUi::noteThumbHeight(int slotHeight) {
  // One shared height for every slot (hero and grid covers are the same size).
  const int height = std::max(1, slotHeight);
  if (thumbHeight != height) {
    thumbHeight = height;
    rememberedThumbHeight = height;
    thumbHeightChanged = true;
    refreshCoverPaths();
  }
}

void CoverGridHomeUi::noteBarThumbHeight(int slotHeight) {
  const int height = std::max(1, slotHeight);
  if (barThumbHeight == height) return;
  barThumbHeight = rememberedBarThumbHeight[onDesk()] = height;
  thumbHeightChanged = true;
  refreshCoverPaths();
}

void CoverGridHomeUi::onAction(const fui::ActionEvent& event, void* user) {
  auto& self = *static_cast<CoverGridHomeUi*>(user);
  self.app.clearTapFlash();
  if (event.longPress)
    self.held = event.value < static_cast<int>(self.books->size()) ? event.value : -1;
  else if (event.value == GO_DESK || event.value == GO_SHELF)
    self.showDesk(event.value == GO_DESK);
  else
    self.pending = event.value;
}

bool CoverGridHomeUi::onDesk() const { return desk && renderer.getScreenWidth() <= renderer.getScreenHeight(); }

bool CoverGridHomeUi::showDesk(const bool wanted) {
  if (desk == wanted) return false;
  desk = wanted;
  if (std::exchange(first, 0) != 0) loadProgress();
  pageChanged = true;
  barThumbHeight = rememberedBarThumbHeight[onDesk()];
  refreshCoverPaths();
  return true;
}

bool CoverGridHomeUi::showPageOf(const int book) {
  const int page = book / MAX_BOOKS * MAX_BOOKS;
  if (onDesk() || book < 0 || book >= static_cast<int>(books->size()) || page == first) return false;
  first = page;
  loadProgress();
  refreshCoverPaths();
  return true;
}

bool CoverGridHomeUi::turn(const int way) {
  if (renderer.getScreenWidth() > renderer.getScreenHeight()) return false;
  if (desk) return way > 0 && showDesk(false);
  if (way < 0 && first == 0) return showDesk(true);
  if (!showPageOf(first + way * MAX_BOOKS)) return false;
  pageChanged = true;
  return true;
}

bool CoverGridHomeUi::takePageChanged() { return std::exchange(pageChanged, false); }

bool CoverGridHomeUi::clockMoved() {
  if (!onDesk() || shownMinute < 0) return false;
  bool known;
  const auto now = localNow(known);
  const int minute = now.tm_hour * 60 + now.tm_min;
  if (!known || minute == shownMinute || minute == askedMinute) return false;
  askedMinute = minute;
  return true;
}

int CoverGridHomeUi::selectedAction(const MappedInputManager& input) {
  pending = held = -1;
  const auto touch = routeTouch(input, /*withLongPress=*/true);
  return touch.snap.touchReleased ? pending : -1;
}

void CoverGridHomeUi::screenFn(UiScreen& screen, void* user) { static_cast<CoverGridHomeUi*>(user)->draw(screen); }

void CoverGridHomeUi::draw(UiScreen& screen) {
  greycovers::clear();
  const auto& theme = screen.theme();
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true);
  // Sides clear the rounded corners like the header, so the grid lines up under it.
  const int corner = BoardConfig::ACTIVE.cornerRadius;
  const auto left = static_cast<int16_t>(std::max(safe.x, corner));
  const auto right = static_cast<int16_t>(std::max(renderer.getScreenWidth() - safe.x - safe.width, corner));
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(safe.y), right,
                                                static_cast<int16_t>(renderer.getScreenHeight() - safe.y - safe.height),
                                                left});
  // Horizontal inset sized so the outer cover columns (content x plus the
  // grid's cell inset) sit on the theme's side-padding line: the heading and
  // tabs then align with the clock and battery, which tuck a few px further
  // in (headerStatusInset's optical bias).
  const int16_t hInset = std::max<int16_t>(
      0, static_cast<int16_t>(UITheme::getInstance().getMetrics().headerSidePadding - COVER_CELL_INSET - left));
  // Drop the status band, hero, and grid down: touch boards get a full step
  // (no button-hint band to fit), button boards a modest nudge. The tabs stay
  // put (bottom-anchored below).
  const int16_t topInset =
      BoardConfig::hasTouch() ? static_cast<int16_t>(theme.spaceLg) : static_cast<int16_t>(theme.spaceSm + 4);
  screen.insetContent(fui::Insets{topInset, hInset, theme.spaceSm, hInset});
  const bool landscape = renderer.getScreenWidth() > renderer.getScreenHeight();
  // Reserve the band's slot in the flow (its content draws at a fixed screen
  // position in drawHeaderBand); the slot doubles as padding above the heading.
  screen.takeTop(UITheme::getInstance().getMetrics().batteryBarHeight, theme.spaceSm);
  if (!landscape) {
    if (desk)
      drawDesk(screen);
    else
      drawShelf(screen);
    drawHeaderBand();
    return;
  }
  // Lying down everything is one page.
  if (std::exchange(first, 0) != 0) refreshCoverPaths();
  // Button boards run tighter above the tabs to make room for the top step.
  const int16_t tabGap = BoardConfig::hasTouch() ? theme.spaceSm : static_cast<int16_t>(4);
  const auto& board = BoardConfig::ACTIVE;
  auto tabRect = screen.takeBottom(UITheme::getInstance().getMetrics().coverGridTabBarHeight, tabGap);
  // The board's tab height sits at the bottom of the theme's slot, then its
  // offset lower; the slot itself is unchanged, so the grid keeps its size.
  const auto tabHeight = static_cast<int16_t>(tabRect.height * board.tabBarHeightPct / 100);
  tabRect.y = static_cast<int16_t>(tabRect.y + tabRect.height - tabHeight + board.tabBarOffsetY);
  tabRect.height = tabHeight;
  // The board's share of the row the tabs spread across, centered.
  const auto fitTabWidth = [&board](fui::Rect rect) {
    const auto width = static_cast<int16_t>(rect.width * board.tabBarWidthPct / 100);
    rect.x = static_cast<int16_t>(rect.x + (rect.width - width) / 2);
    rect.width = width;
    return rect;
  };
  if (books->empty()) {
    drawTabs(screen, fitTabWidth(tabRect.inset(fui::Insets{0, COVER_CELL_INSET, 0, COVER_CELL_INSET})));
    drawEmpty(screen);
    drawHeaderBand();
    return;
  }
  // Hero cover matches the grid covers: the body splits into three equal
  // cover rows (hero + two grid rows), so the featured section is one row
  // tall and every cover on screen shares one size. The metadata floor still
  // applies when the rows would be too short for the hero's text lines.
  const fui::Rect body = screen.body();
  const int rowGap = std::max<int>(4, body.width / 100);
  grid.gap = grid.rowGap = rowGap;
  const int coverRowHeight = std::max(1, (body.height - theme.spaceSm - 2 * rowGap) / 3 + COVER_ROW_EXTRA_HEIGHT);
  const int16_t featuredHeight = std::min<int>(
      body.height, std::max<int>(coverRowHeight, screen.target().lineHeight(theme.bodyText.font) * (landscape ? 1 : 2) +
                                                     screen.target().lineHeight(theme.smallText.font) * 2 + 32));
  drawCurrent(screen, screen.takeTop(featuredHeight, theme.spaceSm), coverRowHeight);
  drawGrid(screen);
  tabRect.x = gridBounds.x + grid.cellInset.left;
  tabRect.width = gridBounds.width - grid.cellInset.left - grid.cellInset.right;
  drawTabs(screen, fitTabWidth(tabRect));
  drawHeaderBand();
}

void CoverGridHomeUi::drawHeaderBand() {
  // The stock full-width band at the theme's topPadding, exactly like every
  // pushed screen's header: the battery/clock hold one position across the
  // whole UI, and the grid is widened to meet them (see the hInset above).
  const ThemeMetrics& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.batteryBarHeight}, nullptr);
}

// The upright home screen, laid out like the reader's first software: a heading with the ways
// out of here, six covers with their titles, and the current book in a bar at the bottom.
void CoverGridHomeUi::drawShelf(UiScreen& screen) {
  const auto& theme = screen.theme();
  drawShelfHeading(screen);
  if (books->empty()) {
    drawEmpty(screen);
    return;
  }
  drawShelfBar(screen);

  const fui::Rect body = screen.body();
  grid = fui::CoverGridProps{};
  grid.columns = GRID_COLUMNS;
  grid.gap = 4;
  grid.rowGap = theme.spaceSm;
  grid.labelGap = 6;
  grid.titleText = theme.smallText;
  grid.titleText.maxLines = 1;
  grid.labelAlign = fui::TextAlign::Left;
  grid.labelFollowsCover = true;
  grid.cellInset = fui::Insets{0, COVER_CELL_INSET, 0, COVER_CELL_INSET};
  // Always sized for a full shelf, so the covers do not change size with the number of books.
  if (!fui::fitCoverGrid(body, MAX_BOOKS, screen.target().lineHeight(grid.titleText.font), THUMB_HEIGHT, grid)) return;
  noteThumbHeight(grid.coverSize.height);
  if (books->size() > MAX_BOOKS) drawPageDots(body);
  grid.count = std::min<size_t>(books->size() - first, MAX_BOOKS);
  grid.columnLayout = fui::CoverGridColumnLayout::SpaceBetween;
  grid.action = SELECT;
  grid.inputMask = fui::InputTouch | fui::InputLongPress;
  // The first book is where the keys start; a ring around it all the time would only be in the way.
  grid.selectedIndex = selected > first && selected < first + static_cast<int>(grid.count) ? selected - first : -1;
  grid.selectionIndicator = fui::CoverGridSelectionIndicator::CoverFrame;
  grid.selectedCoverFrameGap = 5;
  grid.selectedCoverFrameWidth = 4;
  grid.cellStyles = theme.listRow;
  grid.cellStyles.selected.border = fui::Paint::solid(fui::Color::Black);
  grid.cellStyles.active = grid.cellStyles.selected;
  grid.scrollIndicator = false;
  grid.itemProviderUserData = this;
  grid.itemProvider = [](uint16_t index, void* user) {
    const auto& self = *static_cast<CoverGridHomeUi*>(user);
    return fui::coverGridItem((*self.books)[self.first + index].title.c_str(), self.first + index);
  };
  grid.coverPainterUserData = this;
  grid.coverPainter = [](fui::DrawTarget& target, fui::Rect cover, const fui::CoverGridItem&, uint16_t index,
                         void* user) {
    auto& self = *static_cast<CoverGridHomeUi*>(user);
    const bool drawn = self.paintFramedCover(target, cover, index);
    const int percent = self.bookProgress[index];
    if (percent > 0) {
      char text[8];
      snprintf(text, sizeof(text), "%d%%", percent);
      auto style = self.grid.titleText;
      style.bold = true;
      style.align = fui::TextAlign::Center;
      style.color = fui::Color::White;
      const auto size = target.measureText(style.font, text, style);
      const int16_t height = target.lineHeight(style.font);
      const auto width = static_cast<int16_t>(size.width + 12);
      const fui::Rect badge{static_cast<int16_t>(cover.right() - width), cover.y, width, height};
      greycovers::spare(badge.x, badge.y, badge.width, badge.height);
      target.fill(badge, fui::Paint::solid(fui::Color::Black));
      target.text(badge, text, style);
    }
    return drawn;
  };
  fui::coverGrid(screen.frame(), body, grid);
}

void CoverGridHomeUi::drawPageDots(const fui::Rect body) {
  constexpr int APART = 22;
  const int pages = (static_cast<int>(books->size()) + MAX_BOOKS - 1) / MAX_BOOKS;
  const float y = body.bottom() - 12.f;
  float x = renderer.getScreenWidth() / 2.f - (pages - 1) * APART / 2.f;
  for (int page = 0; page < pages; ++page, x += APART) {
    const bool here = page == first / MAX_BOOKS;
    if (softink::on()) {
      softink::disc(renderer, x, y, 5.5f);
      if (!here) softink::disc(renderer, x, y, 3.8f, 1);
    } else {
      renderer.fillRoundedRect(static_cast<int>(x) - 5, static_cast<int>(y) - 5, 11, 11, 5, Color::Black);
      if (!here) renderer.fillRoundedRect(static_cast<int>(x) - 3, static_cast<int>(y) - 3, 7, 7, 3, Color::White);
    }
  }
}

void CoverGridHomeUi::drawShelfHeading(UiScreen& screen) {
  const auto& theme = screen.theme();
  auto& target = screen.target();
  constexpr int16_t ICON = 32;
  constexpr int16_t ICON_SLOT = 40;
  constexpr int16_t UNDERLINE = 3;
  auto style = theme.titleText;
  style.maxLines = 1;
  style.align = fui::TextAlign::Left;
  const int16_t line = target.lineHeight(style.font);
  const auto height = static_cast<int16_t>(std::max<int>(line + UNDERLINE + 6, ICON_SLOT));
  const fui::Rect row = screen.takeTop(height, theme.spaceMd).inset(fui::Insets{0, COVER_CELL_INSET, 0, COVER_CELL_INSET});
  struct Way {
    const uint8_t* icon;
    int value;
  };
  const std::array<Way, 1> ways{{{AppsIcon, GO_APPS}}};
  int16_t right = row.right();
  for (const auto& way : ways) {
    if (!way.icon) continue;
    // The outer icon ends on the edge of the covers; each has a finger-sized place.
    const auto x = static_cast<int16_t>(right - ICON);
    const auto y = static_cast<int16_t>(row.y + (line - ICON) / 2);
    if (softink::on()) {
      for (int dot = 0; dot < 9; ++dot) softink::disc(renderer, x + 5.5f + dot % 3 * 10.5f, y + 5.5f + dot / 3 * 10.5f, 4.3f);
    } else {
      renderer.drawIcon(way.icon, x, y, ICON);
    }
    if (selected == way.value)
      target.fill(fui::Rect{x, static_cast<int16_t>(row.y + line + 2), ICON, UNDERLINE}, fui::Paint::solid(fui::Color::Black));
    screen.frame().hit(fui::Rect{static_cast<int16_t>(x - (ICON_SLOT - ICON) / 2), static_cast<int16_t>(row.y - 6), ICON_SLOT,
                                 static_cast<int16_t>(height + 6)},
                       SELECT, static_cast<int16_t>(way.value), fui::InputTouch);
    right = static_cast<int16_t>(right - ICON_SLOT);
  }

  // The two pages; the line is under the one that is open. Whatever does not fit next to the icons goes.
  int16_t x = row.x;
  const auto place = [&](const char* text, const bool here, const int value) {
    auto own = style;
    own.bold = here;
    const auto width = static_cast<int16_t>(target.measureText(own.font, text, own).width + 2);
    if (x + width > right) return;
    target.text(fui::Rect{x, row.y, width, line}, text, own);
    if (here || selected == value)
      target.fill(fui::Rect{x, static_cast<int16_t>(row.y + line + 2), width, UNDERLINE}, fui::Paint::solid(fui::Color::Black));
    if (!here)
      screen.frame().hit(fui::Rect{static_cast<int16_t>(x - 8), static_cast<int16_t>(row.y - 6),
                                   static_cast<int16_t>(width + 16), static_cast<int16_t>(height + 6)},
                         SELECT, static_cast<int16_t>(value), fui::InputTouch);
    x = static_cast<int16_t>(x + width + theme.spaceLg);
  };
  place("Desk", desk, GO_DESK);
  place("Bookshelf", !desk, GO_SHELF);
  place("Finished", false, GO_FINISHED);
}

// The page the reader's first software opened with: a big clock, the current book, how much was
// read this week, and the sun.
void CoverGridHomeUi::drawDesk(UiScreen& screen) {
  drawShelfHeading(screen);
  constexpr int16_t GAP = 16;
  const fui::Rect body = screen.body().inset(fui::Insets{0, COVER_CELL_INSET, 0, COVER_CELL_INSET});
  const auto clockHeight = static_cast<int16_t>(body.height * 31 / 100);
  const auto bookHeight = static_cast<int16_t>(body.height * 29 / 100);
  fui::Rect row{body.x, body.y, body.width, clockHeight};
  drawDeskClock(row);
  deskClockBottom = row.bottom() + GAP / 2;
  row.y = static_cast<int16_t>(row.bottom() + GAP);
  row.height = bookHeight;
  drawDeskBook(screen, row);
  row.y = static_cast<int16_t>(row.bottom() + GAP);
  row.height = static_cast<int16_t>(body.bottom() - row.y);
  deskWeekTop = row.y - GAP / 2;
  row.width = static_cast<int16_t>((body.width - GAP) / 2);
  drawDeskWeek(screen, row);
  row.x = static_cast<int16_t>(body.right() - row.width);
  drawDeskSun(screen, row);
}

void CoverGridHomeUi::drawDeskClock(const fui::Rect rect) {
  constexpr int GAP = 14, SHADOW = 7, RADIUS = 16, DIGIT_GAP = 10;
  bool known;
  const auto now = localNow(known);
  shownMinute = known ? now.tm_hour * 60 + now.tm_min : -1;
  const bool twelve = SETTINGS.clockFormat != 0;
  const int hour = twelve ? (now.tm_hour + 11) % 12 + 1 : now.tm_hour;
  const int width = (rect.width - GAP) / 2;
  const int height = rect.height - SHADOW;
  const int middle = rect.y + height / 2;
  for (int side = 0; side < 2; ++side) {
    const int x = side == 0 ? rect.x : rect.right() - width;
    if (softink::on()) {
      softink::shadow(renderer, x, rect.y, width, height, RADIUS, SHADOW);
    } else {
      renderer.fillRoundedRect(x, rect.y + SHADOW, width, height, RADIUS, Color::DarkGray);
      renderer.fillRoundedRect(x, rect.y, width, height, RADIUS, Color::White);
    }
    renderer.drawRoundedRect(x, rect.y, width, height, 2, RADIUS, true);
    if (known) {
      const int value = side == 0 ? hour : now.tm_min;
      const int digits[2] = {value / 10, value % 10};
      int dx = x + (width - 2 * clockdigits::WIDTH - DIGIT_GAP) / 2;
      const int dy = middle - clockdigits::HEIGHT / 2;
      for (const int digit : digits) {
        if (softink::on()) {
          softink::digit(renderer, digit, dx, dy);
          dx += clockdigits::WIDTH + DIGIT_GAP;
          continue;
        }
        const uint8_t* bits = clockdigits::BITS[digit];
        for (int row = 0; row < clockdigits::HEIGHT; ++row, bits += clockdigits::WIDTH / 8) {
          for (int at = 0; at < clockdigits::WIDTH;) {
            const auto ink = [bits](const int i) { return (bits[i >> 3] >> (7 - (i & 7)) & 1) != 0; };
            if (!ink(at)) {
              ++at;
              continue;
            }
            const int from = at;
            while (at < clockdigits::WIDTH && ink(at)) ++at;
            renderer.fillRect(dx + from, dy + row, at - from, 1, true);
          }
        }
        dx += clockdigits::WIDTH + DIGIT_GAP;
      }
    }
    // The fold of a flip clock, with its hinges.
    softink::fill(renderer, x + 2, middle - 1, width - 4, 3, 1);
    softink::fill(renderer, x + 2, middle, width - 4, 1, 0);
    softink::fill(renderer, x - 3, middle - 9, 7, 18, 0);
    softink::fill(renderer, x + width - 4, middle - 9, 7, 18, 0);
  }
  if (known && twelve) renderer.drawText(SMALL_FONT_ID, rect.x + 14, rect.y + 8, now.tm_hour < 12 ? "AM" : "PM", true);
}

void CoverGridHomeUi::drawDeskBook(UiScreen& screen, const fui::Rect rect) {
  const auto& theme = screen.theme();
  auto& target = screen.target();
  constexpr int16_t PAD = 14;
  renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, 10, true);
  auto title = theme.bodyText;
  title.bold = true;
  title.maxLines = 2;
  auto small = theme.smallText;
  small.maxLines = 1;
  const int16_t titleLine = target.lineHeight(title.font);
  const int16_t smallLine = target.lineHeight(small.font);
  if (books->empty()) {
    title.align = fui::TextAlign::Center;
    target.text(fui::Rect{rect.x, static_cast<int16_t>(rect.y + (rect.height - titleLine) / 2), rect.width, titleLine},
                tr(STR_NO_OPEN_BOOK), title);
    return;
  }
  const auto& book = books->front();
  const auto coverHeight = static_cast<int16_t>(rect.height - 2 * PAD);
  const fui::Rect cover{static_cast<int16_t>(rect.x + PAD), static_cast<int16_t>(rect.y + PAD),
                        static_cast<int16_t>(coverHeight * 2 / 3), coverHeight};
  noteBarThumbHeight(coverHeight);
  paintFramedCover(target, cover, BAR_COVER);

  const auto x = static_cast<int16_t>(cover.right() + theme.spaceLg);
  const auto width = static_cast<int16_t>(rect.right() - PAD - x);
  auto oneLine = title;
  oneLine.maxLines = 1;
  const bool twoLines = target.measureText(title.font, book.title.c_str(), oneLine).width > width;
  target.text(fui::Rect{x, cover.y, width, static_cast<int16_t>((twoLines ? 2 : 1) * titleLine)}, book.title.c_str(),
              twoLines ? title : oneLine);
  if (!book.author.empty())
    target.text(fui::Rect{x, static_cast<int16_t>(cover.y + (twoLines ? 2 : 1) * titleLine + 4), width, smallLine},
                book.author.c_str(), small);
  const auto barY = static_cast<int16_t>(cover.bottom() - 6);
  const auto textBottom = static_cast<int16_t>(cover.y + (twoLines ? 2 : 1) * titleLine + 4 + (book.author.empty() ? 0 : smallLine));
  // The day goes when a long title needs the room.
  const bool withDay = !doneText.empty() && barY - 2 * smallLine - 6 >= textBottom;
  auto lineY = static_cast<int16_t>(barY - (withDay ? 2 : 1) * smallLine - 6);
  target.text(fui::Rect{x, lineY, width, smallLine}, progress >= 0 ? progressText : "Not started", small);
  if (withDay)
    target.text(fui::Rect{x, static_cast<int16_t>(lineY + smallLine), width, smallLine}, doneText.c_str(), small);
  restOfBar(renderer, target, fui::Rect{x, barY, width, 5});
  const auto done = static_cast<int16_t>(width * std::max(0, progress) / 100);
  if (done > 0) target.fill(fui::Rect{x, barY, done, 5}, fui::Paint::solid(fui::Color::Black));
  screen.frame().hit(rect, SELECT, 0, fui::InputTouch | fui::InputLongPress);
}

void CoverGridHomeUi::drawDeskWeek(UiScreen& screen, const fui::Rect rect) {
  const auto& theme = screen.theme();
  auto& target = screen.target();
  constexpr int16_t PAD = 14;
  renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, 10, true);
  std::array<uint32_t, 7> seconds;
  readingdays::thisWeek(seconds);
  uint32_t total = 0, most = 1;
  for (const uint32_t s : seconds) {
    total += s;
    most = std::max(most, s);
  }
  auto small = theme.smallText;
  small.maxLines = 1;
  auto large = theme.titleText;
  large.bold = true;
  large.maxLines = 1;
  large.align = fui::TextAlign::Left;
  const int16_t smallLine = target.lineHeight(small.font);
  const int16_t largeLine = target.lineHeight(large.font);
  const auto inner = static_cast<int16_t>(rect.width - 2 * PAD);
  const auto x = static_cast<int16_t>(rect.x + PAD);
  auto y = static_cast<int16_t>(rect.y + PAD - 2);
  target.text(fui::Rect{x, y, inner, smallLine}, "Read this week", small);
  y = static_cast<int16_t>(y + smallLine + 2);
  char text[16];
  const unsigned minutes = total / 60;
  if (minutes >= 60)
    snprintf(text, sizeof(text), "%uh %um", minutes / 60, minutes % 60);
  else
    snprintf(text, sizeof(text), "%um", minutes);
  target.text(fui::Rect{x, y, inner, largeLine}, text, large);
  y = static_cast<int16_t>(y + largeLine + 6);

  bool known;
  const int today = (localNow(known).tm_wday + 6) % 7;
  small.align = fui::TextAlign::Center;
  const auto floor = static_cast<int16_t>(rect.bottom() - PAD - smallLine - 2);
  const int slot = inner / 7;
  static constexpr const char* LETTERS[] = {"M", "T", "W", "T", "F", "S", "S"};
  for (int i = 0; i < 7; ++i) {
    const auto left = static_cast<int16_t>(x + i * slot);
    const int full = std::max(1, floor - y);
    const int high = seconds[i] ? std::max<int>(4, full * static_cast<int64_t>(seconds[i]) / most) : 2;
    target.fill(fui::Rect{static_cast<int16_t>(left + slot / 2 - 6), static_cast<int16_t>(floor - high), 12,
                          static_cast<int16_t>(high)},
                fui::Paint::solid(fui::Color::Black));
    auto letter = small;
    letter.bold = known && i == today;
    target.text(fui::Rect{left, static_cast<int16_t>(floor + 3), static_cast<int16_t>(slot), smallLine}, LETTERS[i], letter);
  }
}

void CoverGridHomeUi::drawDeskSun(UiScreen& screen, const fui::Rect rect) {
  const auto& theme = screen.theme();
  auto& target = screen.target();
  constexpr int16_t PAD = 14;
  renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, 10, true);
  bool known;
  const auto now = localNow(known);
  if (!known) return;
  auto small = theme.smallText;
  small.maxLines = 1;
  auto strong = theme.bodyText;
  strong.bold = true;
  strong.maxLines = 1;
  strong.align = fui::TextAlign::Left;
  const int16_t smallLine = target.lineHeight(small.font);
  const int16_t strongLine = target.lineHeight(strong.font);
  const auto inner = static_cast<int16_t>(rect.width - 2 * PAD);
  const auto x = static_cast<int16_t>(rect.x + PAD);
  auto y = static_cast<int16_t>(rect.y + PAD - 2);
  char text[24];
  strftime(text, sizeof(text), "%a, %b %e", &now);
  target.text(fui::Rect{x, y, inner, strongLine}, text, strong);
  y = static_cast<int16_t>(y + strongLine);

  suntimes::Sun sun;
  if (!suntimes::today(sun)) return;
  target.text(fui::Rect{x, y, inner, smallLine}, sun.city.c_str(), small);
  y = static_cast<int16_t>(y + smallLine + 8);
  const auto timesTop = static_cast<int16_t>(rect.bottom() - PAD - strongLine - smallLine + 2);
  const auto half = static_cast<int16_t>(inner / 2);
  const auto label = [&](const int16_t left, const char* name, const int minutes) {
    target.text(fui::Rect{left, timesTop, half, smallLine}, name, small);
    if (minutes < 0)
      snprintf(text, sizeof(text), "--");
    else if (SETTINGS.clockFormat != 0)
      snprintf(text, sizeof(text), "%d:%02d", (minutes / 60 + 11) % 12 + 1, minutes % 60);
    else
      snprintf(text, sizeof(text), "%02d:%02d", minutes / 60, minutes % 60);
    target.text(fui::Rect{left, static_cast<int16_t>(timesTop + smallLine - 2), half, strongLine}, text, strong);
  };
  label(x, "Sunrise", sun.rise);
  label(static_cast<int16_t>(x + half + 6), "Sunset", sun.set);

  // The sun's way over the day; the part behind it is solid, what is still to come is dotted.
  if (sun.rise < 0 || sun.set <= sun.rise) return;
  const int high = timesTop - 10 - y;
  if (high < 16) return;
  const int minute = now.tm_hour * 60 + now.tm_min;
  const double start = sun.rise - 90, end = sun.set + 90;
  const auto at = [&](const int i) {
    const double phase = static_cast<double>(i) / (inner - 1);
    return y + static_cast<int>(std::lround((high - 4) * (0.5 + 0.5 * std::cos(phase * 2 * M_PI))));
  };
  const int here = static_cast<int>(std::clamp((minute - start) / (end - start), 0.0, 1.0) * (inner - 1));
  if (softink::on()) {
    const auto curve = [&](const double i) { return y + 1.5 + (high - 4) * (0.5 + 0.5 * std::cos(i / (inner - 1) * 2 * M_PI)); };
    for (int i = 0; i <= here; ++i) {
      const double middle = curve(i), steep = curve(i + 0.5) - curve(i - 0.5), slant = std::sqrt(1 + steep * steep);
      const int reach = static_cast<int>(std::ceil(2 * slant));
      for (int py = static_cast<int>(middle) - reach; py <= static_cast<int>(middle) + reach; ++py)
        softink::point(renderer, x + i, py, static_cast<float>(1.9 - std::fabs(py + 0.5 - middle) / slant));
    }
    // What is still to come: dots, evenly apart along the way.
    double gone = 0;
    for (int i = here + 1; i < inner; ++i) {
      gone += std::hypot(1.0, curve(i) - curve(i - 1));
      if (gone < 7) continue;
      gone -= 7;
      softink::disc(renderer, x + i + 0.5f, static_cast<float>(curve(i)), 1.5f);
    }
  }
  int before = at(0);
  for (int i = 0; i < inner && !softink::on(); ++i) {
    const int level = at(i);
    if (i <= here || i % 6 < 2) {
      const int top = std::min(level, before);
      renderer.fillRect(x + i, top, 2, std::max(level, before) - top + 3, true);
    }
    before = level;
  }
  renderer.fillRoundedRect(x + here - 7, at(here) - 6, 15, 15, 7, Color::Black);
  renderer.fillRoundedRect(x + here - 4, at(here) - 3, 9, 9, 4, Color::White);
}

void CoverGridHomeUi::drawShelfBar(UiScreen& screen) {
  const auto& theme = screen.theme();
  auto& target = screen.target();
  const auto& book = books->front();
  constexpr int16_t RISE = 10;  // the cover stands a little above the line
  auto title = theme.bodyText;
  title.bold = true;
  title.maxLines = 1;
  auto small = theme.smallText;
  small.maxLines = 1;
  const int16_t titleLine = target.lineHeight(title.font);
  const int16_t smallLine = target.lineHeight(small.font);
  const auto height = static_cast<int16_t>(titleLine + 2 * smallLine + 26);
  const fui::Rect bar = screen.takeBottom(height, static_cast<int16_t>(RISE + theme.spaceSm));
  const fui::Rect line{0, bar.y, static_cast<int16_t>(renderer.getScreenWidth()), 2};
  if (softink::on())
    restOfBar(renderer, target, line);
  else
    target.fill(line, fui::Paint::dither(fui::Color::DarkGray));

  const auto coverHeight = static_cast<int16_t>(height + RISE - 6);
  const fui::Rect cover{static_cast<int16_t>(bar.x + COVER_CELL_INSET), static_cast<int16_t>(bar.y - RISE),
                        static_cast<int16_t>(coverHeight * 2 / 3), coverHeight};
  noteBarThumbHeight(coverHeight);
  paintFramedCover(target, cover, BAR_COVER);

  const auto x = static_cast<int16_t>(cover.right() + theme.spaceLg);
  const auto width = static_cast<int16_t>(bar.right() - COVER_CELL_INSET - x);
  auto y = static_cast<int16_t>(bar.y + 8);
  target.text(fui::Rect{x, y, width, titleLine}, book.title.c_str(), title);
  y = static_cast<int16_t>(y + titleLine);
  if (!book.author.empty()) target.text(fui::Rect{x, y, width, smallLine}, book.author.c_str(), small);
  y = static_cast<int16_t>(y + smallLine);
  if (progress >= 0) {
    target.text(fui::Rect{x, y, width, smallLine}, progressText, small);
    y = static_cast<int16_t>(y + smallLine + 4);
    restOfBar(renderer, target, fui::Rect{x, y, width, 5});
    const auto done = static_cast<int16_t>(width * progress / 100);
    if (done > 0) target.fill(fui::Rect{x, y, done, 5}, fui::Paint::solid(fui::Color::Black));
  }
  screen.frame().hit(fui::Rect{0, static_cast<int16_t>(bar.y - RISE), static_cast<int16_t>(renderer.getScreenWidth()),
                               static_cast<int16_t>(renderer.getScreenHeight() - bar.y + RISE)},
                     SELECT, 0, fui::InputTouch | fui::InputLongPress);
}

void CoverGridHomeUi::drawEmpty(UiScreen& screen) {
  const auto& theme = screen.theme();
  const auto body = screen.body();
  auto title = theme.titleText;
  title.bold = true;
  title.align = fui::TextAlign::Center;
  auto message = theme.bodyText;
  message.align = fui::TextAlign::Center;
  constexpr int16_t ICON_SIZE = 32;
  const int16_t titleHeight = screen.target().lineHeight(title.font);
  const int16_t messageHeight = screen.target().lineHeight(message.font);
  const int16_t contentHeight = ICON_SIZE + theme.spaceLg + titleHeight + theme.spaceSm + messageHeight;
  int16_t y = body.y + std::max(0, (body.height - contentHeight) / 2);
  renderer.drawIcon(BookIcon, body.x + (body.width - ICON_SIZE) / 2, y, ICON_SIZE);
  y += ICON_SIZE + theme.spaceLg;
  screen.target().text(fui::Rect{body.x, y, body.width, titleHeight}, tr(STR_NO_OPEN_BOOK), title);
  y += titleHeight + theme.spaceSm;
  screen.target().text(fui::Rect{body.x, y, body.width, messageHeight}, tr(STR_START_READING), message);
}

void CoverGridHomeUi::drawCurrent(UiScreen& screen, fui::Rect rect, const int coverRowHeight) {
  const auto& theme = screen.theme();
  const auto& book = books->front();
  card.title = book.title.c_str();
  card.author = book.author.empty() ? nullptr : book.author.c_str();
  card.meta = nullptr;
  card.progressLabel = progress >= 0 ? progressText : nullptr;
  card.centerTextOnCover = true;
  card.progress = std::max(0, progress);
  card.progressMax = progress >= 0 ? 100 : 0;
  card.action = SELECT;
  // The featured card's selected state is a slim accent bar drawn after the
  // card (see below), not a bookCard indicator: every ring/outline treatment
  // tried here either overwhelmed the large cover or made the heading above
  // read as misaligned.
  card.state = fui::StateNormal;
  card.styles = theme.listRow;
  card.styles.selected.background = fui::Paint::dither(fui::Color::LightGray);
  // The grid thumbs' selection ring draws with this border: gray like Lyra's
  // selection box, not solid black.
  card.styles.selected.border = fui::Paint::dither(fui::Color::LightGray);
  card.styles.selected.foreground = fui::Paint::solid(fui::Color::Black);
  card.styles.selected.radius = theme.listRowRadius;
  card.styles.active = card.styles.selected;
  card.titleText = theme.bodyText;
  card.titleText.maxLines = renderer.getScreenWidth() > renderer.getScreenHeight() ? 1 : 2;
  card.authorText = theme.smallText;
  card.progressText = theme.smallText;
  card.progressHeight = 6;
  card.padding = fui::Insets{6, 6, 6, 6};
  card.gap = theme.spaceLg + theme.spaceSm;
  // Fit the shared 2:3 cover box within both the row and a grid column. No
  // gap reserve: the cell insets already keep adjacent covers apart, and the
  // SpaceBetween layout absorbs whatever slack remains.
  const int maxCoverWidth = rect.width / GRID_COLUMNS - 2 * COVER_CELL_INSET;
  card.coverSize.height = std::max(1, std::min(std::min<int>(rect.height, coverRowHeight) - 12, maxCoverWidth * 3 / 2));
  card.coverSize.width = std::max(1, card.coverSize.height * 2 / 3);
  noteThumbHeight(card.coverSize.height);
  gridBounds = layoutGrid(screen.body());
  rect.x = gridBounds.x;
  rect.width = gridBounds.width;
  card.coverPainterUserData = this;
  card.coverPainter = [](fui::DrawTarget& target, fui::Rect cover, const fui::BookCardProps&, void* user) {
    return static_cast<CoverGridHomeUi*>(user)->paintFramedCover(target, cover, 0);
  };
  fui::bookCard(screen.frame(), rect, card);

  if (selected == 0 && !BoardConfig::hasTouch()) {
    // Button boards only: a vertical accent bar left of the card, cover-height
    // and vertically centered on it, marks the featured card as the button
    // cursor without framing the cover. Touch boards tap directly and need no
    // cursor on the hero card.
    const int16_t barH = card.coverSize.height;
    screen.target().fill(
        fui::Rect{static_cast<int16_t>(rect.x - 5), static_cast<int16_t>(rect.y + (rect.height - barH) / 2), 3, barH},
        fui::Paint::dither(fui::Color::LightGray));
  }
}

fui::Rect CoverGridHomeUi::layoutGrid(fui::Rect rect) {
  // Exactly the hero's box: the three-equal-rows split in draw() already
  // guarantees it fits, and sharing the size keeps one cached thumb per book.
  grid.cellInset = fui::Insets{COVER_CELL_INSET, COVER_CELL_INSET, COVER_CELL_INSET, COVER_CELL_INSET};
  grid.coverSize = card.coverSize;
  grid.rowHeight = grid.coverSize.height + 12;
  // Full content width: the SpaceBetween column layout pins the outer covers
  // to the rect edges, so the grid reaches the chrome's inset line instead of
  // centering at its natural width.
  rect.height = GRID_ROWS * grid.rowHeight + (GRID_ROWS - 1) * grid.rowGap;
  return rect;
}

void CoverGridHomeUi::drawGrid(UiScreen& screen) {
  const auto rect = gridBounds;
  grid.count = std::min<size_t>(books->size(), MAX_BOOKS) - 1;
  grid.columns = GRID_COLUMNS;
  grid.columnLayout = fui::CoverGridColumnLayout::SpaceBetween;
  grid.action = SELECT;
  grid.inputMask = fui::InputTouch | fui::InputLongPress;
  grid.selectedIndex = selected > 0 && selected <= static_cast<int>(grid.count) ? selected - 1 : -1;
  // Same thick cover ring as the featured card; the dithered Cell background
  // was easy to miss behind a dark cover.
  grid.selectionIndicator = fui::CoverGridSelectionIndicator::CoverFrame;
  // Thick dithered ring sized for the small thumbs: 6px outside the cover,
  // 2px over its edge.
  grid.selectedCoverFrameGap = 6;
  grid.selectedCoverFrameWidth = 8;
  grid.cellStyles = card.styles;
  grid.labelHeight = 0;
  grid.labelGap = 0;
  grid.scrollIndicator = false;
  grid.itemProvider = [](uint16_t index, void*) { return fui::coverGridItem(nullptr, index + 1); };
  grid.coverPainterUserData = this;
  grid.coverPainter = [](fui::DrawTarget& target, fui::Rect cover, const fui::CoverGridItem&, uint16_t index,
                         void* user) {
    return static_cast<CoverGridHomeUi*>(user)->paintFramedCover(target, cover, index + 1);
  };
  fui::coverGrid(screen.frame(), rect, grid);
}

void CoverGridHomeUi::drawTabs(UiScreen& screen, fui::Rect rect) {
  static constexpr const uint8_t* ICONS[] = {FolderIcon, LibraryIcon, BlocksIcon, TransferIcon, Settings2Icon};
  int count = 0;
  for (int i = 0; i < 5; ++i) {
    if (i == 2 && slotTab == SlotTab::NONE) continue;
    auto& tab = tabItems[count];
    tab.value = books->size() + count;
    tab.selected = selected == tab.value;
    tab.label = nullptr;
    ++count;
  }
  tabs.tabs = tabItems.data();
  tabs.count = count;
  tabs.layout = fui::TabBarLayout::SpaceBetween;
  tabs.action = SELECT;
  tabs.inputMask = fui::InputTouch;
  tabs.iconSize = 32;
  tabs.iconPainterUserData = this;
  tabs.iconPainter = [](fui::DrawTarget&, fui::Rect iconRect, const fui::TabItem& tab, uint8_t, void* user) {
    const auto& self = *static_cast<CoverGridHomeUi*>(user);
    const int index = tab.value - static_cast<int>(self.books->size());
    const int icon = self.slotTab == SlotTab::NONE && index >= 2 ? index + 1 : index;
    const uint8_t* bitmap = icon == 2 && self.slotTab == SlotTab::OPDS ? BookIcon : ICONS[icon];
    self.renderer.drawIcon(bitmap, iconRect.x, iconRect.y, iconRect.width);
    return true;
  };
  // No pill fill; the underline marks the selected tab.
  tabs.tabStyles.explicitlySet = true;
  tabs.selectedUnderline = 2;
  tabs.distributedSlotWidth = 0;
  fui::tabBar(screen.frame(), rect, tabs);
}

bool CoverGridHomeUi::paintFramedCover(fui::DrawTarget& target, fui::Rect rect, size_t index) {
  constexpr int16_t SHADOW_OFFSET = 2;
  const auto ink = fui::Paint::solid(fui::Color::Black);
  target.fill(fui::Rect{rect.right(), static_cast<int16_t>(rect.y + SHADOW_OFFSET), SHADOW_OFFSET, rect.height}, ink);
  target.fill(fui::Rect{static_cast<int16_t>(rect.x + SHADOW_OFFSET), rect.bottom(), rect.width, SHADOW_OFFSET}, ink);
  const bool drawn = index < coverPaths.size() && coverCache.paint(rect, index, coverPaths[index]);
  return drawn;
}
