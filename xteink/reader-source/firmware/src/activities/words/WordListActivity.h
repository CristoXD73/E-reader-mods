#pragma once

#include <array>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "vocabulary/VocabularyStore.h"

// The words that were looked up, the latest first. A tap shows the meaning, holding one takes it off the list.
class WordListActivity final : public UiListActivity {
 public:
  WordListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  void reload();
  void refreshRows(int start);
  void askRemove(int index);

  int listCount() const override { return static_cast<int>(words.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override { askRemove(index); }
  bool handleCustomInput() override;
  const char* headerTitle() const override;

  static constexpr int ROWS = 12;
  static constexpr size_t WORD_BYTES = 64;
  static constexpr size_t MEANING_BYTES = 120;
  std::vector<VocabularyWord> words;
  std::array<std::array<char, WORD_BYTES>, ROWS> names{};
  std::array<std::array<char, MEANING_BYTES>, ROWS> meanings{};
  std::array<freeink::ui::ListItem, ROWS> rows;
  int rowsFrom = -1;
  int rowsCount = 0;
  OptionPopup popup;
};
