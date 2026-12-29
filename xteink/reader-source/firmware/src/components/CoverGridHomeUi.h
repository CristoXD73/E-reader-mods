#pragma once

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "HomeCoverCache.h"
#include "RecentBooksStore.h"
#include "UiAppHost.h"
#include "components/bars/tab-bar.h"
#include "components/media/book-card.h"
#include "components/media/cover-grid.h"

class CoverGridHomeUi final : public UiAppHost {
 public:
  static constexpr int THUMB_HEIGHT = 400;
  static constexpr int GRID_COLUMNS = 3;
  static constexpr int GRID_ROWS = 2;
  static constexpr int MAX_BOOKS = GRID_COLUMNS * GRID_ROWS;
  static constexpr int BAR_COVER = MAX_BOOKS;  // the small cover in the bottom bar has a slot of its own
  static_assert(BAR_COVER < HomeCoverCache::MAX_COVERS);
  // What the third tab opens; NONE hides it.
  enum class SlotTab : uint8_t { NONE, PLUGINS, OPDS };

  static constexpr int GO_WORDS = 1002;  // selectedAction(): the collected words
  static constexpr int GO_CARDS = 1003;  // selectedAction(): the German card game
  static constexpr int GO_MANGA = 1004;  // selectedAction(): the manga library
  static constexpr int GO_APPS = 1006;  // selectedAction(): the apps page
  static constexpr int GO_FINISHED = 1007;  // selectedAction(): the books that were read to the end
  static constexpr int GO_WORDLE = 1005;  // selectedAction(): the daily Wordle

  explicit CoverGridHomeUi(GfxRenderer& renderer);
  void begin(const std::vector<RecentBook>& books, SlotTab slotTab, bool hasContinueReading);
  void refreshCoverPaths();
  void setSelection(int selection) { selected = selection; }
  int selectedAction(const MappedInputManager& input);
  // Exact generation height, shared by every slot and recorded during draw.
  // Thumbs must be generated at the drawn size: rescaling a dithered 1-bit
  // image aliases badly.
  int thumbHeightFor() const;
  int thumbWidthFor() const { return thumbHeightFor() * 2 / 3; }
  // The same for the small cover of the current book in the bottom bar; 0 = no bar.
  int barThumbHeightFor() const { return barThumbHeight; }
  int barThumbWidthFor() const { return barThumbHeight * 2 / 3; }
  // The book that was held, or -1; asked after selectedAction().
  int takeHeld() { return std::exchange(held, -1); }
  // On the Desk, the rows that change with the clock: from the top to clockBottom(), and from weekTop() on.
  int clockBottom() const { return deskClockBottom; }
  int weekTop() const { return deskWeekTop; }
  bool takeThumbHeightChanged();
  // Upright there are two pages: the Desk (clock, current book, week, sun) and the Bookshelf.
  bool onDesk() const;
  void startOn(bool onTheDesk) { desk = onTheDesk; }  // before begin()
  bool showDesk(bool desk);  // false when that page was already there
  // The Bookshelf shows six books at a time; the others are on the pages after it. Sideways: +1 to the next page, -1 back;
  // the Desk lies before the first one. False: there is nothing that way.
  bool turn(int way);
  bool showPageOf(int book);  // false: it was there already
  int firstShown() const { return onDesk() ? 0 : first; }
  bool shows(int book) const { return book >= firstShown() && book < firstShown() + MAX_BOOKS; }
  bool takePageChanged();
  // The minute on the Desk's clock is over; says so once a minute.
  bool clockMoved();

 private:
  static void screenFn(UiScreen& screen, void* user);
  static void onAction(const freeink::ui::ActionEvent& event, void* user);
  void draw(UiScreen& screen);
  void drawHeaderBand();
  void drawShelf(UiScreen& screen);
  void drawDesk(UiScreen& screen);
  void drawDeskClock(freeink::ui::Rect rect);
  void drawDeskBook(UiScreen& screen, freeink::ui::Rect rect);
  void drawDeskWeek(UiScreen& screen, freeink::ui::Rect rect);
  void drawDeskSun(UiScreen& screen, freeink::ui::Rect rect);
  void drawShelfHeading(UiScreen& screen);
  void drawShelfBar(UiScreen& screen);
  void drawPageDots(freeink::ui::Rect body);
  void loadProgress();
  void drawEmpty(UiScreen& screen);
  void drawCurrent(UiScreen& screen, freeink::ui::Rect rect, int coverRowHeight);
  void drawGrid(UiScreen& screen);
  freeink::ui::Rect layoutGrid(freeink::ui::Rect rect);
  void drawTabs(UiScreen& screen, freeink::ui::Rect rect);
  bool paintFramedCover(freeink::ui::DrawTarget& target, freeink::ui::Rect rect, size_t index);
  void refreshCoverPath(size_t index);
  void noteThumbHeight(int slotHeight);
  void noteBarThumbHeight(int slotHeight);

  HomeCoverCache coverCache;
  GfxRenderer& renderer;
  const std::vector<RecentBook>* books = nullptr;
  std::array<std::string, MAX_BOOKS + 1> coverPaths;  // of the page that is shown
  std::array<int8_t, MAX_BOOKS> bookProgress{};  // -1 = not opened yet
  int thumbHeight = 0;
  int barThumbHeight = 0;
  bool thumbHeightChanged = false;
  bool desk = true;
  bool pageChanged = false;
  int shownMinute = -1;
  int askedMinute = -1;
  int first = 0;  // the first book of the page of the shelf that is shown
  int selected = 0;
  int pending = -1;
  int held = -1;
  int deskClockBottom = 0;
  int deskWeekTop = 0;
  int progress = -1;
  SlotTab slotTab = SlotTab::NONE;
  bool hasContinueReading = false;
  char progressText[48]{};  // "39%, about 2 h 10 left"
  std::string doneText;      // "Done Thursday at your pace"
  // Component styles and interaction tables stay off the render task's stack.
  freeink::ui::BookCardProps card;
  freeink::ui::CoverGridProps grid;
  freeink::ui::Rect gridBounds{};
  freeink::ui::TabBarProps tabs;
  std::array<freeink::ui::TabItem, 5> tabItems;
};
