#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "manga/MangaCatalogs.h"

// The websites the user reads books on: from the PC app, or typed in here.
class BookSitesActivity final : public UiListActivity {
 public:
  BookSitesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  int listCount() const override { return static_cast<int>(websites.size()) + 2; }  // and: library card, add a website
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  bool handleCustomInput() override;
  const char* headerTitle() const override { return "Book sites"; }

  void fillRow(int row, freeink::ui::ListItem& item);
  void reload();
  void open(const manga::Site& site);
  void type();
  void openLibrary();

  std::vector<manga::Site> websites;
  std::string label, subtitle;
  OptionPopup popup;
  uint32_t behind = 0;
};
