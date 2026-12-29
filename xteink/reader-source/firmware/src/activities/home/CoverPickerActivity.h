#pragma once

#include <CoverPress.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "activities/UiListActivity.h"
#include "components/GreyCovers.h"
#include "components/OptionPopup.h"
#include "manga/MangaWorker.h"
#include "network/WifiPowerSaveGuard.h"
#include "util/CoverSearch.h"

// Other covers for a book, from the internet. The first one is the book's own; a tap takes a cover and goes back.
class CoverPickerActivity final : public UiListActivity {
 public:
  // changed becomes true when the book has another cover afterwards.
  CoverPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, RecentBook book, std::shared_ptr<bool> changed)
      : UiListActivity("CoverPicker", renderer, mappedInput), book(std::move(book)), changed(std::move(changed)) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return searching || pressing || keeping || !coming.empty(); }

 private:
  static constexpr freeink::ui::ActionId ACTION_BAR = ACTION_USER;
  enum Bar { PREVIOUS_PAGE, NEXT_PAGE, AGAIN };
  static constexpr int COLUMNS = 3, WIDTH = 136, HEIGHT = 205;  // as on the shelf

  struct Choice {
    coversearch::Found found;  // nothing in it: the book's own cover
    greycovers::Cover cover;
    manga::CoverLook look;
  };
  struct Answer {
    std::mutex guard;
    std::vector<coversearch::Found> found;  // came in and is not on the list yet
    greycovers::Cover own;
  };

  int listCount() const override { return static_cast<int>(choices.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  bool handleButtons() override;
  const char* headerTitle() const override { return "Change cover"; }

  static void barAction(const freeink::ui::ActionEvent& event, void* user);
  void search();
  void taken();  // the book has its new cover
  void takeFound();
  void takePictures();
  void askForPictures();
  bool came(const std::string& url, greycovers::Cover cover);
  void turn(int by);
  int pages() const { return std::max(1, (listCount() + perPage - 1) / perPage); }
  bool pageReady() const;

  const RecentBook book;
  const std::shared_ptr<bool> changed;
  std::vector<Choice> choices;
  int page = 0, perPage = COLUMNS * 3;

  manga::worker::TicketPtr searching, pressing, keeping;
  std::shared_ptr<Answer> answer;
  std::unique_ptr<coversearch::Loader> loader;
  std::unique_ptr<WifiPowerSaveGuard> quick;  // the radio does not doze between two pictures
  std::vector<coversearch::Loader::JobPtr> coming;
  unsigned long since = 0;  // the search began
  bool timed = false;       // the first page was complete
  int fresh = 0;           // covers that came and are not on the screen yet
  std::string why;         // there is nothing to choose from
  bool wifiAsked = false, hasOwn = false;
  OptionPopup popup;
};
