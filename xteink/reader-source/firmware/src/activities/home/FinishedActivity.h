#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"

// The books that were read to the end, the latest first, with the day and the hours. A tap opens one again; once
// something in it was read, it is back on the Bookshelf.
class FinishedActivity final : public UiListActivity {
 public:
  FinishedActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;

 private:
  int listCount() const override { return static_cast<int>(rows.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override { return "Finished"; }

  std::vector<std::string> paths, titles, notes;
  std::vector<freeink::ui::ListItem> rows;
};
