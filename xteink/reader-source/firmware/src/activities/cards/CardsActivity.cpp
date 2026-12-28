#include "CardsActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "fontIds.h"

namespace {
constexpr char LOG_PATH[] = "/Cards/progress.bin";
constexpr uint32_t LINE = 16;
constexpr unsigned long IDLE_MS = 4000, DOUBLE_TAP_MS = 280;

uint32_t checksum(const uint8_t* p) {
  uint32_t sum = 2166136261u;
  const auto* words = reinterpret_cast<const uint32_t*>(p);
  for (uint32_t i = 0; i < HalDisplay::BUFFER_SIZE / 4; ++i) sum = (sum ^ words[i]) * 16777619u;
  return sum;
}
}  // namespace

// How long the pictures take: added to /Cards/timing.txt when the game closes, only if that file is there already.
static uint32_t watch[3][3];  // per kind of picture: how many, ms on the panel, ms to draw
static uint32_t watchFrom = 0;
struct Stopwatch {
  const int kind;
  const uint32_t from = millis();
  explicit Stopwatch(const cards::Show how) : kind(static_cast<int>(how)) {
    if (kind == 0 && from - watchFrom < 400) watch[0][2] += from - watchFrom;
  }
  ~Stopwatch() {
    ++watch[kind][0];
    watch[kind][1] += millis() - from;
    watchFrom = millis();
  }
  static void write() {
    if (!Storage.exists("/Cards/timing.txt")) return;
    char text[160];
    const int n = snprintf(text, sizeof(text), "move %lu: %lu ms, drawing %lu ms; rest %lu: %lu ms; clean %lu: %lu ms\n",
        watch[0][0], watch[0][1] / std::max<uint32_t>(1, watch[0][0]), watch[0][2] / std::max<uint32_t>(1, watch[0][0]),
        watch[1][0], watch[1][1] / std::max<uint32_t>(1, watch[1][0]), watch[2][0], watch[2][1] / std::max<uint32_t>(1, watch[2][0]));
    HalFile out = Storage.open("/Cards/timing.txt", O_WRONLY | O_APPEND);
    if (out) out.write(text, n);
  }
};

CardsActivity::CardsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Cards", renderer, mappedInput) {}

CardsActivity::~CardsActivity() {
  for (void* block : blocks) heap_caps_free(block);
  if (events) vQueueDelete(events);
}

void CardsActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock;
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
    events = xQueueCreate(4, sizeof(cards::Event));
    game = makeUniqueNoThrow<cards::CardGame>(static_cast<cards::Host&>(*this));
  }
  lastTouch = millis();
  requestUpdate();
}

void CardsActivity::onExit() {
  display.setAnimation(HalDisplay::Animation::Off);
  display.requestResync();  // the next screen starts on clean paper
  if (file) file.close();
  if (log) log.close();
  Stopwatch::write();
  Activity::onExit();
}

// --- Touches (main loop) -------------------------------------------------------------------

void CardsActivity::send(const cards::Do what, const int x, const int y) {
  const cards::Event e{what, static_cast<int16_t>(x), static_cast<int16_t>(y)};
  if (events && xQueueSend(events, &e, 0) == pdTRUE) requestUpdate(true);
}

void CardsActivity::loop() {
  if (leave.exchange(false)) {
    finish();
    return;
  }
  using Button = MappedInputManager::Button;
  using Swipe = MappedInputManager::SwipeDir;
  const unsigned long t = millis();
  int x, y;
  if (failed) {
    if (mappedInput.wasScreenTapped(x, y) || mappedInput.wasBackGesture() || mappedInput.wasReleased(Button::Back) ||
        mappedInput.wasReleased(Button::PageBack))
      finish();
    return;
  }
  if (mappedInput.wasBackGesture() || mappedInput.wasReleased(Button::Back)) {
    send(cards::Do::Back);
  } else if (mappedInput.wasScreenTapped(x, y)) {
    // The second half of a double tap must not press what appears under the finger.
    const bool twice = t - lastTap < DOUBLE_TAP_MS && std::abs(x - tapX) < 50 && std::abs(y - tapY) < 50;
    lastTap = t;
    tapX = x;
    tapY = y;
    if (!twice) send(cards::Do::Tap, x, y);
  } else if (mappedInput.wasReleased(Button::PageForward) || mappedInput.wasReleased(Button::Confirm)) {
    send(cards::Do::Next);
  } else if (mappedInput.wasReleased(Button::PageBack)) {
    send(cards::Do::Previous);
  } else {
    const Swipe swipe = mappedInput.wasSwipe();
    if (swipe == Swipe::Up || swipe == Swipe::Left) send(cards::Do::Up);
    else if (swipe == Swipe::Down || swipe == Swipe::Right) send(cards::Do::Down);
    else {
      if (busy) lastTouch = t;
      if (wantsIdle && t - lastTouch > IDLE_MS && uxQueueMessagesWaiting(events) == 0) {
        lastTouch = t;
        send(cards::Do::Idle);
      }
      return;
    }
  }
  lastTouch = t;
}

// --- The game (render task) ----------------------------------------------------------------

void CardsActivity::message(const char* text) {
  renderer.clearScreen();
  renderer.drawCenteredText(NOTOSANS_16_FONT_ID, 330, text, true);
  renderer.drawCenteredText(NOTOSANS_12_FONT_ID, 380, "Tap to go back", true);
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}

void CardsActivity::render(RenderLock&&) {
  if (failed || leave) return;
  busy = true;
  if (!started) {
    started = true;
    if (!game || !events || !Storage.openFileForRead("CARDS", GAME_PATH, file) || !game->begin()) {
      failed = true;
      message(game && *game->problem() ? game->problem() : "German.cards is not on the card");
      busy = false;
      return;
    }
  } else if (uxQueueMessagesWaiting(events) == 0 && checksum(display.getFrameBuffer()) != shown) {
    game->again();
  }
  cards::Event e;
  while (!hurry && xQueueReceive(events, &e, 0) == pdTRUE) {
    if (!game->handle(e)) {
      leave = true;
      break;
    }
  }
  shown = checksum(display.getFrameBuffer());
  wantsIdle = game->idles();
  busy = false;
}

uint8_t* CardsActivity::frame() { return display.getFrameBuffer(); }

void CardsActivity::show(const cards::Show how) {
  const Stopwatch stopwatch(how);
  if (how == cards::Show::Clean) {
    display.setAnimation(HalDisplay::Animation::Off);
    display.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }
  display.setAnimation(how == cards::Show::Frame ? HalDisplay::Animation::Move : HalDisplay::Animation::Rest);
  display.displayBuffer(HalDisplay::FAST_REFRESH);
  display.setAnimation(HalDisplay::Animation::Off);
}

uint32_t CardsActivity::ms() { return millis(); }

int64_t CardsActivity::now() {
  time_t utc;
  return halClock.utcNow(utc) && utc > 1735689600 ? static_cast<int64_t>(utc) * 1000 : 0;  // since 2025, or not set
}

bool CardsActivity::waiting() { return hurry || uxQueueMessagesWaiting(events) > 0; }

void* CardsActivity::memory(const uint32_t bytes) {
  void* block = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (block) blocks.push_back(block);
  else LOG_ERR("CARDS", "OOM: %lu bytes", static_cast<unsigned long>(bytes));
  return block;
}

bool CardsActivity::read(const uint32_t at, void* out, const uint32_t bytes) {
  return file.seek(at) && file.read(out, bytes) == static_cast<int>(bytes);
}

// A line half written when the battery ran out is cut off, so the next one starts in the right place.
uint32_t CardsActivity::logBytes() {
  if (!Storage.exists(LOG_PATH)) return 0;
  log = Storage.open(LOG_PATH, O_RDWR);
  if (!log) return 0;
  const uint32_t size = log.size(), whole = size / LINE * LINE;
  if (whole != size) {
    LOG_ERR("CARDS", "Cutting %lu stray bytes off the progress", static_cast<unsigned long>(size - whole));
    log.truncate(whole);
    log.flush();
  }
  return whole;
}

bool CardsActivity::readLog(const uint32_t at, void* out, const uint32_t bytes) {
  return log && log.seek(at) && log.read(out, bytes) == static_cast<int>(bytes);
}

bool CardsActivity::addLog(const void* data, const uint32_t bytes) {
  if (log) log.close();
  HalFile out = Storage.open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND);
  const bool ok = out && out.write(data, bytes) == bytes && out.close();
  if (!ok) LOG_ERR("CARDS", "Answer not saved");
  return ok;
}
