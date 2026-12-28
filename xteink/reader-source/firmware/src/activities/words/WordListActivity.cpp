#include "WordListActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <cctype>
#include <cstring>

#include "MappedInputManager.h"
#include "activities/reader/DictionaryDefinitionActivity.h"
#include "components/UITheme.h"
#include "util/Dictionary.h"

namespace fui = freeink::ui;

namespace {

void copyText(char* out, const size_t size, const char* text, size_t length) {
  if (length >= size) length = utf8SafeTruncateBuffer(text, static_cast<int>(size - 1));
  memcpy(out, text, length);
  out[length] = '\0';
}

// The first line that is a meaning: not "noun", and without its number.
void firstMeaning(const std::string& definition, char* out, const size_t size) {
  out[0] = '\0';
  for (size_t at = 0; at < definition.size();) {
    const size_t end = std::min(definition.find('\n', at), definition.size());
    if (end > at && definition[at] != DICTIONARY_PLAIN_HEADWORD_MARKER) {
      size_t digits = at;
      while (digits < end && std::isdigit(static_cast<unsigned char>(definition[digits]))) ++digits;
      if (digits > at && definition.compare(digits, 2, ". ") == 0) at = digits + 2;
      copyText(out, size, definition.c_str() + at, end - at);
      return;
    }
    at = end + 1;
  }
}

}  // namespace

WordListActivity::WordListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("WordList", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void WordListActivity::onEnter() {
  UiListActivity::onEnter();
  reload();
}

const char* WordListActivity::headerTitle() const { return tr(STR_MY_WORDS); }

void WordListActivity::reload() {
  RenderLock lock;
  if (!VocabularyStore::list(words)) LOG_ERR("WORDS", "Cannot read the list");
  rowsFrom = -1;
  rowsCount = 0;
}

void WordListActivity::refreshRows(const int start) {
  const int from = std::max(0, std::min(start, listCount() - ROWS));
  if (from == rowsFrom) return;
  rowsCount = std::min(ROWS, listCount() - from);
  for (int slot = 0; slot < rowsCount; ++slot) {
    VocabularyEntry entry;
    names[slot][0] = meanings[slot][0] = '\0';
    if (VocabularyStore::read(words[from + slot].offset, entry)) {
      copyText(names[slot].data(), WORD_BYTES, entry.headword.c_str(), entry.headword.size());
      firstMeaning(entry.definition, meanings[slot].data(), MEANING_BYTES);
    }
    fui::ListItem item;
    item.label = names[slot].data();
    item.subtitle = meanings[slot].data();
    item.actionValue = static_cast<int16_t>(from + slot);
    rows[slot] = item;
  }
  rowsFrom = from;
}

void WordListActivity::activateIndex(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  VocabularyEntry entry;
  if (!VocabularyStore::read(words[index].offset, entry)) return;
  if (!entry.title.empty()) entry.definition += "\n\nFrom: " + entry.title;
  auto meaning = makeUniqueNoThrow<DictionaryDefinitionActivity>(renderer, mappedInput, std::move(entry.headword),
                                                                 std::move(entry.definition));
  if (!meaning) {
    LOG_ERR("WORDS", "OOM: meaning");
    return;
  }
  startActivityForResult(std::move(meaning), [this](const ActivityResult&) { requestUpdate(); });
}

void WordListActivity::askRemove(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  const char* options[] = {tr(STR_CANCEL), tr(STR_DELETE)};
  VocabularyEntry entry;
  VocabularyStore::read(words[index].offset, entry);
  popup.show(("Take “" + entry.headword + "” off the list?").c_str(), options, 2, 0, [this](const int choice) {
    if (choice == 1 && nav.selected < listCount()) {
      if (!VocabularyStore::remove(words[nav.selected].hash)) LOG_ERR("WORDS", "Cannot take the word off");
      reload();
      nav.selected = std::clamp<int>(nav.selected, 0, std::max(0, listCount() - 1));
      nav.follow(listCount());
    }
    requestUpdate();
  });
  requestUpdate();
}

bool WordListActivity::handleCustomInput() {
  return popup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void WordListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  if (words.empty()) {
    screen.centeredText("No words yet. Hold a word in a book.", screen.theme().bodyText);
    return;
  }
  fui::ListProps props;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  syncListViewport(screen, props);
  refreshRows(nav.top);
  props.items = rows.data();
  props.itemsWindowFirst = static_cast<uint16_t>(rowsFrom);
  props.itemsWindowCount = static_cast<uint16_t>(rowsCount);
  screen.list(props);
}

void WordListActivity::render(RenderLock&& lock) {
  if (popup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}
