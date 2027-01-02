#pragma once

#include <string>
#include <vector>

#include "Pins.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// The Pinterest boards and profiles that the owner added.
class PinBoardsActivity final : public UiListActivity {
 public:
  PinBoardsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("PinBoards", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  int listCount() const override { return static_cast<int>(boards.size()) + 1; }  // and: add one
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  bool handleCustomInput() override;
  const char* headerTitle() const override { return "Pinterest"; }

  void fillRow(int row, freeink::ui::ListItem& item);
  void reload();
  void open(const pins::Board& board);
  void type(const std::string& before);

  std::vector<pins::Board> boards;
  std::string label, subtitle;
  OptionPopup popup;
  uint32_t behind = 0;
};
