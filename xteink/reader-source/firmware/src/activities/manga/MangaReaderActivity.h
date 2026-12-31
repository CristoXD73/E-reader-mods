#pragma once

#include <GreyPress.h>
#include <PageFiles.h>

#include <array>
#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "manga/MangaStore.h"
#include "manga/MangaWorker.h"

// Reads a manga: right to left, left to right or downwards in one long strip, upright or with the reader on its side.
// Everything that belongs to the page is done on the render task; the loop only passes on what the finger did.
class MangaReaderActivity final : public Activity {
 public:
  // chapter: its key; empty: where reading stopped.
  MangaReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, manga::Series series, std::string chapter = "");
  // The path that is remembered for after sleeping, or an archive somewhere on the card.
  static bool opens(const std::string& path);
  static std::unique_ptr<Activity> open(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& path);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  void prepareForSleep() override { save(); }
  bool handleForcedRefresh() override;
  bool isReaderActivity() const override { return true; }
  bool countsAsReading() const override { return false; }  // the user's wish: only books count
  bool keepsColors() const override { return true; }

 private:
  struct Source {  // the pages of one chapter
    int chapter = -1;
    int count = 0;
    bool online = false;
    std::string folder;
    manga::PageFiles files;
  };
  struct Slot {  // a page that is ready to be shown
    int chapter = -1;
    int page = -1;
    bool closer = false;
    bool failed = false;
    uint32_t used = 0;
    manga::Picture picture;
  };
  struct Coming {  // the next page: the worker makes it ready while the panel draws this one
    int chapter = -1;
    int page = -1;
    manga::worker::TicketPtr ticket;
    std::shared_ptr<std::atomic<bool>> begun;
    std::shared_ptr<manga::Picture> picture;
  };
  enum class Got : uint8_t { Ready, Waiting, Failed };

  // Render task.
  bool openAll();
  Source* source(int chapter);
  Got get(int chapter, int page, Slot*& out);
  void move(int by);
  void moveStrip(int by);
  void toChapter(int chapter, bool atEnd);
  bool show();
  void drawBehind();
  void lookAhead();
  void prepareNext();
  bool fromWorker(int chapter, int page, manga::Picture& out);
  void message(const char* text);
  void noteSeen(bool atEnd);
  void applyView();
  manga::Extent screen() const;
  int height(int page);

  // Loop.
  void save();
  void openMenu();
  void showCaption();
  std::array<int, 10> state() const;
  void leave();
  void openChoice(int row);
  void goToPage();
  void setView(const manga::View& own);
  void turn(int by, const char* who = "touch");
  void toggleCloser(int x, int y);
  void jump(int chapter, int page);

  manga::Series series;
  std::string startChapter;
  std::vector<manga::Chapter> chapters;
  manga::Progress progress;
  manga::View view;

  // Where the reader is.
  int chapter = 0;
  int page = 0;
  int step = 0;  // -1: the last one of the page
  int down = 0;  // reading downwards: the row of the page at the top of the screen
  bool closer = false;
  int closerX = 500, closerY = 500;  // the place to look at closer, in 1/1000 of the page
  bool aim = false;
  bool endVisible = false;
  bool backwards = false;

  std::array<std::unique_ptr<Source>, 2> sources;
  std::array<Slot, 8> slots;
  Coming coming;
  std::shared_ptr<manga::PageFiles> workerFiles;  // only the worker reads from it
  std::string workerPath;
  uint32_t uses = 0;
  int pagesUntilFullRefresh = 1;
  bool opened = false;
  bool behindDrawn = false;
  bool shown = false;
  std::unique_ptr<uint8_t, manga::FreeMemory> planes;

  std::atomic<int> turns{0};
  std::atomic<bool> atLastPage{false};  // the last page of the last chapter was turned
  std::atomic<bool> waiting{false};     // the page on the screen is not there yet
  std::atomic<bool> aheadRuns{false};   // the next pages are being fetched
  std::atomic<bool> prepare{false};     // pages came that can be made ready while this one is read
  std::atomic<bool> missed{false};      // and it did not come
  std::atomic<bool> forced{false};      // clean the panel with the next page
  std::atomic<bool> tapped{false};      // look closer at the place, or stop doing so
  std::atomic<int> zoomX{0}, zoomY{0};
  std::atomic<bool> nothing{false};    // there is nothing to read
  std::atomic<bool> dirty{false};      // something to save
  std::string note;                    // words that belong to the page
  manga::worker::TicketPtr waitingFor;  // the page on the screen comes from the network
  manga::worker::TicketPtr ahead;
  std::array<int, 10> onScreen{};       // state() when it was drawn
  std::string waitingPage;              // which page it is, so that it is not asked for twice

  OptionPopup popup;
  unsigned long tappedAt = 0;
  unsigned long lookedAt = 0;
  bool remembered = false;
};
