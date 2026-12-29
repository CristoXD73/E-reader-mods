#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "manga/BookSites.h"
#include "manga/MangaWorker.h"

// A website with books, page after page: its files, its books, the chapters of one that is read online.
class BookSiteActivity final : public UiListActivity {
 public:
  BookSiteActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string url, std::string name);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return asking || making; }

 private:
  static constexpr freeink::ui::ActionId ACTION_AGAIN = ACTION_USER;
  enum class Kind : uint8_t { Find, File, Whole, Chapter, Book, Words, List, More, Everything, Link };
  struct Row {
    Kind kind;
    int16_t at;
  };
  struct Page {
    std::string heading, url;
    manga::web::BookLook look;
    bool all = false;  // every link of the page is shown
    int selected = 0;
  };
  struct Answer {
    manga::web::BookLook look;
    std::string why;
  };

  int listCount() const override { return asking || making ? 0 : static_cast<int>(rows.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  void onBackButton() override;
  const char* headerTitle() const override { return page.heading.c_str(); }

  void fillRow(int row, freeink::ui::ListItem& item);
  void arrange();
  bool needsWifi(std::function<void()> then);
  void open(const std::string& url, const std::string& heading, bool more = false);
  void take();
  void took();
  void find();
  void again();
  static void againAction(const freeink::ui::ActionEvent& event, void* user);
  void say(const std::string& words);
  void file(const manga::web::Way& file);
  void chapters(int from);
  void make(const std::string& name, std::function<bool(manga::books::Job&)> work);
  void openCatalogue(const std::string& url);

  std::string name;
  Page page;
  std::vector<Page> before;  // where Back leads
  manga::web::Big<Row> rows;
  std::vector<std::string> searches;

  manga::worker::TicketPtr asking;
  std::shared_ptr<Answer> answer;
  std::string wantedUrl, wantedHeading, looking;
  bool more = false;
  std::string why;  // nothing to show, because

  manga::worker::TicketPtr making;
  manga::books::JobPtr job;
  std::string makingName, makingUrl;
  int shownDone = -1;
  unsigned long shownAt = 0;
  bool wifiAsked = false;

  std::string label, subtitle, value;
  OptionPopup popup;
  uint32_t behind = 0;
};
