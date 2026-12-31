#include "MangaReaderActivity.h"

#include "util/CardLog.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PageFiles.h>
#include <PreparePage.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "HapticFeedback.h"
#include "MangaSeriesActivity.h"
#include "PanelPlanes.h"
#include "activities/ActivityManager.h"
#include "activities/reader/ReaderUtils.h"
#include "activities/reader/ShowPlanes.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "manga/MangaCatalogs.h"

using namespace manga;

namespace {

// Pages that are ready to be shown take at most this much.
constexpr size_t MOST_READY = 3 * 1024 * 1024;
constexpr unsigned long DOUBLE_TAP_MS = 380;
constexpr int AHEAD_ONLINE = 3;

Extent extentOf(const Picture& picture) { return {picture.width, picture.height}; }

Bytes readWhole(const std::string& path, size_t& size) {
  HalFile file;
  if (!Storage.openFileForRead("MANGA", path, file)) return {};
  size = file.size();
  if (size == 0 || size > PageFiles::MOST_BYTES) return {};
  Bytes bytes = takeBytes(size);
  if (bytes && file.read(bytes.get(), size) != static_cast<int>(size)) bytes.reset();
  return bytes;
}

const char* const DIRECTIONS[] = {"As in the settings", "Right to left", "Left to right", "Downwards"};
const char* const TURNS[] = {"As in the settings", "Upright", "On its side"};
const char* const ZOOMS[] = {"As in the settings", "Smart", "Full width", "Full height", "Whole page", "Bigger"};

}  // namespace

MangaReaderActivity::MangaReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Series series,
                                         std::string chapter)
    : Activity("MangaReader", renderer, mappedInput), series(std::move(series)), startChapter(std::move(chapter)) {}

bool MangaReaderActivity::opens(const std::string& path) {
  return isArchiveName(path) || (path.rfind(DATA, 0) == 0 && path.size() > 5 && path.compare(path.size() - 5, 5, ".json") == 0);
}

std::unique_ptr<Activity> MangaReaderActivity::open(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                    const std::string& path) {
  Series series;
  if (isArchiveName(path)) {
    // One in the library keeps its place there; any other is only read.
    series.path = path;
    if (const Series* known = MANGA.find(path)) {
      series = *known;
    } else {
      const size_t slash = path.rfind('/');
      series.name = path.substr(slash + 1, path.rfind('.') - slash - 1);
      series.inLibrary = path.rfind(std::string(ROOT) + "/", 0) == 0 && path.find('/', sizeof(ROOT)) == std::string::npos;
    }
  } else {
    const size_t slash = path.rfind('/');
    const Series* known = MANGA.findByMark(path.substr(slash + 1, path.size() - slash - 6));
    if (!known) return nullptr;
    series = *known;
  }
  return makeUniqueNoThrow<MangaReaderActivity>(renderer, mappedInput, std::move(series));
}

void MangaReaderActivity::onEnter() {
  Activity::onEnter();
  LOG_INF("MANGA", "Reading, free %u, largest %u", static_cast<unsigned>(ESP.getFreeHeap()),
          static_cast<unsigned>(ESP.getMaxAllocHeap()));
  series = MANGA.put(series);
  requestUpdate();
}

void MangaReaderActivity::onExit() {
  Activity::onExit();
  if (waitingFor) waitingFor->stop = true;
  if (ahead) ahead->stop = true;
  if (coming.ticket) coming.ticket->stop = true;
  save();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  APP_STATE.readerActivityLoadCount = 0;
  APP_STATE.saveToFile();
}

void MangaReaderActivity::save() {
  if (!opened || chapters.empty() || nothing) return;
  if (dirty.exchange(false)) MANGA.saveProgress(series, progress);
  MANGA.save();
}

// ---------------------------------------------------------------------------------------------- the render task

Extent MangaReaderActivity::screen() const { return {renderer.getScreenWidth(), renderer.getScreenHeight()}; }

void MangaReaderActivity::applyView() {
  view = MANGA.viewFor(progress, series);
  using Orientation = GfxRenderer::Orientation;
  // Which way round follows the setting of the books.
  if (view.turn == Turn::Sideways)
    renderer.setOrientation(SETTINGS.orientation == CrossPointSettings::ORIENTATION::LANDSCAPE_CW
                                ? Orientation::LandscapeClockwise
                                : Orientation::LandscapeCounterClockwise);
  else
    renderer.setOrientation(SETTINGS.orientation == CrossPointSettings::ORIENTATION::INVERTED ? Orientation::PortraitInverted
                                                                                             : Orientation::Portrait);
  for (auto& slot : slots) slot = Slot{};
  if (coming.ticket) coming.ticket->stop = true;
  coming = Coming{};
}

bool MangaReaderActivity::openAll() {
  progress = MANGA.progress(series);
  chapters = MANGA.chapters(series);
  applyView();
  if (chapters.empty()) return false;
  const std::string wanted = startChapter.empty() ? series.chapter.str() : startChapter;
  const auto it = std::find_if(chapters.begin(), chapters.end(), [&](const Chapter& c) { return c.key == wanted; });
  chapter = it == chapters.end() ? 0 : static_cast<int>(it - chapters.begin());
  const auto seen = progress.chapters.find(chapters[chapter].key);
  if (seen != progress.chapters.end()) {
    // One that was read to its end begins again, unless this is where reading stopped.
    if (!seen->second.read || startChapter.empty()) {
      page = seen->second.page;
      if (view.direction != Direction::Down) step = seen->second.at;
    }
  }
  const Source* here = source(chapter);
  if (here && page >= here->count && !(here->online && here->count == 0)) page = std::max(0, here->count - 1);
  if (view.direction == Direction::Down && seen != progress.chapters.end() && page == seen->second.page)
    down = std::max(0, height(page)) * std::min<int>(seen->second.at, 1000) / 1000;
  return true;
}

MangaReaderActivity::Source* MangaReaderActivity::source(const int wanted) {
  if (wanted < 0 || wanted >= static_cast<int>(chapters.size())) return nullptr;
  for (auto& s : sources)
    if (s && s->chapter == wanted) return s.get();
  // The one that is not being read makes room.
  auto& place = sources[0] && sources[0]->chapter == chapter ? sources[1] : sources[0];
  place = makeUniqueNoThrow<Source>();
  if (!place) return nullptr;
  const Chapter& c = chapters[wanted];
  place->chapter = wanted;
  place->online = c.path.empty();
  if (place->online) {
    place->count = pageCount(series, c);
    place->folder = worker::cacheFolder(series, c);
  } else {
    if (!place->files.open(c.path)) LOG_ERR("MANGA", "Cannot open %s", c.path.c_str());
    place->count = place->files.count();
    place->folder = c.path;
  }
  return place.get();
}

MangaReaderActivity::Got MangaReaderActivity::get(const int inChapter, const int number, Slot*& out) {
  out = nullptr;
  for (auto& slot : slots)
    if (slot.chapter == inChapter && slot.page == number && slot.closer == closer) {
      slot.used = ++uses;
      out = &slot;
      return slot.failed ? Got::Failed : Got::Ready;
    }
  Source* from = source(inChapter);
  if (!from || number < 0 || number >= from->count) return Got::Failed;

  const unsigned long startedAt = millis();
  Bytes bytes;
  size_t size = 0;
  Picture ready;
  if (!closer && fromWorker(inChapter, number, ready)) {
    // made while the last page was being drawn
  } else if (from->online) {
    const std::string path = worker::pageFile(from->folder, number);
    if (path.empty()) return Got::Waiting;
    bytes = readWhole(path, size);
  } else {
    bytes = from->files.read(number, size);
  }
  const unsigned long readAt = millis();

  // Room for it: what was not looked at for the longest time goes.
  Slot* place;
  for (;;) {
    size_t held = 0;
    for (const auto& slot : slots) held += slot.picture.bytes();
    place = &*std::min_element(slots.begin(), slots.end(), [](const Slot& a, const Slot& b) { return a.used < b.used; });
    const bool full = place->chapter >= 0;
    *place = Slot{};
    if (held < MOST_READY || !full) break;
  }
  Wish wish;
  wish.screen = screen();
  wish.view = view;
  wish.closer = closer;
  wish.trim = MANGA.prefs.trim;
  place->chapter = inChapter;
  place->page = number;
  place->closer = closer;
  place->used = ++uses;
  if (ready)
    place->picture = std::move(ready);
  else if (bytes)
    place->picture = preparePage(bytes.get(), size, wish);
  place->failed = !place->picture;
  LOG_INF("MANGA", "Page %d: %u KB read in %lu ms, %d x %d ready in %lu ms", number + 1, static_cast<unsigned>(size / 1024),
          readAt - startedAt, place->picture.width, place->picture.height, millis() - readAt);
  out = place;
  return place->failed ? Got::Failed : Got::Ready;
}

// Gives the worker the page that is most likely wanted next.
void MangaReaderActivity::prepareNext() {
  if (view.direction == Direction::Down || closer || turns != 0) return;
  const Source* here = source(chapter);
  const int next = backwards ? page - 1 : page + 1;
  if (!here || next < 0 || next >= here->count || (coming.chapter == chapter && coming.page == next && coming.ticket)) return;
  for (const auto& slot : slots)
    if (slot.chapter == chapter && slot.page == next && !slot.closer) return;
  const std::string file = here->online ? worker::pageFile(here->folder, next) : "";
  if (here->online && file.empty()) return;
  if (coming.ticket) coming.ticket->stop = true;
  if (!here->online && workerPath != here->folder) {
    workerPath = here->folder;
    workerFiles = std::make_shared<PageFiles>();
  }
  Wish wish;
  wish.screen = screen();
  wish.view = view;
  wish.trim = MANGA.prefs.trim;
  coming = Coming{chapter, next, nullptr, std::make_shared<std::atomic<bool>>(false), std::make_shared<Picture>()};
  coming.ticket = worker::ask([wish, next, file, files = here->online ? nullptr : workerFiles, path = here->folder, begun = coming.begun,
                               picture = coming.picture](worker::Ticket&) {
    *begun = true;
    size_t size = 0;
    Bytes bytes;
    if (!files)
      bytes = readWhole(file, size);
    else if (files->count() > 0 || files->open(path))
      bytes = files->read(next, size);
    if (bytes) *picture = preparePage(bytes.get(), size, wish);
    return static_cast<bool>(*picture);
  });
}

bool MangaReaderActivity::fromWorker(const int wantedChapter, const int number, Picture& out) {
  if (!coming.ticket || coming.chapter != wantedChapter || coming.page != number) return false;
  // One that waits behind a download is quicker made here.
  if (!*coming.begun) coming.ticket->stop = true;
  while (*coming.begun && !coming.ticket->done) vTaskDelay(pdMS_TO_TICKS(5));
  if (coming.ticket->done && coming.ticket->good) out = std::move(*coming.picture);
  coming = Coming{};
  return static_cast<bool>(out);
}

// The height of a page of a strip. One that cannot be shown leaves a gap; one from the network is waited for.
int MangaReaderActivity::height(const int number) {
  Slot* slot;
  Got got = get(chapter, number, slot);
  if (got == Got::Waiting) {
    const auto ticket = worker::getPage(series, chapters[chapter], number);
    for (int i = 0; i < 240 && !ticket->done; ++i) vTaskDelay(pdMS_TO_TICKS(50));
    ticket->stop = true;
    got = get(chapter, number, slot);
  }
  return got == Got::Ready ? slot->picture.height : screen().height / 2;
}

void MangaReaderActivity::toChapter(const int wanted, const bool atEnd) {
  if (wanted >= static_cast<int>(chapters.size())) {
    atLastPage = true;
    return;
  }
  if (wanted < 0) return;
  chapter = wanted;
  const Source* here = source(chapter);
  // Of a chapter from a website it is not known yet how many pages it has: show() puts this right.
  page = !atEnd || !here ? 0 : here->online && here->count == 0 ? 9999 : std::max(0, here->count - 1);
  step = atEnd ? -1 : 0;
  down = 0;
  if (atEnd && here && here->count > 0 && view.direction == Direction::Down) {
    down = height(page) - screen().height;
    while (down < 0 && page > 0) down += height(--page);
    down = std::max(0, down);
  }
  if (here && here->online) {
    std::vector<std::string> keep;
    for (int i = chapter - 1; i <= chapter + 1; ++i)
      if (i >= 0 && i < static_cast<int>(chapters.size())) keep.push_back(worker::cacheFolder(series, chapters[i]));
    worker::tidyCache(series, keep);
  }
}

void MangaReaderActivity::moveStrip(const int by) {
  const int high = screen().height, hop = high - high / 12;
  const Source* here = source(chapter);
  const int count = here ? here->count : 0;
  if (by > 0) {
    if (endVisible || count == 0) return toChapter(chapter + 1, false);
    down += hop;
    while (page + 1 < count && down >= height(page)) down -= height(page++);
    int left = height(page) - down;
    for (int next = page + 1; next < count && left < high; ++next) left += height(next);
    if (left < high) down -= high - left;  // the end of the chapter stays at the bottom of the screen
  } else {
    if (page == 0 && down == 0) return toChapter(chapter - 1, true);
    down -= hop;
  }
  while (down < 0 && page > 0) down += height(--page);
  down = std::max(0, down);
}

void MangaReaderActivity::move(const int by) {
  backwards = by < 0;
  if (view.direction == Direction::Down) return moveStrip(by);
  const Source* here = source(chapter);
  const int count = here ? here->count : 0;
  if (by > 0) {
    Slot* slot;
    if (count > 0 && get(chapter, page, slot) == Got::Ready) {
      const int steps = stepsFor(extentOf(slot->picture), screen()).count();
      if (step >= 0 && step + 1 < steps) {
        ++step;
        return;
      }
    }
    step = 0;
    if (page + 1 < count)
      ++page;
    else
      toChapter(chapter + 1, false);
    return;
  }
  if (step > 0) {
    --step;
    return;
  }
  if (page > 0) {
    --page;
    step = -1;
  } else {
    toChapter(chapter - 1, true);
  }
}

void MangaReaderActivity::message(const char* text) {
  renderer.clearScreen();
  const auto lines = renderer.wrappedText(UI_12_FONT_ID, text, renderer.getScreenWidth() - 60, 5);
  int y = (renderer.getScreenHeight() - static_cast<int>(lines.size()) * renderer.getLineHeight(UI_12_FONT_ID)) / 2;
  for (const auto& line : lines) {
    renderer.drawCenteredText(UI_12_FONT_ID, y, line.c_str());
    y += renderer.getLineHeight(UI_12_FONT_ID);
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

bool MangaReaderActivity::show() {
  const Extent size = screen();
  const int panelWidth = renderer.getDisplayWidth();
  const int panelHeight = static_cast<int>(renderer.getDisplayWidth() == size.width ? size.height : size.width);
  const size_t plane = static_cast<size_t>(renderer.getDisplayWidthBytes()) * panelHeight;
  using Orientation = GfxRenderer::Orientation;
  const auto orientation = renderer.getOrientation();
  const Hold hold = orientation == Orientation::Portrait                    ? Hold::Upright
                    : orientation == Orientation::PortraitInverted          ? Hold::UprightTurned
                    : orientation == Orientation::LandscapeCounterClockwise ? Hold::Sideways
                                                                            : Hold::SidewaysTurned;
  Source* here = source(chapter);
  if (here && here->online && here->count == 0) {
    const bool answered = waitingFor && waitingFor->done;
    here->count = pageCount(series, chapters[chapter]);
    if (here->count == 0) {
      const std::string wanted = std::to_string(chapter) + "/";
      if (waitingPage == wanted && waitingFor) {
        if (!answered) return false;
        waitingFor.reset();
        waitingPage.clear();
        missed = true;
        message(worker::online() ? "The pages of this chapter did not come. Tap to try again."
                                 : "There is no Wi-Fi, and this chapter is not on the card.");
        return false;
      }
      if (waitingFor) waitingFor->stop = true;
      if (ahead) ahead->stop = true;
      waitingFor = worker::getPage(series, chapters[chapter], -1);
      waitingPage = wanted;
      message(("Opening " + chapters[chapter].name).c_str());
      return false;
    }
  }
  const int count = here ? here->count : 0;
  if (count == 0) {
    message("There are no pages in this chapter.");
    return false;
  }
  page = std::clamp(page, 0, count - 1);

  Slot* slot = nullptr;
  const bool strip = view.direction == Direction::Down;
  const bool answered = waitingFor && waitingFor->done;  // before looking: the page may come in this moment
  const Got got = get(chapter, page, slot);
  if (got == Got::Waiting) {
    const std::string wanted = std::to_string(chapter) + "/" + std::to_string(page);
    if (waitingPage == wanted && waitingFor) {
      if (!answered) return false;  // asked for, and said so on the screen
      waitingFor.reset();
      waitingPage.clear();
      missed = true;
      message(worker::online() ? "This page did not come. Tap to try again."
                               : "There is no Wi-Fi, and this chapter is not on the card.");
      return false;
    }
    if (waitingFor) waitingFor->stop = true;
    if (ahead) ahead->stop = true;
    waitingFor = worker::getPage(series, chapters[chapter], page);
    waitingPage = wanted;
    message(("Getting page " + std::to_string(page + 1) + " of " + std::to_string(count)).c_str());
    return false;
  }
  waitingPage.clear();
  waitingFor.reset();
  waiting = false;  // or the loop asks for this page once more while it is drawn
  missed = false;
  if (got == Got::Failed && !strip) {
    note.clear();
    message(("Page " + std::to_string(page + 1) + " cannot be shown: its file is damaged or of an unknown kind.").c_str());
    return true;
  }

  if (!planes) planes = takeBytes(plane * 3);
  if (!planes) {
    message(tr(STR_MEMORY_ERROR));
    return false;
  }
  uint8_t* const ink = planes.get();
  memset(ink, 0xFF, plane);
  memset(ink + plane, 0, plane * 2);
  int right = size.width, bottom = size.height;  // where the page ends on the screen
  if (strip) {
    int y = 0, number = page, from = down;
    endVisible = false;
    while (y < size.height && number < count) {
      const int high = height(number);
      Slot* part;
      const int rows = std::min(size.height - y, high - from);
      if (rows > 0 && get(chapter, number, part) == Got::Ready)
        drawPlanes(part->picture, (part->picture.width - size.width) / 2, from, y, rows, hold, panelWidth, panelHeight, ink,
                   ink + plane, ink + plane * 2);
      y += std::max(0, rows);
      from += std::max(0, rows);
      if (from < high) break;
      endVisible = ++number == count;
      from = 0;
    }
    bottom = y;
  } else {
    const Extent extent = extentOf(slot->picture);
    const Steps steps = stepsFor(extent, size);
    if (aim) step = stepAt(closerX, closerY, steps, extent, size, view.direction);
    aim = false;
    if (step < 0 || step >= steps.count()) step = steps.count() - 1;
    const Place at = placeOf(step, steps, extent, size, view.direction);
    drawPlanes(slot->picture, at.x, at.y, 0, size.height, hold, panelWidth, panelHeight, ink, ink + plane, ink + plane * 2);
    right = std::min(size.width, extent.width - at.x);
    bottom = std::min(size.height, extent.height - at.y);
    endVisible = page + 1 == count && step + 1 == steps.count();
  }

  // The number stands only where the page leaves room for it.
  if (MANGA.prefs.numbers) {
    char text[24];
    snprintf(text, sizeof(text), "%d / %d", page + 1, count);
    const int line = renderer.getLineHeight(SMALL_FONT_ID), width = renderer.getTextWidth(SMALL_FONT_ID, text);
    const bool below = size.height - bottom >= line + 4;
    if (below || size.width - right >= width + 12) {
      uint8_t* frame = renderer.getFrameBuffer();
      memcpy(frame, ink, plane);
      renderer.drawText(SMALL_FONT_ID, below ? (size.width - width) / 2 : size.width - width - 6,
                        below ? bottom + (size.height - bottom - line) / 2 : size.height - line - 4, text);
      memcpy(ink, frame, plane);
    }
  }
  note = series.catalog.empty() ? "" : worker::pageNote(here->folder, page);
  prepareNext();
  if (MANGA.prefs.turning == Prefs::Quick || !showPicture(renderer, ink, plane, MANGA.prefs.turning == Prefs::Clean)) {
    ReaderUtils::ReaderRefreshScope scope;
    showPlanes(renderer, ink, plane, pagesUntilFullRefresh);
  }
  return true;
}

// The page in plain black and white, as the ground for a question.
void MangaReaderActivity::drawBehind() {
  if (!planes || !shown) {
    renderer.clearScreen();
    return;
  }
  uint8_t* frame = renderer.getFrameBuffer();
  const size_t plane = static_cast<size_t>(renderer.getDisplayWidthBytes()) *
                       (renderer.getDisplayWidth() == renderer.getScreenWidth() ? renderer.getScreenHeight()
                                                                                : renderer.getScreenWidth());
  const uint8_t *ink = planes.get(), *dark = ink + plane, *grey = dark + plane;
  for (size_t i = 0; i < plane; ++i) frame[i] = static_cast<uint8_t>(ink[i] | (grey[i] & ~dark[i]));
}

void MangaReaderActivity::noteSeen(const bool atEnd) {
  const Source* here = source(chapter);
  Seen& seen = progress.chapters[chapters[chapter].key];
  const bool wasRead = seen.read;
  seen.page = static_cast<uint16_t>(page);
  seen.pages = static_cast<uint16_t>(here ? here->count : 0);
  seen.at = static_cast<uint16_t>(view.direction == Direction::Down ? down * 1000 / std::max(1, height(page))
                                  : closer                          ? 0
                                                                    : std::max(0, step));
  if (atEnd) seen.read = true;
  const bool moved = series.chapter != chapters[chapter].key || !shown;
  series.chapter = chapters[chapter].key;
  MANGA.stoppedAt(series.key(), chapters[chapter], seen, MangaStore::unread(chapters, progress));
  // A long history takes longer to write: then not after every page.
  dirty = true;
  if (moved || seen.read != wasRead || progress.chapters.size() < 100 || page % 8 == 0) {
    MANGA.saveProgress(series, progress);
    dirty = false;
  }
  if (moved || MANGA.all().size() < 60) MANGA.save();
  if (!remembered) {
    // From here on, waking up leads back to this page.
    remembered = true;
    APP_STATE.openEpubPath = MangaStore::progressPath(series);
    APP_STATE.saveToFile();
  }
}

void MangaReaderActivity::lookAhead() {
  const Source* here = source(chapter);
  if (!here) return;
  const int count = here->count;
  if (here->online && page + 1 < count && (!ahead || ahead->done)) {
    int from = page + 1;
    while (from < count && from <= page + AHEAD_ONLINE && !worker::pageFile(here->folder, from).empty()) ++from;
    if (from < count && from <= page + AHEAD_ONLINE) {
      ahead = worker::getPages(series, chapters[chapter], from, std::min(count, page + AHEAD_ONLINE + 1) - from);
      aheadRuns = true;
    }
  }
  Slot* slot;
  if (view.direction == Direction::Down) {
    int ready = -down;
    for (int next = page; next < count && ready < 2 * screen().height && turns == 0; ++next) {
      if (get(chapter, next, slot) != Got::Ready) break;
      ready += slot->picture.height;
    }
    return;
  }
  if (closer) return;
  if (backwards) {
    if (page > 0) get(chapter, page - 1, slot);
  } else if (page + 1 < count) {
    get(chapter, page + 1, slot);
  } else if (chapter + 1 < static_cast<int>(chapters.size())) {
    get(chapter + 1, 0, slot);
  }
}

// Everything that decides what is on the screen.
std::array<int, 10> MangaReaderActivity::state() const {
  return {chapter, page, step, down, closer, closerX, closerY, static_cast<int>(view.direction),
          static_cast<int>(view.turn), static_cast<int>(view.zoom)};
}

void MangaReaderActivity::render(RenderLock&&) {
  if (popup.isActive()) {
    if (!behindDrawn) drawBehind();
    behindDrawn = true;
    popup.processRender(renderer, mappedInput);
    return;
  }
  const bool afterQuestion = behindDrawn;
  behindDrawn = false;
  if (!opened) {
    const bool good = openAll();
    opened = true;
    if (!good) nothing = true;
  }
  if (nothing) {
    message(series.catalog.empty() ? "There is nothing to read here." : "This manga's chapters are not known yet.");
    return;
  }
  if (prepare.exchange(false) && shown && !afterQuestion && !forced && !tapped && !aim && turns == 0 && !waiting &&
      onScreen == state()) {
    if (!ahead || ahead->done) aheadRuns = false;
    return lookAhead();
  }
  if (tapped.exchange(false)) {
    Slot* slot;
    if (view.direction != Direction::Down && get(chapter, page, slot) == Got::Ready) {
      // Closer: the place that was touched. Back again: the part of the page that was looked at.
      const Extent extent = extentOf(slot->picture), size = screen();
      const Place at = placeOf(std::max(0, step), stepsFor(extent, size), extent, size, view.direction);
      closerX = std::clamp(((closer ? size.width / 2 : zoomX.load()) + at.x) * 1000 / extent.width, 0, 1000);
      closerY = std::clamp(((closer ? size.height / 2 : zoomY.load()) + at.y) * 1000 / extent.height, 0, 1000);
      closer = !closer;
      aim = true;
    }
  }
  int by = turns.exchange(0);
  const int askedFor = by;
  for (; by > 0 && !atLastPage; --by) move(1);
  for (; by < 0; ++by) move(-1);
  if (atLastPage && askedFor > 0) return;  // the loop asks what now

  const unsigned long startedAt = millis();
  if (forced) pagesUntilFullRefresh = 1;
  forced = false;
  const bool good = show();
  waiting = static_cast<bool>(waitingFor);
  if (!good) return;
  LOG_INF("MANGA", "Chapter %d page %d step %d shown in %lu ms%s", chapter + 1, page + 1, step, millis() - startedAt,
          afterQuestion ? " after a question" : "");
  noteSeen(endVisible);
  shown = true;
  onScreen = state();
  if (turns == 0 && !popup.isActive()) lookAhead();
}

// ---------------------------------------------------------------------------------------------------- the loop

bool MangaReaderActivity::handleForcedRefresh() {
  forced = true;
  requestUpdate();
  return true;
}

void MangaReaderActivity::turn(const int by, const char* who) {
  cardlog::turned(who, by > 0);
  tappedAt = 0;
  if (!missed.exchange(false)) turns += by;  // otherwise the same page once more
  requestUpdate();
}

void MangaReaderActivity::toggleCloser(const int x, const int y) {
  tappedAt = 0;
  zoomX = x;
  zoomY = y;
  tapped = true;
  haptic_feedback::touchAction(true);
  requestUpdate();
}

void MangaReaderActivity::jump(const int toChapterNumber, const int toPage) {
  {
    RenderLock lock;
    toChapter(std::clamp(toChapterNumber, 0, static_cast<int>(chapters.size()) - 1), false);
    page = std::max(0, toPage);
    closer = false;
  }
  requestUpdate();
}

void MangaReaderActivity::setView(const View& own) {
  {
    RenderLock lock;
    if (view.direction == Direction::Down) step = 0;
    progress.view = own;
    applyView();
    closer = false;
    down = 0;
    step = 0;
    MANGA.saveProgress(series, progress);
  }
  forced = true;
  requestUpdate();
}

void MangaReaderActivity::goToPage() {
  const Source* here = source(chapter);
  const int count = here ? here->count : 0;
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(
      renderer, mappedInput, "Page, 1 to " + std::to_string(count), "", 5, InputType::Text);
  if (!keyboard) return;
  {
    RenderLock lock;
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  startActivityForResult(std::move(keyboard), [this, count](const ActivityResult& result) {
    {
      RenderLock lock;
      applyView();
    }
    forced = true;
    if (!result.isCancelled) {
      const int wanted = atoi(std::get<KeyboardResult>(result.data).text.c_str());
      if (wanted >= 1) return jump(chapter, std::min(wanted, count) - 1);
    }
    requestUpdate();
  });
}

void MangaReaderActivity::openChoice(const int row) {
  View own = progress.view;
  const auto ask = [this](const char* title, const char* const* names, const int count, const int now,
                          std::function<void(int)> then) {
    popup.show(title, names, count, now, std::move(then));
    behindDrawn = false;  // the page again instead of the menu before
  };
  if (row == 0) {
    ask("Reading direction", DIRECTIONS, 4, static_cast<int>(own.direction), [this, own](const int i) mutable {
      own.direction = static_cast<Direction>(i);
      setView(own);
    });
  } else if (row == 1) {
    ask("How the reader is held", TURNS, 3, static_cast<int>(own.turn), [this, own](const int i) mutable {
      own.turn = static_cast<Turn>(i);
      setView(own);
    });
  } else {
    ask("Size of the pages", ZOOMS, 6, static_cast<int>(own.zoom), [this, own](const int i) mutable {
      own.zoom = static_cast<Zoom>(i);
      setView(own);
    });
  }
  requestUpdate();
}

// To the chapters; after waking there is no such page yet.
void MangaReaderActivity::leave() {
  if (activityManager.somethingBehind()) return finish();
  auto list = makeUniqueNoThrow<MangaSeriesActivity>(renderer, mappedInput, series);
  if (!list) return activityManager.goToManga();
  activityManager.replaceActivity(std::move(list));
}

void MangaReaderActivity::showCaption() {
  static const char* const options[] = {"Close"};
  const size_t line = note.find('\n');
  popup.showMessage(note.substr(0, line).c_str(), note.substr(line + 1).c_str(), options, 1, 0, [](int) {});
  behindDrawn = false;
  requestUpdate();
}

void MangaReaderActivity::openMenu() {
  tappedAt = 0;
  if (!opened) return;
  if (nothing) return leave();
  enum Do { Caption, Next, Previous, GoTo, Closer, Halves, Way, Held, Size, List };
  std::vector<std::string> names;
  std::vector<Do> actions;
  const auto add = [&](std::string name, const Do action) {
    names.push_back(std::move(name));
    actions.push_back(action);
  };
  std::string headline;
  {
    RenderLock lock;
    const Source* here = source(chapter);
    headline = "Page " + std::to_string(page + 1) + " of " + std::to_string(here ? here->count : 0);
    if (chapters[chapter].name != series.name) headline = chapters[chapter].name + '\n' + headline;
    if (!note.empty()) {
      const size_t line = note.find('\n');
      headline = note.substr(0, line);
      if (line != std::string::npos) add("Read the caption", Caption);
    }
    if (chapter + 1 < static_cast<int>(chapters.size())) add("Next chapter", Next);
    if (chapter > 0) add("Previous chapter", Previous);
    add("Go to page", GoTo);
    if (view.direction != Direction::Down) add(closer ? "Whole page again" : "Look closer", Closer);
    if (view.direction != Direction::Down) add(view.zoom == Zoom::Bigger ? "Bigger: turn off" : "Bigger", Halves);
    add(std::string("Direction: ") + DIRECTIONS[static_cast<int>(view.direction)], Way);
    add(std::string("Held: ") + TURNS[static_cast<int>(view.turn)], Held);
    add(std::string("Size: ") + ZOOMS[static_cast<int>(view.zoom)], Size);
    add("All chapters", List);
    std::vector<const char*> options;
    for (const auto& name : names) options.push_back(name.c_str());
    popup.show(series.name.c_str(), headline.c_str(), options.data(), static_cast<int>(options.size()), 0,
               [this, actions](const int chosen) {
                 switch (actions[chosen]) {
                   case Caption:
                     return showCaption();
                   case Next:
                     return jump(chapter + 1, 0);
                   case Previous:
                     return jump(chapter - 1, 0);
                   case GoTo:
                     return goToPage();
                   case Closer:
                     return toggleCloser(renderer.getScreenWidth() / 2, renderer.getScreenHeight() / 3);
                   case Halves: {
                     View own = progress.view;
                     own.zoom = view.zoom == Zoom::Bigger ? Zoom::Smart : Zoom::Bigger;
                     return setView(own);
                   }
                   case Way:
                     return openChoice(0);
                   case Held:
                     return openChoice(1);
                   case Size:
                     return openChoice(2);
                   case List:
                     return leave();
                 }
               });
  }
  requestUpdate();
}

void MangaReaderActivity::loop() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return;

  if (atLastPage) {
    static const char* const options[] = {"All chapters", "Stay here"};
    popup.showMessage(series.name.c_str(), "That was the last chapter there is.", options, 2, 0, [this](const int chosen) {
      atLastPage = false;
      if (chosen == 0) leave();
    });
    atLastPage = false;
    requestUpdate();
    return;
  }
  if (aheadRuns && !waiting && shown && millis() - lookedAt > 700) {
    lookedAt = millis();
    prepare = true;
    requestUpdate();
  }
  // A page is on its way: look whether it came.
  if (waiting && millis() - lookedAt > 250) {
    lookedAt = millis();
    requestUpdate();
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && !mappedInput.wasBackGesture()) return leave();
  if (mappedInput.wasMenuGesture() || mappedInput.wasReleased(MappedInputManager::Button::Confirm)) return openMenu();

  const auto buttons = ReaderUtils::detectPageTurn(mappedInput);
  if (buttons.next || buttons.prev) return turn(buttons.prev ? -1 : 1, "button");

  const Direction way = view.direction;
  if (mappedInput.hasTouch() && SETTINGS.touchReaderControls) {
    using Swipe = MappedInputManager::SwipeDir;
    const auto swipe = mappedInput.wasSwipe();
    if (swipe != Swipe::None) {
      const Swipe on = way == Direction::Down ? Swipe::Up : way == Direction::RightToLeft ? Swipe::Right : Swipe::Left;
      const Swipe back = way == Direction::Down ? Swipe::Down : way == Direction::RightToLeft ? Swipe::Left : Swipe::Right;
      if (swipe == on) turn(1);
      if (swipe == back) turn(-1);
      return;
    }
    int x = 0, y = 0;
    if (mappedInput.wasScreenLongPress(x, y)) return toggleCloser(x, y);
    if (mappedInput.wasScreenTapped(x, y)) {
      const int width = renderer.getScreenWidth(), high = renderer.getScreenHeight();
      const bool middle = x >= width / 3 && x < width - width / 3;
      if (middle && y >= high / 4 && y < high - high / 4) {
        // Twice looks closer, once opens the menu.
        if (tappedAt && millis() - tappedAt < DOUBLE_TAP_MS) return toggleCloser(x, y);
        tappedAt = std::max(1ul, millis());
        return;
      }
      haptic_feedback::touchAction();
      if (way == Direction::Down) return turn(y < high / 3 ? -1 : 1);
      if (middle) return turn(1);
      return turn((x < width / 3) == (way == Direction::RightToLeft) ? 1 : -1);
    }
  }
  if (tappedAt && millis() - tappedAt >= DOUBLE_TAP_MS) {
    haptic_feedback::touchAction();
    openMenu();
  }
}
