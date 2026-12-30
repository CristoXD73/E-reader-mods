#pragma once

#include <GreyPress.h>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "manga/Library.h"
#include "manga/MangaCatalogs.h"
#include "manga/MangaWorker.h"

// A website with manga: its lists as covers, its search, page after page. Or the catalogue of a library, with books.
class MangaSiteActivity final : public UiListActivity {
 public:
  MangaSiteActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string url, std::string name, bool library = false);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return asking != nullptr; }

 private:
  static constexpr freeink::ui::ActionId ACTION_BAR = ACTION_USER;
  enum Bar { FIND, PREVIOUS_PAGE, NEXT_PAGE, LISTS, AGAIN };
  static constexpr int COLUMNS = 3;

  struct Shelf {  // one list of the website, as far as it was opened
    std::string heading;
    std::string url;
    std::string next;
    manga::web::Big<manga::web::Tile> manga;
    manga::web::Big<manga::library::Book> books;  // of a library: what is known about each
    int page = 0;
  };
  struct Answer {
    manga::web::Look look;
    manga::web::Big<manga::library::Book> books;
    std::string why;
  };

  int listCount() const override { return static_cast<int>(shelf.manga.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  bool handleCustomInput() override;
  bool handleButtons() override;
  void onBackButton() override;
  const char* headerTitle() const override { return shelf.heading.c_str(); }

  static void barAction(const freeink::ui::ActionEvent& event, void* user);
  void open(const std::string& url, const std::string& heading, bool more);
  void take();
  void turn(int by);
  void find();
  void chooseList();
  void again();
  void openSeries(const manga::Series& series);
  manga::Series seriesOf(const manga::web::Tile& tile) const;
  bool drawCover(int index, int x, int y);
  void nextCover();
  int pages() const { return std::max(1, (listCount() + perPage - 1) / perPage); }

  std::string home, name;
  const bool library;
  Shelf shelf;
  std::vector<Shelf> before;  // where Back leads
  manga::web::Big<manga::web::Way> lists;
  std::vector<std::string> searches;
  int perPage = COLUMNS * 3;

  manga::worker::TicketPtr asking;
  std::shared_ptr<Answer> answer;
  Shelf wanted;       // what is being opened
  bool more = false;  // it goes to the end of the list that is shown
  std::string looking;  // the words that are searched for
  std::string why;    // it did not work

  std::map<uint64_t, manga::Picture> covers;  // by the place in the list's address
  std::set<uint64_t> noCover;
  manga::worker::TicketPtr coverTicket;
  uint64_t coverFor = 0;
  int fresh = 0;  // covers that came and are not on the screen yet
  bool wifiAsked = false;

  OptionPopup popup;
  uint32_t behind = 0;
};
