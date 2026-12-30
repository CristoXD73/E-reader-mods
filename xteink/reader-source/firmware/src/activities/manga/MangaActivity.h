#pragma once

#include <GreyPress.h>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "activities/UiTabListActivity.h"
#include "components/GreyCovers.h"
#include "components/OptionPopup.h"
#include "manga/MangaCatalogs.h"
#include "manga/MangaStore.h"
#include "manga/MangaWorker.h"

// The manga app: library, the own server, history and settings.
class MangaActivity final : public UiTabListActivity {
 public:
  enum Tab { LIBRARY, CATALOGS, HISTORY, SETTINGS_TAB, TABS };
  MangaActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, int tab = LIBRARY);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr freeink::ui::ActionId ACTION_BAR = ACTION_TAB_USER;
  enum Bar { FIND, PREVIOUS_PAGE, NEXT_PAGE, SORT };
  static constexpr int COLUMNS = 3;

  int tabCount() const override { return TABS; }
  int activeTab() const override { return tab; }
  const char* tabLabel(int index) const override;
  void onTabAction(int index) override { openTab(index); }
  void stepTab(int direction) override { openTab((tab + direction + TABS) % TABS); }
  bool handleButtons() override;
  bool handleCustomInput() override;
  int listCount() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  const char* headerTitle() const override { return "Manga"; }

  static void barAction(const freeink::ui::ActionEvent& event, void* user);
  void openTab(int index);
  void reload();
  void buildLibrary(UiScreen& screen);
  bool drawCover(int index, int x, int y);
  void fillRow(int row, freeink::ui::ListItem& item);
  void openSeries(const manga::Series& series);
  void openReader(const manga::Series& series);
  void openSite(const manga::Site& site);
  void typeSite();
  void turnShelf(int by);
  void find();
  void sort();
  void changeSetting(int row);
  void choose(const char* title, std::vector<const char*> names, int now, std::function<void(int)> then);
  void nextCover();
  // The last tile of the library leads to the websites.
  int tiles() const { return static_cast<int>(shelf.size()) + (wanted.empty() && !websites.empty() ? 1 : 0); }
  void moreManga();

  int tab;
  std::vector<manga::Series> shelf;    // the library as it is shown
  std::vector<manga::Series> history;
  std::vector<manga::Site> websites;
  std::string wanted;  // what was searched for
  int shelfPage = 0;
  int shelfPages = 1;
  int perPage = COLUMNS * 3;

  std::vector<int> boards;  // where the boards of the shelf are
  std::map<std::string, greycovers::Cover> covers;  // of the page of the library that is shown
  std::set<std::string> noCover;                 // cannot be made now
  manga::worker::TicketPtr coverTicket;
  std::string coverFor;

  uint32_t news = 0;
  bool wasOnline = false;
  OptionPopup popup;
  uint32_t behind = 0;  // the question the list was drawn behind
  std::string label, value, subtitle;  // of the row that is being drawn
};
