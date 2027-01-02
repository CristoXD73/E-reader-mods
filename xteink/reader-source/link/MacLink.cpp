#include "MacLink.h"

#include <SeenGreys.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalMemory.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <fcntl.h>
#include <lwip/sockets.h>
#include <mbedtls/sha256.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Build.generated.h"  // OUR_BUILD: when this program was built
#include "CrossPointSettings.h"
#include "activities/findmy/Beacon.h"
#include "LinkKey.generated.h"  // MACLINK_KEY: 32 bytes, made by xteink/link/key.py, never published
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "util/BookPlaces.h"
#include "SdCardFontSystem.h"
#include "WifiCredentialStore.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "activities/transfer/TransferActivity.h"
#include "components/GreyCovers.h"
#include "components/UITheme.h"
#include "manga/MangaWorker.h"
#include "network/ProtectedPaths.h"
#include "util/BatteryLog.h"
#include "util/BookCacheUtils.h"
#include "util/Unpacker.h"
#include "util/ButtonDent.h"
#include "util/TaskWatchdog.h"
#include "util/Timezones.h"
#include "util/Whereabouts.h"
#include "wordle/WordleDays.h"

#ifdef SIMULATOR
#include <netinet/tcp.h>

#include "SimulatorLifecycle.h"
#else
#include <driver/rtc_io.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <soc/usb_serial_jtag_reg.h>
#include <esp_sntp.h>
#include <nvs.h>

#include "network/FirmwareFlasher.h"
#include "network/OtaBootSwitch.h"
#endif

// In BatteryMonitor.cpp: the charge in 1/256 %.
bool batteryFineLevel(uint16_t& level);

namespace maclink {
namespace {

constexpr size_t MAX_PAYLOAD = 16384;
constexpr size_t SEAL_LEN = 16;
constexpr char HELLO[] = "X4LINK1\n";
constexpr uint32_t IO_TIMEOUT_MS = 10000;
constexpr uint32_t LINGER_MS = 60000;       // stay awake this long after the last command
constexpr uint32_t IDLE_CLOSE_MS = 600000;  // a silent connection is closed after this
constexpr uint32_t SLICE_MS = 20;            // files move in slices this long, so taps and keys are still seen
constexpr uint32_t JOIN_MS = 15000;

RTC_NOINIT_ATTR uint32_t napWakeMagic;
RTC_NOINIT_ATTR uint32_t napMissMagic;
RTC_NOINIT_ATTR uint32_t napMisses;
RTC_DATA_ATTR uint32_t napDueIn;  // seconds of sleep left before the next nap; signals for iPhones come in between
constexpr uint32_t NAP_WAKE_MAGIC = 0x4E415057;
constexpr uint32_t NAP_CALL_MAGIC = 0x4E415043;  // the same start, but a phone or the PC asked for it
constexpr uint32_t CALLED_MS = 60000;            // that long it waits for the caller, with the Wi-Fi
constexpr uint32_t NAP_MISS_MAGIC = 0x4E41504D;

// --- Seal: HMAC-SHA256 -------------------------------------------------------------------

class Seal {
 public:
  Seal() = default;
  Seal(const uint8_t* key, const size_t len) { setKey(key, len); }
  // Keys here are always 32 bytes, so the "hash a long key first" step is not needed.
  void setKey(const uint8_t* key, const size_t len) {
    memset(block_, 0, sizeof(block_));
    memcpy(block_, key, len < sizeof(block_) ? len : sizeof(block_));
  }
  void start() {
    uint8_t pad[64];
    for (size_t i = 0; i < 64; ++i) pad[i] = block_[i] ^ 0x36;
    mbedtls_sha256_init(&ctx_);
    mbedtls_sha256_starts(&ctx_, 0);
    mbedtls_sha256_update(&ctx_, pad, sizeof(pad));
  }
  void add(const void* data, const size_t len) {
    if (len) mbedtls_sha256_update(&ctx_, static_cast<const uint8_t*>(data), len);
  }
  void finish(uint8_t out[32]) {
    uint8_t inner[32];
    uint8_t pad[64];
    mbedtls_sha256_finish(&ctx_, inner);
    mbedtls_sha256_free(&ctx_);
    for (size_t i = 0; i < 64; ++i) pad[i] = block_[i] ^ 0x5c;
    mbedtls_sha256_init(&ctx_);
    mbedtls_sha256_starts(&ctx_, 0);
    mbedtls_sha256_update(&ctx_, pad, sizeof(pad));
    mbedtls_sha256_update(&ctx_, inner, sizeof(inner));
    mbedtls_sha256_finish(&ctx_, out);
    mbedtls_sha256_free(&ctx_);
  }

 private:
  uint8_t block_[64] = {};
  mbedtls_sha256_context ctx_;
};

bool sameBytes(const uint8_t* a, const uint8_t* b, const size_t len) {
  uint8_t diff = 0;
  for (size_t i = 0; i < len; ++i) diff |= a[i] ^ b[i];
  return diff == 0;
}

std::string hex(const uint8_t* data, const size_t len) {
  static constexpr char DIGITS[] = "0123456789abcdef";
  std::string out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; ++i) {
    out += DIGITS[data[i] >> 4];
    out += DIGITS[data[i] & 15];
  }
  return out;
}

// --- State -------------------------------------------------------------------------------

int listenFd = -1;
int udpFd = -1;
int clientFd = -1;
Seal frameSeal;
uint64_t rxCount = 0;
uint64_t txCount = 0;
uint8_t* buffer = nullptr;  // one frame's payload; PSRAM, allocated by the first connection

bool napping = false;
bool everServed = false;
uint32_t lastCommandAt = 0;
uint32_t lastWorkAt = 0;  // the last command that was more than a look at the status
uint32_t lastPersonAt = 0;
uint32_t refuseUntil = 0;
uint32_t awakeUntil = 0;
uint32_t lastCallAt = 0;
bool wantSleep = false;
bool wantFullStart = false;
bool wantRestart = false;
bool cardMissing = false;
bool clockDue = false;       // the internet's time has been asked for
uint32_t lastPassAt = 0;
uint32_t slowestPass = 0;    // the longest that taps had to wait during file work, in ms
bool ourWifi = false;  // this link turned the Wi-Fi on, not a screen
bool pairOpen = false;  // Settings > Network > Pair iPhone is open
void pairTick();

GfxRenderer* screen = nullptr;
MappedInputManager* input = nullptr;

bool reached(const uint32_t deadline) { return static_cast<int32_t>(millis() - deadline) >= 0; }

void dropWork();
[[noreturn]] void restartNow(bool asPowerWake, bool called = false);

// Woken by a call: the Wi-Fi has the radio, and the Bluetooth page turner waits until the caller is gone.
bool called = false;

void closeClient() {
  if (clientFd >= 0) ::close(clientFd);
  clientFd = -1;
  dropWork();
}

void closeSockets() {
  closeClient();
  if (listenFd >= 0) ::close(listenFd);
  if (udpFd >= 0) ::close(udpFd);
  listenFd = udpFd = -1;
}

bool openSockets() {
  if (listenFd < 0) {
    listenFd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd < 0) return false;
    int yes = 1;
    ::setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_ANY);
    at.sin_port = htons(PORT);
    if (::bind(listenFd, reinterpret_cast<sockaddr*>(&at), sizeof(at)) != 0 || ::listen(listenFd, 2) != 0) {
      LOG_ERR("LINK", "Cannot listen on %u: %d", PORT, errno);
      ::close(listenFd);
      listenFd = -1;
      return false;
    }
    ::fcntl(listenFd, F_SETFL, ::fcntl(listenFd, F_GETFL, 0) | O_NONBLOCK);
  }
  if (udpFd < 0) {
    udpFd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (udpFd < 0) return true;  // the link works without it, it is only harder to find
    int yes = 1;
    ::setsockopt(udpFd, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_ANY);
    at.sin_port = htons(PORT);
    if (::bind(udpFd, reinterpret_cast<sockaddr*>(&at), sizeof(at)) != 0) {
      ::close(udpFd);
      udpFd = -1;
      return true;
    }
    ::fcntl(udpFd, F_SETFL, ::fcntl(udpFd, F_GETFL, 0) | O_NONBLOCK);
  }
  return true;
}

void say(const sockaddr_in& to) {
  char text[64];
  const int len = snprintf(text, sizeof(text), "X4LINK1 %s %s%s", napping ? "nap" : "awake", CROSSPOINT_VERSION,
                           pairOpen ? " pair" : "");
  ::sendto(udpFd, text, static_cast<size_t>(len), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
}

// Calls out to the whole network, so a waiting Mac hears that the reader is up.
void callOut() {
  if (udpFd < 0) return;
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
  to.sin_port = htons(MAC_PORT);
  say(to);
  lastCallAt = millis();
}

void answerProbes() {
  if (udpFd < 0) return;
  for (int i = 0; i < 4; ++i) {
    char text[16] = {};
    sockaddr_in from{};
    socklen_t fromLen = sizeof(from);
    const int got = ::recvfrom(udpFd, text, sizeof(text) - 1, 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
    if (got <= 0) return;
    if (strcmp(text, "X4LINK?") == 0 || strcmp(text, "X4PAIR?") == 0) say(from);
  }
}

// --- Frames: length (4), type (1), payload, seal (16) --------------------------------------

bool receiveAll(void* out, size_t len, const uint32_t timeoutMs) {
  auto* at = static_cast<uint8_t*>(out);
  uint32_t last = millis();
  while (len > 0) {
    const int got = ::recv(clientFd, at, len, 0);
    if (got > 0) {
      at += got;
      len -= static_cast<size_t>(got);
      last = millis();
      continue;
    }
    if (got == 0) return false;
    if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false;
    if (millis() - last > timeoutMs) return false;
    resetTaskWatchdogIfSubscribed();
    delay(1);
  }
  return true;
}

bool sendAll(const void* data, size_t len) {
  auto* at = static_cast<const uint8_t*>(data);
  uint32_t last = millis();
  while (len > 0) {
    const int sent = ::send(clientFd, at, len, 0);
    if (sent > 0) {
      at += sent;
      len -= static_cast<size_t>(sent);
      last = millis();
      continue;
    }
    if (sent < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR && errno != ENOMEM) return false;
    if (millis() - last > IO_TIMEOUT_MS) return false;
    resetTaskWatchdogIfSubscribed();
    delay(1);
  }
  return true;
}

void sealFrame(const char direction, const uint64_t count, const uint8_t head[5], const uint8_t* payload,
               const size_t len, uint8_t out[32]) {
  uint8_t prefix[9];
  prefix[0] = static_cast<uint8_t>(direction);
  for (int i = 0; i < 8; ++i) prefix[1 + i] = static_cast<uint8_t>(count >> (8 * i));
  frameSeal.start();
  frameSeal.add(prefix, sizeof(prefix));
  frameSeal.add(head, 5);
  frameSeal.add(payload, len);
  frameSeal.finish(out);
}

bool sendFrame(const char type, const void* payload, const size_t len) {
  uint8_t head[5] = {static_cast<uint8_t>(len), static_cast<uint8_t>(len >> 8), static_cast<uint8_t>(len >> 16),
                     static_cast<uint8_t>(len >> 24), static_cast<uint8_t>(type)};
  uint8_t seal[32];
  sealFrame('R', txCount++, head, static_cast<const uint8_t*>(payload), len, seal);
  return sendAll(head, sizeof(head)) && sendAll(payload, len) && sendAll(seal, SEAL_LEN);
}

enum class Got : uint8_t { Nothing, Frame, Lost };

// The frame that is coming in; its payload goes to `buffer`.
struct Incoming {
  uint8_t head[5];
  uint8_t seal[SEAL_LEN];
  size_t at = 0;  // bytes here so far
} incoming;

// Takes what has arrived, without waiting for the rest.
// Lost: the connection is gone, or the frame was not made with the key.
Got receiveFrame(char& type, size_t& len) {
  constexpr size_t HEAD = sizeof(incoming.head);
  while (true) {
    len = 0;
    if (incoming.at >= HEAD) {
      const uint8_t* h = incoming.head;
      len = h[0] | (h[1] << 8) | (h[2] << 16) | (static_cast<size_t>(h[3]) << 24);
      if (len > MAX_PAYLOAD) return Got::Lost;
    }
    uint8_t* to;
    size_t want;
    if (incoming.at < HEAD) {
      to = incoming.head + incoming.at;
      want = HEAD - incoming.at;
    } else if (incoming.at < HEAD + len) {
      to = buffer + (incoming.at - HEAD);
      want = HEAD + len - incoming.at;
    } else if (incoming.at < HEAD + len + SEAL_LEN) {
      to = incoming.seal + (incoming.at - HEAD - len);
      want = HEAD + len + SEAL_LEN - incoming.at;
    } else {
      incoming.at = 0;
      uint8_t ours[32];
      sealFrame('M', rxCount++, incoming.head, buffer, len, ours);
      if (!sameBytes(ours, incoming.seal, SEAL_LEN)) {
        LOG_ERR("LINK", "Bad seal, closing");
        return Got::Lost;
      }
      type = static_cast<char>(incoming.head[4]);
      return Got::Frame;
    }
    const int got = ::recv(clientFd, to, want, 0);
    if (got > 0) {
      incoming.at += static_cast<size_t>(got);
      lastCommandAt = millis();
      continue;
    }
    if (got == 0) return Got::Lost;
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? Got::Nothing : Got::Lost;
  }
}

bool reply(const JsonDocument& doc) {
  std::string text;
  serializeJson(doc, text);
  return sendFrame('J', text.data(), text.size());
}

bool ok() {
  JsonDocument doc;
  doc["ok"] = true;
  return reply(doc);
}

bool fail(const char* why) {
  JsonDocument doc;
  doc["error"] = why;
  return reply(doc);
}

bool handshake() {
  uint8_t mine[16];
  uint8_t theirs[16];
  uint8_t proof[32];
  uint8_t expected[32];
  esp_fill_random(mine, sizeof(mine));
  if (!sendAll(HELLO, sizeof(HELLO) - 1) || !sendAll(mine, sizeof(mine))) return false;
  if (!receiveAll(theirs, sizeof(theirs), 1500) || !receiveAll(proof, sizeof(proof), 1500)) return false;

  Seal master(MACLINK_KEY, sizeof(MACLINK_KEY));
  master.start();
  master.add("mac", 3);
  master.add(mine, sizeof(mine));
  master.add(theirs, sizeof(theirs));
  master.finish(expected);
  if (!sameBytes(expected, proof, sizeof(proof))) {
    LOG_ERR("LINK", "Someone tried to connect without the key");
    refuseUntil = millis() + 3000;
    return false;
  }
  master.start();
  master.add("reader", 6);
  master.add(theirs, sizeof(theirs));
  master.add(mine, sizeof(mine));
  master.finish(proof);
  if (!sendAll(proof, sizeof(proof))) return false;

  master.start();
  master.add("session", 7);
  master.add(mine, sizeof(mine));
  master.add(theirs, sizeof(theirs));
  master.finish(expected);
  frameSeal.setKey(expected, sizeof(expected));
  rxCount = txCount = 0;
  incoming.at = 0;
  return true;
}

// --- After an update: go back if the new program keeps crashing ------------------------------

#ifndef SIMULATOR
uint8_t readTrial() {
  nvs_handle_t handle;
  uint8_t value = 0;
  if (nvs_open("x4link", NVS_READONLY, &handle) != ESP_OK) return 0;
  if (nvs_get_u8(handle, "trial", &value) != ESP_OK) value = 0;
  nvs_close(handle);
  return value;
}

void writeTrial(const uint8_t value) {
  nvs_handle_t handle;
  if (nvs_open("x4link", NVS_READWRITE, &handle) != ESP_OK) return;
  if (nvs_set_u8(handle, "trial", value) == ESP_OK) nvs_commit(handle);
  nvs_close(handle);
}

void updateIsGood() {
  static bool done = false;
  if (done) return;
  done = true;
  if (readTrial() != 0) writeTrial(0);
}
#else
void updateIsGood() {}
#endif

// --- Files -------------------------------------------------------------------------------

// The Wi-Fi password and other sign-ins stay on the reader, out of reach even with the key.
bool pathAllowed(const char* path) {
  return path && path[0] == '/' && strstr(path, "..") == nullptr && !protectedpaths::isSensitivePath(path);
}

bool isFolder(const char* path) {
  HalFile file = Storage.open(path);
  return file && file.isDirectory();
}

void fileChanged(const char* path) {
  if (strcmp(path, findbeacon::KEY_PATH) == 0) findbeacon::loadKey();
  sleepImageChanged(path);
  if (library::isLibraryBookFile(path)) library::markLibraryIndexDirty();
  if (strncmp(path, "/fonts/", 7) == 0 || strncmp(path, "/.fonts/", 8) == 0) sdFontSystem.markRegistryDirty();
}

bool makeParents(const std::string& path) {
  const size_t slash = path.rfind('/');
  return slash == 0 || slash == std::string::npos || Storage.ensureDirectoryExists(path.substr(0, slash).c_str());
}

// Work on a file that can take long. The main loop does it slice by slice.
enum class Work : uint8_t {
  Take,   // a file from the Mac, written next to its final place
  Unpack, // it was sent small: makes the whole one out of it, next to it
  Check,  // read back from the card and compared; only then it takes the old one's place
  Hash,   // the SHA-256 of a file as the card gives it back now
  Give,   // a file to the Mac
};

struct Job {
  Work work;
  HalFile file;
  std::string path;
  std::string part;
  std::string sha;
  size_t size = 0;
  size_t done = 0;
  size_t whole = 0;  // sent small: the size it has unpacked; else 0
  bool patch = false;
  std::unique_ptr<Unpacker> unpacker;
  uint32_t toldAt = 0;
  bool written = true;
  int told = 0;
  mbedtls_sha256_context hash;

  explicit Job(const Work kind) : work(kind) { mbedtls_sha256_init(&hash); }
  ~Job() { mbedtls_sha256_free(&hash); }
  Job(const Job&) = delete;
  Job& operator=(const Job&) = delete;
};

std::unique_ptr<Job> job;

// --- The screen for what is arriving. The main loop writes, the drawing task reads. ---
constexpr char UPDATE_FILE[] = "/update.bin";
constexpr size_t WORTH_A_SCREEN = 2u << 20;  // smaller files are here before the screen is drawn
using Stage = Arrival::Stage;
std::atomic<Stage> arrivalStage{Stage::Done};
std::atomic<int> arrivalPercent{0};
std::atomic<bool> arrivalIsUpdate{false};
std::atomic<uint32_t> arrivalSince{0};
char arrivalName[96] = "";
portMUX_TYPE arrivalNameLock = portMUX_INITIALIZER_UNLOCKED;
bool arrivalUp = false;
bool arrivalHidden = false;

void arrivalNow(const Stage stage, const int percent) {
  arrivalPercent = percent;
  arrivalStage = stage;
  arrivalSince = millis();
}

void showArrival(const std::string& path, const size_t size) {
  const bool update = path == UPDATE_FILE;
  if (arrivalHidden && millis() - arrivalSince > 15000) arrivalHidden = false;
  if (update) arrivalHidden = false;
  if (napping || !screen || !input || arrivalHidden || (!update && !arrivalUp && size < WORTH_A_SCREEN) ||
      activityManager.requiresExclusiveStorageLoop()) {
    return;
  }
  const size_t slash = path.rfind('/');
  std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  const size_t dot = name.rfind('.');
  if (dot != std::string::npos && dot > 0) name.resize(dot);
  portENTER_CRITICAL(&arrivalNameLock);
  strlcpy(arrivalName, name.c_str(), sizeof(arrivalName));
  portEXIT_CRITICAL(&arrivalNameLock);
  arrivalIsUpdate = update;
  arrivalNow(Stage::Receiving, 0);
  if (arrivalUp) return;
  arrivalUp = true;
  activityManager.pushActivity(std::make_unique<TransferActivity>(*screen, *input));
}

// Taking is most of the way, reading back from the card the rest; an update still has to be installed after that.
void arrivalMoved() {
  if (!job || job->size == 0 || (job->work != Work::Take && job->work != Work::Check)) return;
  const int part = static_cast<int>(static_cast<uint64_t>(job->done) * 100 / job->size);
  const bool update = arrivalIsUpdate;
  const int percent = job->work == Work::Take ? part * (update ? 45 : 90) / 100
                                              : (update ? 45 + part * 5 / 100 : 90 + part / 10);
  arrivalPercent = percent;
  arrivalSince = millis();
}

// Given up halfway: nothing of it stays on the card.
void dropWork() {
  if (!job) return;
  if (job->work == Work::Take || job->work == Work::Unpack || job->work == Work::Check) arrivalNow(Stage::Failed, 0);
  job->file.close();
  job->unpacker.reset();
  if (!job->part.empty()) Storage.remove(job->part.c_str());
  if (job->whole > 0) Storage.remove((job->path + ".whole").c_str());
  job.reset();
}

bool failWork(const char* why) {
  dropWork();
  return fail(why);
}

bool startReading(const char* path) {
  if (!Storage.openFileForRead("LINK", path, job->file)) return false;
  job->size = job->file.fileSize();
  job->done = 0;
  mbedtls_sha256_starts(&job->hash, 0);
  return true;
}

bool finishWork() {
  job->file.close();
  JsonDocument doc;
  doc["ok"] = true;
  if (job->work == Work::Give) {
    doc["size"] = job->size;
    job.reset();
    return reply(doc);
  }
  uint8_t digest[32];
  mbedtls_sha256_finish(&job->hash, digest);
  const std::string stored = hex(digest, sizeof(digest));
  if (job->work == Work::Hash) {
    doc["sha256"] = stored;
    doc["size"] = job->size;
    job.reset();
    return reply(doc);
  }
  if (stored != job->sha) return failWork("the card gave back something else than was written");
  if (Storage.exists(job->path.c_str())) clearReplacedBook(job->path);
  if (!Storage.replaceFile(job->part.c_str(), job->path.c_str())) return failWork("cannot put the file in its place");
  fileChanged(job->path.c_str());
  RECENT_BOOKS.addArrived(job->path);
  arrivalNow(arrivalIsUpdate ? Stage::Ready : Stage::Done, arrivalIsUpdate ? 50 : 100);
  job.reset();
  return reply(doc);
}

// The program that is running, to build the next one out of. The simulator has a file for it.
constexpr size_t IMAGE_NAME_AT = 176;  // the 32 bytes in the image that tell one build from another
bool readRunning(const size_t at, uint8_t* out, const size_t length) {
#ifdef SIMULATOR
  HalFile file;
  return Storage.openFileForRead("LINK", "/running.bin", file) && file.seek(at) &&
         file.read(out, length) == static_cast<int>(length);
#else
  const esp_partition_t* running = esp_ota_get_running_partition();
  return running && at <= running->size && length <= running->size - at && esp_partition_read(running, at, out, length) == ESP_OK;
#endif
}

bool startReadingWhole() {
  const size_t whole = job->whole > 0 ? job->whole : job->size;
  job->work = Work::Check;
  if (!startReading(job->part.c_str()) || job->size != whole) return failWork("the card did not keep the whole file");
  return true;
}

bool stepUnpack() {
  for (int i = 0; i < 4 && !job->unpacker->finished(); ++i)
    if (!job->unpacker->step()) return failWork("that could not be unpacked");
  resetTaskWatchdogIfSubscribed();
  if (!job->unpacker->finished()) {
    if (millis() - job->toldAt < 5000) return true;  // the Mac gives up on a silent reader
    job->toldAt = millis();
    JsonDocument doc;
    doc["percent"] = static_cast<int>(static_cast<uint64_t>(job->unpacker->written()) * 100 / job->whole);
    return reply(doc);
  }
  job->unpacker.reset();
  Storage.remove(job->part.c_str());
  job->part = job->path + ".whole";
  return startReadingWhole();
}

// One piece of Unpack, Check, Hash or Give.
bool stepWork() {
  if (job->work == Work::Unpack) return stepUnpack();
  if (job->done < job->size) {
    const bool give = job->work == Work::Give;
    const int got = job->file.read(buffer, give ? 4096 : MAX_PAYLOAD);
    if (got <= 0) return failWork("the card stopped reading");
    if (give) {
      if (!sendFrame('D', buffer, static_cast<size_t>(got))) return false;
    } else {
      mbedtls_sha256_update(&job->hash, buffer, static_cast<size_t>(got));
    }
    job->done += static_cast<size_t>(got);
    arrivalMoved();
    resetTaskWatchdogIfSubscribed();
    if (job->done < job->size) {
      // The Mac gives up on a silent reader, and checking a big file takes a while.
      const int percent = static_cast<int>(static_cast<uint64_t>(job->done) * 100 / job->size);
      if (give || job->size < 8u << 20 || percent < job->told + 20) return true;
      job->told = percent;
      JsonDocument doc;
      doc["percent"] = percent;
      return reply(doc);
    }
  }
  return finishWork();
}

bool doList(const char* path) {
  HalFile dir = Storage.open(path);
  if (!dir || !dir.isDirectory()) return fail("no such folder");
  std::string lines;
  char name[256];
  size_t count = 0;
  for (HalFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    name[0] = '\0';
    entry.getName(name, sizeof(name));
    JsonDocument doc;
    doc["name"] = name;
    doc["dir"] = entry.isDirectory();
    doc["size"] = entry.isDirectory() ? 0 : static_cast<uint32_t>(entry.fileSize());
    entry.close();
    std::string line;
    serializeJson(doc, line);
    if (lines.size() + line.size() + 1 > MAX_PAYLOAD) {
      if (!sendFrame('D', lines.data(), lines.size())) return false;
      lines.clear();
    }
    lines += line;
    lines += '\n';
    ++count;
    resetTaskWatchdogIfSubscribed();
  }
  if (!lines.empty() && !sendFrame('D', lines.data(), lines.size())) return false;
  JsonDocument done;
  done["ok"] = true;
  done["count"] = count;
  return reply(done);
}

bool doRead(const char* path, const Work work) {
  if (isFolder(path)) return fail("that is a folder");
  job = std::make_unique<Job>(work);
  return startReading(path) ? true : failWork("no such file");
}

// Everything is here: now see what the card really kept.
bool startCheck() {
  if (!job->file.close()) job->written = false;
  if (!job->written) return failWork("the card stopped writing");
  if (job->whole == 0) return startReadingWhole();
  job->work = Work::Unpack;
  job->toldAt = millis();
  job->unpacker = std::make_unique<Unpacker>();
  return job->unpacker->begin(job->part, job->path + ".whole", job->whole, job->patch ? readRunning : Unpacker::ReadOld())
             ? true
             : failWork("no room to unpack that");
}

// packed: how many bytes come over, when it is less than the file; patch: made out of the program that is running.
bool doPut(const std::string& path, const size_t size, const std::string& sha, const size_t packed, const bool patch) {
  if (isFolder(path.c_str())) return fail("that is a folder");
  if (!makeParents(path)) return fail("cannot make the folder");
  job = std::make_unique<Job>(Work::Take);
  job->path = path;
  job->sha = sha;
  job->size = packed > 0 ? packed : size;
  job->whole = packed > 0 ? size : 0;
  job->patch = patch;
  const std::string part = path + ".part";
  if (!Storage.openFileForWrite("LINK", part, job->file)) return failWork("the card does not take a new file");
  job->part = part;
  showArrival(path, size);
  JsonDocument go;
  go["go"] = true;
  return reply(go) && (size > 0 || startCheck());
}

// The next piece of the file that the Mac is sending.
bool takePiece(const size_t len) {
  if (len == 0 || job->done + len > job->size) return false;
  // After a failed write the rest is still read, so the answer reaches the Mac.
  if (job->written && job->file.write(buffer, len) != len) job->written = false;
  job->done += len;
  arrivalMoved();
  resetTaskWatchdogIfSubscribed();
  return job->done < job->size || startCheck();
}

bool doRemove(const char* path, const bool recursive) {
  if (strcmp(path, "/") == 0) return fail("not the whole card");
  if (!Storage.exists(path)) return fail("no such file");
  bool removed;
  if (isFolder(path)) {
    if (!recursive) {
      HalFile dir = Storage.open(path);
      HalFile entry = dir.openNextFile();
      if (entry) return fail("that folder is not empty");
    }
    removed = recursive ? Storage.removeDir(path) : Storage.rmdir(path);
  } else {
    removed = removeBookFile(path);
    RECENT_BOOKS.removeByPath(path);
  }
  fileChanged(path);
  return removed ? ok() : fail("cannot delete that");
}

bool doMove(const char* from, const char* to) {
  if (!Storage.exists(from)) return fail("no such file");
  if (Storage.exists(to)) return fail("there is already something with that name");
  if (!makeParents(to)) return fail("cannot make the folder");
  if (!isFolder(from)) {
    clearBookCache(from);
    RECENT_BOOKS.removeByPath(from);
  }
  if (!Storage.rename(from, to)) return fail("cannot rename that");
  fileChanged(from);
  fileChanged(to);
  return ok();
}

// --- Settings ----------------------------------------------------------------------------

bool doGetSettings() {
  JsonDocument doc;
  SETTINGS.toJson(doc);
  std::string text;
  serializeJson(doc, text);
  for (size_t at = 0; at < text.size(); at += MAX_PAYLOAD) {
    if (!sendFrame('D', text.data() + at, std::min(MAX_PAYLOAD, text.size() - at))) return false;
  }
  return ok();
}

bool doSetSettings(JsonObjectConst values) {
  JsonDocument doc;
  SETTINGS.toJson(doc);
  for (JsonPairConst value : values) {
    if (doc[value.key()].isNull()) return fail((std::string("no such setting: ") + value.key().c_str()).c_str());
    doc[value.key()] = value.value();
  }
  if (!SETTINGS.fromJson(doc.as<JsonVariantConst>()) || !SETTINGS.saveToFile()) return fail("cannot save the settings");
  timezones::applyToClock();
  if (!napping) {
    I18N.setLanguage(static_cast<Language>(SETTINGS.language));
    RenderLock lock;
    UITheme::getInstance().reload();
  }
  if (!napping) activityManager.requestUpdate();
  return ok();
}

// --- Screen and touch ----------------------------------------------------------------------

// greys: the caller can take two planes (low, then high bit) with the panel's real greys; without, one with dots.
// seen: the mark of the picture it has already; the same one is not sent again.
bool doScreen(const bool greys, const uint32_t seen) {
  const size_t size = display.getBufferSize();
  auto* copy = static_cast<uint8_t*>(heap_caps_malloc(greys ? size * 2 : size, MALLOC_CAP_SPIRAM));
  if (!copy) return fail("not enough memory");
  size_t planes = 1;
  {
    RenderLock lock;
    const uint8_t* frame = display.getFrameBuffer();
    if (greys && seengreys::low()) {
      planes = 2;
      memcpy(copy, seengreys::low(), size);
      memcpy(copy + size, seengreys::high(), size);
    } else {
      memcpy(copy, frame, size);
      if (greys) {
        memcpy(copy + size, frame, size);
        if (greycovers::intoPlanes(frame, copy, copy + size)) planes = 2;
      } else {
        greycovers::intoCopy(frame, copy);
      }
      // In dark mode the page is turned over on its way to the panel: send it the way it looks.
      if (display.isInverted())
        for (size_t i = 0; i < size * planes; ++i) copy[i] = static_cast<uint8_t>(~copy[i]);
    }
  }
  JsonDocument head;
  head["width"] = display.getDisplayWidth();
  head["height"] = display.getDisplayHeight();
  head["orientation"] = static_cast<int>(screen->getOrientation());
  head["screen"] = activityManager.currentScreenName();
  bool same = false;
  if (greys) {
    uint32_t mark = 2166136261u + static_cast<uint32_t>(screen->getOrientation()) + planes * 16;
    for (size_t i = 0; i + 4 <= size * planes; i += 4) {
      uint32_t word;
      memcpy(&word, copy + i, 4);
      mark = (mark ^ word) * 16777619u;
      mark ^= mark >> 15;
    }
    if (mark == 0) mark = 1;
    same = mark == seen;
    head["planes"] = planes;
    head["mark"] = mark;
    head["same"] = same;
    uint8_t levels[4];
    display.imageGrayLevels(levels);
    for (const uint8_t level : levels) head["levels"].add(level);
  }
  bool sent = reply(head);
  for (size_t at = 0; !same && sent && at < size * planes; at += MAX_PAYLOAD) {
    sent = sendFrame('D', copy + at, std::min(MAX_PAYLOAD, size * planes - at));
  }
  heap_caps_free(copy);
  return sent && ok();
}

// From a place on the screen as it is shown (0..1 from the top left) to the panel's own axes.
void toPanel(const float fx, const float fy, float& nx, float& ny) {
  nx = fx;
  ny = fy;
  switch (screen->getOrientation()) {
    case GfxRenderer::Portrait:
      nx = fy;
      ny = 1.0f - fx;
      break;
    case GfxRenderer::PortraitInverted:
      nx = 1.0f - fy;
      ny = fx;
      break;
    case GfxRenderer::LandscapeClockwise:
      nx = 1.0f - fx;
      ny = 1.0f - fy;
      break;
    default:
      break;
  }
}

bool onScreen(const float v) { return v >= 0.0f && v <= 1.0f; }

bool doTouch(JsonDocument& request, const bool swipe) {
  const float x = request["x"] | -1.0f;
  const float y = request["y"] | -1.0f;
  const float x2 = request["x2"] | x;
  const float y2 = request["y2"] | y;
  if (!onScreen(x) || !onScreen(y) || !onScreen(x2) || !onScreen(y2)) return fail("that is not on the screen");
  float ax, ay, bx, by;
  toPanel(x, y, ax, ay);
  toPanel(x2, y2, bx, by);
  const unsigned long ms = request["ms"] | 0UL;  // with a swipe: hold first, then drag
  const bool taken = !swipe ? gpio.injectTap(ax, ay, ms)
                     : ms   ? gpio.injectDrag(ax, ay, bx, by, ms)
                            : gpio.injectSwipe(ax, ay, bx, by);
  return taken ? ok() : fail("the last touch is not finished");
}

bool doKey(const std::string& key) {
  const RemoteButton button = key == "confirm" ? RemoteButton::Confirm
                              : key == "back"  ? RemoteButton::Back
                              : key == "next"  ? RemoteButton::Next
                              : key == "prev"  ? RemoteButton::Previous
                                               : RemoteButton::None;
  if (button == RemoteButton::None) return fail("no such key");
  return input->injectRemoteClick(button) ? ok() : fail("a button is being pressed");
}

bool doOpen(const std::string& what) {
  if (what == "home") {
    activityManager.goHome();
  } else if (what == "library") {
    activityManager.goToLibrary();
  } else if (what == "manga") {
    activityManager.goToManga();
  } else if (what == "wordle") {
    activityManager.goToWordle();
  } else if (what == "apps") {
    activityManager.goToApps();
  } else if (what == "librarycard") {
    activityManager.goToLibraryCard();
  } else if (what == "findmy") {
    activityManager.goToFindMy();
  } else if (what == "battery") {
    activityManager.goToBattery();
  } else if (what == "sleeppic") {
    activityManager.goToSleepPictures();
  } else if (what == "pins") {
    activityManager.goToPins();
  } else if (what == "files") {
    activityManager.goToFileBrowser();
  } else if (what == "settings") {
    activityManager.goToSettings();
  } else if (pathAllowed(what.c_str()) && Storage.exists(what.c_str()) && !isFolder(what.c_str())) {
    activityManager.goToReader(what);
  } else {
    return fail("no such book or screen");
  }
  return ok();
}

// --- Everything else -----------------------------------------------------------------------

bool doStatus() {
  JsonDocument doc;
  doc["ok"] = true;
  doc["version"] = CROSSPOINT_VERSION " " OUR_BUILD;
  doc["state"] = napping ? "nap" : "awake";
  if (!napping) {
    doc["screen"] = activityManager.currentScreenName();
    doc["idle"] = (millis() - lastPersonAt) / 1000;  // seconds since somebody touched it
    uint8_t greys[4];
    display.imageGrayLevels(greys);
    doc["greys"] = String(greys[1]) + "," + String(greys[2]);
  }
  doc["battery"] = powerManager.getBatteryPercentage();
  doc["cable"] = gpio.isUsbConnected();
  doc["signal"] = WiFi.RSSI();
  doc["up"] = millis() / 1000;
  doc["beacon"] = findbeacon::ready();
  doc["signals"] = findbeacon::sent();
  doc["hearsPhone"] = true;
  doc["card"] = !cardMissing;
  if (!cardMissing) doc["cardSize"] = static_cast<double>(Storage.sdTotalBytes());
  const auto heap = HalMemory::getInternalHeap();
  doc["freeMemory"] = heap.freeBytes;
  doc["lowestMemory"] = heap.minFreeBytes;
  doc["slowest"] = slowestPass;
  doc["downloads"] = cardMissing ? 0 : manga::worker::left();
  doc["downloading"] = manga::worker::working();
  doc["packed"] = true;  // "put" takes files that were made small
  uint8_t image[32];
  if (readRunning(IMAGE_NAME_AT, image, sizeof(image))) doc["image"] = hex(image, sizeof(image));
  slowestPass = 0;
#ifndef SIMULATOR
  const esp_partition_t* running = esp_ota_get_running_partition();
  doc["slot"] = running ? running->label : "?";
#endif
  return reply(doc);
}

struct DownloadsRest {
  DownloadsRest() { manga::worker::hold(true); }
  ~DownloadsRest() { manga::worker::hold(false); }
};

bool doUpdate(const char* path) {
  // Writing the program stops everything for moments; with a download beside it the watchdog restarts the reader.
  const DownloadsRest rest;
  for (const uint32_t from = millis(); !manga::worker::still();) {
    if (millis() - from > 25000) return fail("a download does not end; try again");
    resetTaskWatchdogIfSubscribed();
    delay(10);
  }
#ifdef SIMULATOR
  (void)path;
  return fail("the simulator has no program slots");
#else
  const auto progress = [](const size_t written, const size_t total, void* ctx) {
    auto* last = static_cast<int*>(ctx);
    const int percent = static_cast<int>(written * 100 / total);
    resetTaskWatchdogIfSubscribed();
    const int whole = 50 + percent / 2;
    if (arrivalUp && whole >= arrivalPercent + 5) {
      arrivalNow(Stage::Installing, whole);
      activityManager.requestUpdate(true);  // the main loop is busy here
    }
    if (percent < *last + 10) return;
    *last = percent;
    JsonDocument doc;
    doc["percent"] = percent;
    reply(doc);
  };
  int last = 0;
  HalPowerManager::Lock fullSpeed;
  if (arrivalUp) {
    arrivalNow(Stage::Installing, 50);
    activityManager.requestUpdate(true);
  }
  const auto result = firmware_flash::flashFromSdPath(path, progress, &last);
  if (result != firmware_flash::Result::OK) {
    arrivalNow(Stage::Failed, 0);
    return fail(firmware_flash::resultName(result));
  }
  writeTrial(1);
  Storage.remove(path);
  wantRestart = true;
  if (arrivalUp) {
    arrivalNow(Stage::Restarting, 100);
    activityManager.requestUpdateAndWait();  // a picture may be half way: this waits for it
    activityManager.requestUpdateAndWait();
  }
  return ok();
#endif
}

// An update by cable.
constexpr size_t CABLE_BLOCK = 1024;
struct CableUpdate {
  const DownloadsRest rest;
  HalFile file;
  mbedtls_sha256_context hash;
  std::string sha;
  size_t size = 0, done = 0, at = 0;  // at: bytes of this block
  uint32_t heardAt = 0, toldAt = 0;
  uint8_t block[CABLE_BLOCK];
  CableUpdate() { mbedtls_sha256_init(&hash); }
  ~CableUpdate() { mbedtls_sha256_free(&hash); }
};
std::unique_ptr<CableUpdate> cable;

void dropCable(const char* why) {
  if (!cable) return;
  cable->file.close();
  cable.reset();
  Storage.remove(UPDATE_FILE);
  arrivalNow(Stage::Failed, 0);
  LOG_ERR("LINK", "Update by cable: %s", why);
  logSerial.printf("UPDATE_ERR %s\n", why);
}

// One request. False closes the connection.
bool serve(const size_t len) {
  JsonDocument request;
  if (deserializeJson(request, buffer, len)) return false;
  const std::string what = request["do"] | "";
  const std::string path = request["path"] | "";
  LOG_INF("LINK", "%s %s", what.c_str(), path.c_str());

  if (what == "status") return doStatus();
  lastWorkAt = millis();
  if (what == "log") {
    const std::string text = getLastLogs();
    JsonDocument doc;
    doc["ok"] = true;
    doc["log"] = text;
    return reply(doc);
  }
  if (what == "restart") {
    wantRestart = true;
    return ok();
  }
  if (what == "sleep") {
    wantSleep = true;
    return ok();
  }
  if (what == "wake") {
    awakeUntil = millis() + (request["minutes"] | 0U) * 60000U;
    wantFullStart = napping;
    return ok();
  }

  static constexpr const char* FILE_JOBS[] = {"list", "get", "put", "remove", "move", "folder", "hash", "update"};
  for (const char* known : FILE_JOBS) {
    if (what != known) continue;
    if (cardMissing) return fail("the reader cannot read its memory card");
    if (!pathAllowed(path.c_str())) return fail("that place is not allowed");
    // An update is always seen: asleep there is no update screen, so wake up first. The sender tries again.
    const bool wakeForUpdate = napping && (what == "update" || (what == "put" && path == UPDATE_FILE));
    if (wakeForUpdate) {
      wantFullStart = true;
      return fail("asleep");
    }
    if (what == "list") return doList(path.c_str());
    if (what == "get") return doRead(path.c_str(), Work::Give);
    if (what == "put") return doPut(path, request["size"] | 0U, request["sha256"] | "", request["packed"] | 0U, request["patch"] | false);
    if (what == "remove") return doRemove(path.c_str(), request["all"] | false);
    if (what == "folder") return Storage.ensureDirectoryExists(path.c_str()) ? ok() : fail("cannot make the folder");
    if (what == "update") return doUpdate(path.c_str());
    if (what == "move") {
      const std::string to = request["to"] | "";
      return pathAllowed(to.c_str()) ? doMove(path.c_str(), to.c_str()) : fail("that place is not allowed");
    }
    return doRead(path.c_str(), Work::Hash);
  }
  if (what == "settings") return doGetSettings();
  if (what == "set") return doSetSettings(request["values"].as<JsonObjectConst>());

  if (napping) return fail("asleep");  // the Mac then sends "wake" and tries again
  if (what == "screen") return doScreen(request["greys"] | false, request["seen"] | 0U);
  if (what == "tap") return doTouch(request, false);
  if (what == "swipe") return doTouch(request, true);
  if (what == "home") {
    whereabouts::Place place;
    place.city = request["city"] | "";
    place.lat = request["lat"] | 91.0f;
    place.lon = request["lon"] | 181.0f;
    if (std::abs(place.lat) > 90 || std::abs(place.lon) > 180) return fail("that is not a place");
    if (!whereabouts::setHome(place)) return fail("cannot write it down");
    activityManager.requestUpdate();
    return ok();
  }
  if (what == "key") return doKey(request["key"] | "");
  if (what == "dent") {
    buttondent::press(request["left"] | false);
    return ok();
  }
  if (what == "open") return doOpen(request["what"] | "");
  if (what == "light") {
    const int percent = request["percent"] | -1;
    if (!Frontlight.present() || percent < 0 || percent > 100) return fail("light is 0 to 100");
    if (percent > 0) Frontlight.setBrightness(static_cast<uint8_t>(percent));
    Frontlight.setOn(percent > 0);
    return ok();
  }
  return fail("I don't know that one");
}

void acceptClient() {
  // One at a time: the next one waits its turn, unless the present one has fallen silent
  // (a Mac that went to sleep never says goodbye).
  if (clientFd >= 0 && millis() - lastCommandAt < 15000) return;
  const int fd = ::accept(listenFd, nullptr, nullptr);
  if (fd < 0) return;
  if (!reached(refuseUntil)) {
    ::close(fd);
    return;
  }
  closeClient();
  clientFd = fd;
  ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  int yes = 1;
  ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
  if (!buffer) buffer = static_cast<uint8_t*>(heap_caps_malloc(MAX_PAYLOAD, MALLOC_CAP_SPIRAM));
  if (!buffer || !handshake()) {
    closeClient();
    return;
  }
  LOG_INF("LINK", "The Mac is connected");
  everServed = true;
  lastCommandAt = millis();
  updateIsGood();
  powerManager.setPowerSaving(false);
  WiFi.setSleep(false);
}

void serveClient() {
  // Several short requests in one pass, but not so many that the screen stops answering.
  const uint32_t start = millis();
  bool alive = true;
  do {
    if (job && job->work != Work::Take) {
      alive = stepWork();
      lastCommandAt = millis();
      continue;
    }
    char type = 0;
    size_t len = 0;
    const Got got = receiveFrame(type, len);
    if (got == Got::Nothing) {
      const bool halfway = job || incoming.at > 0;
      alive = millis() - lastCommandAt < (halfway ? IO_TIMEOUT_MS : IDLE_CLOSE_MS);
      if (!halfway) break;
      delay(1);  // more is on its way
      continue;
    }
    alive = got == Got::Frame && (job ? type == 'D' && takePiece(len) : type == 'J' && serve(len));
    lastCommandAt = millis();
    // A touch has to be seen by the screen, and a restart or sleep has to happen, before the next one.
    if (wantRestart || wantSleep || wantFullStart || gpio.isTouchInjected()) break;
  } while (alive && millis() - start < SLICE_MS);
  if (alive) return;
  LOG_INF("LINK", "The Mac has gone");
  closeClient();
  if (ourWifi) WiFi.setSleep(true);
}

void pumpNetwork() {
  if (!openSockets()) return;
  answerProbes();
  if (clientFd >= 0) serveClient();
  acceptClient();
  pairTick();
}

// --- Wi-Fi -------------------------------------------------------------------------------

// Saved networks, the last one used first. An empty name stands for the one that the chip
// itself remembers, which is how the reader's first software leaves it behind.
std::vector<WifiCredential> networks() {
  static bool listRead = false;
  if (!listRead && !cardMissing && WIFI_STORE.getCredentialCount() == 0) {
    listRead = true;
    WIFI_STORE.loadFromFile();
  }
  std::vector<WifiCredential> list;
  const std::string last = WIFI_STORE.getLastConnectedSsid();
  if (const auto first = WIFI_STORE.findCredential(last)) list.push_back(*first);
  for (size_t i = 0; i < WIFI_STORE.getCredentialCount(); ++i) {
    const auto other = WIFI_STORE.getCredentialAt(i);
    if (other && other->ssid != last) list.push_back(*other);
  }
  if (list.empty()) list.push_back({});
  return list;
}

void beginJoin(const WifiCredential& network) {
  powerManager.setPowerSaving(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (network.ssid.empty()) {
#ifdef SIMULATOR
    WiFi.begin("Simulator WiFi (fake)", "");
#else
    WiFi.begin();
#endif
  } else {
    WiFi.begin(network.ssid.c_str(), network.password.c_str());
  }
}

// Joined with the network that the chip remembered: keep it in this program's own list too,
// on the reader, the way its Wi-Fi screen would. Nothing of it is logged or sent.
void keepNetwork() {
#ifndef SIMULATOR
  if (cardMissing || WIFI_STORE.getCredentialCount() > 0) return;
  wifi_config_t config{};
  if (esp_wifi_get_config(WIFI_IF_STA, &config) != ESP_OK || config.sta.ssid[0] == 0) return;
  const std::string ssid(reinterpret_cast<const char*>(config.sta.ssid),
                         strnlen(reinterpret_cast<const char*>(config.sta.ssid), sizeof(config.sta.ssid)));
  const std::string password(reinterpret_cast<const char*>(config.sta.password),
                             strnlen(reinterpret_cast<const char*>(config.sta.password), sizeof(config.sta.password)));
  if (WIFI_STORE.addCredential(ssid, password)) WIFI_STORE.setLastConnectedSsid(ssid);
#endif
}

enum class Net : uint8_t { Off, Joining, Up };
Net net = Net::Off;
bool callerHere() {
  if (clientFd >= 0 || job || (awakeUntil != 0 && !reached(awakeUntil))) return true;
  return millis() - (everServed ? lastCommandAt : 0) < CALLED_MS;
}
uint32_t netSince = 0;
uint32_t tryAgainAt = 0;
size_t candidate = 0;

void tickWifi() {
  const bool radioOn = WiFi.getMode() != WIFI_MODE_NULL;
  const bool connected = radioOn && WiFi.status() == WL_CONNECTED;
  // A Bluetooth page turner needs the radio while reading; network screens run it themselves.
  const bool turner = SETTINGS.ble.enabled != 0 &&
                      (SETTINGS.ble.peerAddr[0] != 0 || strcmp(activityManager.currentScreenName(), "BleSettings") == 0);
  if (called && !callerHere()) {
    called = false;
    LOG_INF("LINK", "The caller is gone");
    if (turner && ourWifi) {  // the page turner's turn
      closeSockets();
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      ourWifi = false;
      whereabouts::offline();
      net = Net::Off;
      return;
    }
  }
  const bool leaveAlone = (turner && !called) || (activityManager.preventAutoSleep() && !ourWifi);

  if (connected) {
    if (net != Net::Up) {
      if (ourWifi) keepNetwork();
      LOG_INF("LINK", "Ready at %s", WiFi.localIP().toString().c_str());
      net = Net::Up;
      netSince = millis();
      candidate = 0;
      if (ourWifi) {
        WiFi.setSleep(true);
        trustedtime::startSync();  // the clock sets itself, as when CrossPoint's own screens join
        clockDue = true;
      }
      if (openSockets()) callOut();
    }
    return;
  }
  switch (net) {
    case Net::Up:
      // Turned off by a screen that used it, or out of range. The chip retries by itself first.
      net = Net::Off;
      whereabouts::offline();
      closeClient();
      if (!radioOn) ourWifi = false;
      tryAgainAt = millis() + 8000;
      break;
    case Net::Joining:
      if (!radioOn) {
        ourWifi = false;
        net = Net::Off;
        tryAgainAt = millis() + 8000;
      } else if (millis() - netSince > JOIN_MS) {
        const size_t count = networks().size();
        net = Net::Off;
        if (++candidate >= count) {
          candidate = 0;
          tryAgainAt = millis() + 5 * 60000;
          WiFi.disconnect(true);
          WiFi.mode(WIFI_OFF);
          ourWifi = false;
          LOG_INF("LINK", "No known Wi-Fi here");
        } else {
          tryAgainAt = millis();
        }
      }
      break;
    case Net::Off:
      if (leaveAlone || (radioOn && !ourWifi) || !reached(tryAgainAt)) return;
      {
        const auto list = networks();
        if (candidate >= list.size()) candidate = 0;
        ourWifi = true;
        net = Net::Joining;
        netSince = millis();
        beginJoin(list[candidate]);
      }
      break;
  }
}

[[noreturn]] void restartNow(const bool asPowerWake, const bool byCall) {
  delay(150);  // the last answer has to leave first
  closeSockets();
  if (napping) batterylog::background(batterylog::User::PcLink, gpio.isUsbConnected(), 0, millis());
  batterylog::save();
#ifdef SIMULATOR
  (void)asPowerWake;
  setenv("CROSSPOINT_SIM_CALLED", byCall ? "1" : "0", 1);
  SimulatorLifecycle::rebootAsPowerWake();
#else
  napWakeMagic = byCall ? NAP_CALL_MAGIC : asPowerWake ? NAP_WAKE_MAGIC : 0;
  WiFi.disconnect(true);
  ESP.restart();
  while (true) delay(1000);
#endif
}


// --- Pair iPhone ---------------------------------------------------------------------------
//
// Settings > Network > Pair iPhone opens a pairing window on its own port (8137).
// The iPhone app connects there and both sides make a fresh X25519 secret. Each screen
// shows the same 4-digit check number made from that secret and both public keys.
// Only when the person presses Allow on the reader, and only while this window is open,
// the reader sends its link key, locked with AES-GCM under a key made from the secret.
// Nothing about the key is shown on the screen or written to the log.

constexpr uint16_t PAIR_PORT = 8137;
constexpr uint32_t PAIR_OFFER_MS = 120000;

enum class PairStage : uint8_t { Closed, NoWifi, Waiting, Offered, Done, Failed };

int pairListenFd = -1;
int pairFd = -1;
PairStage pairStage = PairStage::Closed;
uint8_t pairIn[40];
size_t pairGot = 0;
bool pairHelloSent = false;
uint8_t pairShared[32];
uint8_t pairClientPub[32];
uint8_t pairReaderPub[32];
char pairCode[5] = "";
uint32_t pairOfferedAt = 0;
bool pairAllow = false;
bool pairDeny = false;
uint32_t pairSerial = 0;
PairStage pairShown = PairStage::Closed;

#ifdef SIMULATOR
#include <openssl/evp.h>
#else
#include <mbedtls/ecdh.h>
#include <mbedtls/ecp.h>
#include <mbedtls/gcm.h>
#endif

int pairRandom(void*, unsigned char* out, size_t len) {
  esp_fill_random(out, len);
  return 0;
}

// Makes a key pair. Keeps the private key in priv (device: raw, simulator: unused, stored in *held).
#ifdef SIMULATOR
EVP_PKEY* pairHeld = nullptr;
#endif

bool pairMakeKeys(uint8_t pub[32]) {
#ifdef SIMULATOR
  if (pairHeld) EVP_PKEY_free(pairHeld);
  pairHeld = nullptr;
  EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr);
  if (!ctx) return false;
  bool ok = EVP_PKEY_keygen_init(ctx) == 1 && EVP_PKEY_keygen(ctx, &pairHeld) == 1;
  EVP_PKEY_CTX_free(ctx);
  size_t len = 32;
  return ok && EVP_PKEY_get_raw_public_key(pairHeld, pub, &len) == 1 && len == 32;
#else
  mbedtls_ecp_group grp;
  mbedtls_mpi d;
  mbedtls_ecp_point q;
  mbedtls_ecp_group_init(&grp);
  mbedtls_mpi_init(&d);
  mbedtls_ecp_point_init(&q);
  bool ok = mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_CURVE25519) == 0 &&
            mbedtls_ecp_gen_keypair(&grp, &d, &q, pairRandom, nullptr) == 0 &&
            mbedtls_mpi_write_binary_le(&q.MBEDTLS_PRIVATE(X), pub, 32) == 0 &&
            mbedtls_mpi_write_binary_le(&d, pairShared, 32) == 0;  // private key kept in pairShared for now
  mbedtls_ecp_point_free(&q);
  mbedtls_mpi_free(&d);
  mbedtls_ecp_group_free(&grp);
  return ok;
#endif
}

// shared = private * peer. Device private key was left in pairShared by pairMakeKeys.
bool pairAgree(const uint8_t peer[32], uint8_t shared[32]) {
#ifdef SIMULATOR
  if (!pairHeld) return false;
  EVP_PKEY* other = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr, peer, 32);
  if (!other) return false;
  EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new(pairHeld, nullptr);
  size_t len = 32;
  const bool ok = ctx && EVP_PKEY_derive_init(ctx) == 1 && EVP_PKEY_derive_set_peer(ctx, other) == 1 &&
                  EVP_PKEY_derive(ctx, shared, &len) == 1 && len == 32;
  if (ctx) EVP_PKEY_CTX_free(ctx);
  EVP_PKEY_free(other);
  return ok;
#else
  mbedtls_ecp_group grp;
  mbedtls_mpi d, z;
  mbedtls_ecp_point q;
  mbedtls_ecp_group_init(&grp);
  mbedtls_mpi_init(&d);
  mbedtls_mpi_init(&z);
  mbedtls_ecp_point_init(&q);
  bool ok = mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_CURVE25519) == 0 &&
            mbedtls_mpi_read_binary_le(&d, pairShared, 32) == 0 &&
            mbedtls_ecp_point_read_binary(&grp, &q, peer, 32) == 0 &&
            mbedtls_ecdh_compute_shared(&grp, &z, &q, &d, pairRandom, nullptr) == 0 &&
            mbedtls_mpi_write_binary_le(&z, shared, 32) == 0;
  mbedtls_ecp_point_free(&q);
  mbedtls_mpi_free(&z);
  mbedtls_mpi_free(&d);
  mbedtls_ecp_group_free(&grp);
  return ok;
#endif
}

void pairHash(const char* label, uint8_t out[32]) {
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts(&ctx, 0);
  mbedtls_sha256_update(&ctx, reinterpret_cast<const uint8_t*>(label), strlen(label));
  mbedtls_sha256_update(&ctx, pairShared, 32);
  mbedtls_sha256_update(&ctx, pairClientPub, 32);
  mbedtls_sha256_update(&ctx, pairReaderPub, 32);
  mbedtls_sha256_finish(&ctx, out);
  mbedtls_sha256_free(&ctx);
}

bool pairSealKey(uint8_t nonce[12], uint8_t cipher[32], uint8_t tag[16]) {
  uint8_t key[32];
  pairHash("xteink-pair-key", key);
  esp_fill_random(nonce, 12);
  bool ok;
#ifdef SIMULATOR
  EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
  int len = 0, total = 0;
  ok = ctx && EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
       EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) == 1 &&
       EVP_EncryptInit_ex(ctx, nullptr, nullptr, key, nonce) == 1 &&
       EVP_EncryptUpdate(ctx, cipher, &len, MACLINK_KEY, 32) == 1;
  total = len;
  ok = ok && EVP_EncryptFinal_ex(ctx, cipher + total, &len) == 1 &&
       EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, tag) == 1;
  if (ctx) EVP_CIPHER_CTX_free(ctx);
#else
  mbedtls_gcm_context gcm;
  mbedtls_gcm_init(&gcm);
  ok = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256) == 0 &&
       mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, 32, nonce, 12, nullptr, 0, MACLINK_KEY, cipher, 16, tag) == 0;
  mbedtls_gcm_free(&gcm);
#endif
  memset(key, 0, sizeof(key));
  return ok;
}

void pairCloseFd() {
  if (pairFd >= 0) ::close(pairFd);
  pairFd = -1;
  pairGot = 0;
  pairHelloSent = false;
}

void pairCloseAll() {
  pairCloseFd();
  if (pairListenFd >= 0) ::close(pairListenFd);
  pairListenFd = -1;
  memset(pairShared, 0, sizeof(pairShared));
#ifdef SIMULATOR
  if (pairHeld) EVP_PKEY_free(pairHeld);
  pairHeld = nullptr;
#endif
}

void pairSetStage(const PairStage stage) {
  if (pairStage != stage) {
    pairStage = stage;
    pairSerial++;
  }
}

bool pairSend(const void* data, const size_t len) {
  const auto* at = static_cast<const uint8_t*>(data);
  size_t left = len;
  const uint32_t start = millis();
  while (left > 0) {
    const int sent = ::send(pairFd, at, left, 0);
    if (sent > 0) {
      at += sent;
      left -= static_cast<size_t>(sent);
      continue;
    }
    if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
      if (millis() - start > 3000) return false;
      delay(2);
      continue;
    }
    return false;
  }
  return true;
}

void pairTick() {
  if (!pairOpen) return;
  if (WiFi.status() != WL_CONNECTED) {
    pairCloseAll();
    pairSetStage(PairStage::NoWifi);
    return;
  }
  if (pairStage == PairStage::NoWifi) pairSetStage(PairStage::Waiting);
  if (pairListenFd < 0) {
    pairListenFd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (pairListenFd < 0) return;
    int yes = 1;
    ::setsockopt(pairListenFd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_ANY);
    at.sin_port = htons(PAIR_PORT);
    if (::bind(pairListenFd, reinterpret_cast<sockaddr*>(&at), sizeof(at)) != 0 || ::listen(pairListenFd, 1) != 0) {
      ::close(pairListenFd);
      pairListenFd = -1;
      return;
    }
    ::fcntl(pairListenFd, F_SETFL, ::fcntl(pairListenFd, F_GETFL, 0) | O_NONBLOCK);
  }

  if (pairFd < 0 && pairStage != PairStage::Done) {
    const int fd = ::accept(pairListenFd, nullptr, nullptr);
    if (fd >= 0) {
      pairFd = fd;
      ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
      pairGot = 0;
      pairHelloSent = false;
      pairAllow = pairDeny = false;
      pairOfferedAt = millis();
      if (pairStage == PairStage::Failed) pairSetStage(PairStage::Waiting);
    }
  }
  if (pairFd < 0) return;

  if (!pairHelloSent) {
    if (!pairSend("X4PAIR1\n", 8)) {
      pairCloseFd();
      return;
    }
    pairHelloSent = true;
  }

  if (pairStage != PairStage::Offered) {
    // Waiting for the iPhone's public key, 32 bytes.
    const int got = ::recv(pairFd, pairIn + pairGot, 32 - pairGot, 0);
    if (got == 0 || (got < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
      pairCloseFd();
      return;
    }
    if (got > 0) pairGot += static_cast<size_t>(got);
    if (pairGot < 32) {
      if (millis() - pairOfferedAt > 8000) pairCloseFd();
      return;
    }
    memcpy(pairClientPub, pairIn, 32);
    uint8_t shared[32];
    if (!pairMakeKeys(pairReaderPub) || !pairSend(pairReaderPub, 32) || !pairAgree(pairClientPub, shared)) {
      memset(shared, 0, sizeof(shared));
      pairCloseFd();
      pairSetStage(PairStage::Failed);
      return;
    }
    memcpy(pairShared, shared, 32);
    memset(shared, 0, sizeof(shared));
    uint8_t check[32];
    pairHash("xteink-pair-check", check);
    const unsigned number = ((check[0] << 8) | check[1]) % 10000;
    snprintf(pairCode, sizeof(pairCode), "%04u", number);
    pairOfferedAt = millis();
    pairSetStage(PairStage::Offered);
    return;
  }

  // Offered: wait for Allow or Deny on the reader. Notice if the iPhone gives up.
  uint8_t probe;
  const int got = ::recv(pairFd, &probe, 1, MSG_PEEK);
  if (got == 0 || (got < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
    pairCloseFd();
    pairSetStage(PairStage::Waiting);
    return;
  }
  if (pairDeny || millis() - pairOfferedAt > PAIR_OFFER_MS) {
    pairDeny = false;
    pairSend("X4NO\n", 5);
    pairCloseFd();
    pairSetStage(PairStage::Waiting);
    return;
  }
  if (pairAllow) {
    pairAllow = false;
    uint8_t out[12 + 32 + 16];
    if (!pairSealKey(out, out + 12, out + 44) || !pairSend(out, sizeof(out))) {
      pairCloseFd();
      pairSetStage(PairStage::Failed);
      return;
    }
    memset(out, 0, sizeof(out));
    pairCloseFd();
    pairSetStage(PairStage::Done);
  }
}

}  // namespace

static bool updateBoot = false;

bool bootedFromUpdate() { return updateBoot; }

// The charger's signal, which wakes the sleeping reader the moment charging starts.
#ifndef SIMULATOR
static gpio_num_t chargePin() { return static_cast<gpio_num_t>(BoardConfig::ACTIVE.batteryChargeStatus); }
#endif
static bool chargeCanWake() {
#ifdef SIMULATOR
  return false;
#else
  return BoardConfig::ACTIVE.batteryChargeStatus >= 0 && rtc_gpio_is_valid_gpio(chargePin());
#endif
}
RTC_DATA_ATTR static uint8_t falseCharges = 0;  // woken by the signal, and nothing was charging
static void armChargeWake() {
#ifndef SIMULATOR
  // The power button has ext1 to itself, with the other level. A cable that comes in just before the sleep wakes it too:
  // the level counts, not the change.
  if (chargeCanWake() && falseCharges < 3) esp_sleep_enable_ext0_wakeup(chargePin(), BoardConfig::ACTIVE.batteryChargeStatusActiveHigh ? 1 : 0);
#endif
}

void guardUpdate() {
#ifndef SIMULATOR
  if (chargeCanWake()) rtc_gpio_deinit(chargePin());  // after a sleep it reads nothing until this
  const uint8_t starts = readTrial();
  if (starts == 0) return;
  if (starts < 4) {
    updateBoot = starts == 1;
    writeTrial(starts + 1);
    return;
  }
  LOG_ERR("LINK", "The update keeps crashing; back to the program before it");
  writeTrial(0);
  if (ota_boot::switchTo(esp_ota_get_next_update_partition(nullptr))) ESP.restart();
#endif
}

// At home the reader also listens for a call of the PC (doorbell.py) in between.
// Just put down it listens more often: that is when somebody most likely wants it back.
constexpr uint32_t LISTEN_EVERY_S = 30, LISTEN_SOON_S = 10, SOON_S = 30 * 60, LISTEN_MS = 350;
RTC_DATA_ATTR uint32_t signalDueIn, asleepFor;
// One Wi-Fi that did not answer is not yet "away": the reader would be deaf for half an hour.
static bool atHome() { return napMissMagic == NAP_MISS_MAGIC && napMisses < 4; }

// A computer on the cable counts a frame every millisecond.
static bool computerOnCable() {
#ifdef SIMULATOR
  return false;
#else
  const uint32_t frame = REG_READ(USB_SERIAL_JTAG_FRAM_NUM_REG);
  delay(3);
  return REG_READ(USB_SERIAL_JTAG_FRAM_NUM_REG) != frame;
#endif
}
// Manga that somebody asked for keep coming while the reader looks asleep. Not on the last part of the battery.
constexpr uint16_t DOWNLOAD_BATTERY = 30;
static bool downloadsAtSleep = false;
static bool downloadsGoOn() {
  if (cardMissing || !manga::worker::waiting()) return false;
  if (gpio.isUsbConnected()) return true;
  static uint32_t lookedAt = 0;
  static bool enough = false;
  if (lookedAt == 0 || millis() - lookedAt > 60000) {
    lookedAt = std::max<uint32_t>(1, millis());
    uint16_t battery = 0;
    enough = powerManager.readBatteryPercentage(battery) && battery >= DOWNLOAD_BATTERY;
  }
  return enough;
}
static bool downloadsHeld(const uint32_t mostMs, const std::function<bool()>& stop = nullptr) {
  manga::worker::hold(true);
  const uint32_t from = millis();
  while (!manga::worker::still() && millis() - from < mostMs) {
    if (stop && stop()) break;
    resetTaskWatchdogIfSubscribed();
    delay(10);
  }
  return manga::worker::still();
}
void settleDownloads() { downloadsHeld(5000); }

constexpr uint32_t NAP_HOLD_MAGIC = 0x484F4C44;
static bool heldStart = false;

static void armSleepTimer() {
  uint32_t seconds = napDueIn;
  if (findbeacon::ready()) seconds = std::min(seconds, signalDueIn);
  if (atHome()) seconds = std::min(seconds, asleepFor < SOON_S ? LISTEN_SOON_S : LISTEN_EVERY_S);
  seconds = std::max<uint32_t>(seconds, 1);
  napDueIn -= std::min(seconds, napDueIn);
  signalDueIn -= std::min(seconds, signalDueIn);
  asleepFor += seconds;
  batterylog::asleep();
  esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(seconds) * 1000000);
  armChargeWake();
}

bool isNapWake() {
#ifdef SIMULATOR
  return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
#else
  static const bool held = [] {
    const bool yes = esp_reset_reason() == ESP_RST_SW && napWakeMagic == NAP_HOLD_MAGIC;
    if (napWakeMagic == NAP_HOLD_MAGIC) napWakeMagic = 0;
    return heldStart = yes;
  }();
  const auto cause = esp_sleep_get_wakeup_cause();
  return held || (esp_reset_reason() == ESP_RST_DEEPSLEEP && (cause == ESP_SLEEP_WAKEUP_TIMER || cause == ESP_SLEEP_WAKEUP_EXT0));
#endif
}

bool wokenFromNap() {
#ifdef SIMULATOR
  const char* simCalled = getenv("CROSSPOINT_SIM_CALLED");
  if (simCalled && simCalled[0] == '1') called = true;
  setenv("CROSSPOINT_SIM_CALLED", "0", 1);
#endif
  if (napWakeMagic == NAP_CALL_MAGIC) called = true;
  static const bool woken = napWakeMagic == NAP_WAKE_MAGIC || napWakeMagic == NAP_CALL_MAGIC;
  napWakeMagic = 0;
  return woken;
}

// Looks asleep, but stays on: a plain restart into a nap that lasts as long as the computer is there. USB stays up.
static void holdOnCable() {
#ifndef SIMULATOR
  const uint32_t from = millis();  // the press that asked for sleep must not wake it
  do {
    gpio.update();
    delay(10);
  } while ((gpio.isPressed(HalGPIO::BTN_POWER) || millis() - from < 60) && millis() - from < 10000);
  napWakeMagic = NAP_HOLD_MAGIC;
  batterylog::asleep();
  ESP.restart();
#endif
}

void armNapTimer() {
  if (!napping && (downloadsAtSleep || computerOnCable() || gpio.isUsbConnected())) holdOnCable();
  if (napMissMagic != NAP_MISS_MAGIC) {
    napMissMagic = NAP_MISS_MAGIC;
    napMisses = 0;
  }
  const uint32_t minutes = gpio.isUsbConnected() ? CABLE_MINUTES : napMisses >= 4 ? AWAY_MINUTES : NAP_MINUTES;
  napDueIn = minutes * 60;
  signalDueIn = findbeacon::EVERY_S;
  if (!napping) asleepFor = 0;
  armSleepTimer();
}

static void callSum(const char* label, const uint32_t number, uint8_t (&sum)[32]) {
  Seal master(MACLINK_KEY, sizeof(MACLINK_KEY));
  master.start();
  master.add(label, strlen(label));
  master.add(&number, sizeof(number));
  master.finish(sum);
}

// What the PC or the iPhone sends to call this reader: made with the key of the link, another one every five minutes.
static void expectDoorbell() {
  time_t now;  // from the clock chip: the inner clock drifts by minutes in a night of sleep
  halClock.begin();
  if (!halClock.utcNow(now)) now = time(nullptr);
  uint8_t calls[findbeacon::CALLS][8], link[findbeacon::CALLS][16], wake[findbeacon::CALLS][16];
  for (int i = 0; i < findbeacon::CALLS; ++i) {
    const uint32_t number = static_cast<uint32_t>(now / 300) + i - 1;  // the two clocks may differ a little
    uint8_t sum[32];
    callSum("X4 doorbell", number, sum);
    memcpy(calls[i], sum, sizeof(calls[i]));
    callSum("X4 phone link", number, sum);
    memcpy(link[i], sum, sizeof(link[i]));
    callSum("X4 phone wake", number, sum);
    memcpy(wake[i], sum, sizeof(wake[i]));
  }
  findbeacon::expectCall(calls);
  findbeacon::expectPhone(link, wake);
}

static void setSleepScreenLight(bool last = false);

void beaconWake() {
  if (gpio.isUsbConnected()) falseCharges = 0;
#ifndef SIMULATOR
  else if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0 && falseCharges < 3) ++falseCharges;
#endif
  if (heldStart || computerOnCable() || gpio.isUsbConnected()) return setSleepScreenLight();  // the light first; the nap stays with it
  const bool signal = findbeacon::ready() && signalDueIn == 0;
  if (!signal && !atHome()) return;
  if (signal) signalDueIn = findbeacon::EVERY_S;
  expectDoorbell();  // away it hears a call only while it sends its signal: that costs nothing more
  updateIsGood();
  const auto pressed = [] {
    gpio.update();
    if (gpio.isUsbConnected()) setSleepScreenLight();
    return gpio.isPressed(HalGPIO::BTN_POWER);
  };
  uint16_t battery = 100;
  const uint32_t from = millis();
  if (!powerManager.readBatteryPercentage(battery) || battery >= 4 || gpio.isUsbConnected()) signal ? findbeacon::send(findbeacon::FOR_MS, pressed) : findbeacon::listen(LISTEN_MS, pressed);
  batterylog::background(signal ? batterylog::User::Signal : batterylog::User::PcLink, gpio.isUsbConnected(), millis() - from, 0);
  if (findbeacon::rung()) napDueIn = 0;
  if (pressed()) restartNow(true);
  if (findbeacon::wanted()) restartNow(true, true);
  if (napDueIn == 0 || computerOnCable() || gpio.isUsbConnected()) return;  // now the nap itself
  setSleepScreenLight(true);
  armSleepTimer();
  powerManager.startDeepSleep(gpio);
}

static bool sleepLightReady = false;

// Sleeping on a charger or computer cable: keep the screen light on.
// Sleeping with the cable gone: turn the screen light off.
// Later feature changes go in /.crosspoint/features.txt on the card.
// Copy that file over the cable or Wi-Fi. No new firmware flash is needed
// for a feature this build already knows.
//   sleepLightWhenConnected=1  screen light stays on while sleeping and plugged in
//   sleepLightWhenConnected=0  screen light stays off while sleeping
static uint32_t featureReadAt = 0;
RTC_DATA_ATTR static bool sleepLightWhenConnectedFlag = true;  // kept over the sleep: the light comes on before the card
static bool cardLooked = false;

static bool sleepLightWhenConnected() {
  if (!cardLooked) return sleepLightWhenConnectedFlag;
  if (featureReadAt != 0 && millis() - featureReadAt < 3000) return sleepLightWhenConnectedFlag;
  featureReadAt = millis() ? millis() : 1;
  sleepLightWhenConnectedFlag = true;
  if (!cardMissing && Storage.exists("/.crosspoint/features.txt")) {
    const String text = Storage.readFile("/.crosspoint/features.txt");
    const int at = text.indexOf("sleepLightWhenConnected=");
    if (at >= 0) {
      const int valueAt = at + 24;
      if (valueAt < static_cast<int>(text.length()) && text.charAt(valueAt) == '0') sleepLightWhenConnectedFlag = false;
    }
  }
  return sleepLightWhenConnectedFlag;
}

// The light must run from the cable and never wear the battery. A weak port, or a charger that rests because the battery
// is full, would show as a level that falls although the cable is in: then the light stays off until the level is back
// or the cable was out (that is a new start).
static bool cableCarriesLight() {
  constexpr uint16_t PERCENT = 256;
  static uint16_t highest = 0;
  static uint32_t lookedAt = 0;
  static bool carries = true;
  if (lookedAt != 0 && millis() - lookedAt < 30000) return carries;
  lookedAt = std::max<uint32_t>(1, millis());
  uint16_t level = 0;
  if (!batteryFineLevel(level)) return carries;
  highest = std::max(highest, level);
  const bool now = carries ? level + 2 * PERCENT > highest : level >= highest;
  if (now != carries) LOG_INF("LINK", "Sleep light: the battery %s at %u%%", now ? "is back" : "falls on the cable", level / PERCENT);
  return carries = now;
}

// Charging: on, at once. Not charging, because the cable is out or the battery is full: off, at once. `last`: the reader
// goes to sleep now, and nobody would turn the light off later.
static void setSleepScreenLight(const bool last) {
  static uint32_t chargedAt = 0;
  const bool charging = gpio.isUsbConnected();
  if (charging) chargedAt = millis();
  if (!sleepLightReady) {
    if (!charging) return;
    Frontlight.begin(SETTINGS.frontlightBrightness, SETTINGS.frontlightWarmth, false);
    sleepLightReady = true;
  }
  if (!Frontlight.present()) return;
  // Full brightness, whatever is set for reading: at the 2 % somebody reads with, the light looks broken. The setting
  // itself stays, and a full start puts it back. This is asked again and again, so whatever turns the light off or
  // down is put right within a moment.
  constexpr uint8_t FULL = 100;
  constexpr uint32_t STEADY_MS = 60;  // a shaky plug does not make it flicker
  const bool still = Frontlight.isOn() && !last && millis() - chargedAt < STEADY_MS;
  const bool on = (charging || still) && !last && sleepLightWhenConnected() && cableCarriesLight();
  if (on && Frontlight.brightness() != FULL) Frontlight.setBrightness(FULL);
  if (on != Frontlight.isOn()) {
    Frontlight.setOn(on);
    LOG_INF("LINK", "Sleep light %s", on ? "on, 100%" : "off");
  }
}

static void stayOnCable() {
  LOG_INF("LINK", "%s: staying on", downloadsGoOn() ? "Manga is on its way" : "A computer is on the cable");
  updateIsGood();
  const auto pressed = [] {
    gpio.update();
    setSleepScreenLight();  // also while it sends its signal
    return gpio.isPressed(HalGPIO::BTN_POWER);
  };
  uint32_t signalAt = millis(), joinAt = millis(), seenAt = millis();
  size_t next = 0;
  uint32_t onlineAt = millis(), goOnAt = 0;
  const auto downloading = [&] { return millis() - onlineAt < 3 * 60000 && downloadsGoOn(); };
  while (gpio.isUsbConnected() || millis() - seenAt < 10000 || downloading()) {
    if (computerOnCable() || gpio.isUsbConnected()) seenAt = millis();
    if (pressed()) restartNow(true);
    if (wantFullStart) restartNow(true, true);
    if (wantRestart) restartNow(false);
    wantSleep = false;  // it is as asleep as it gets here
    if (WiFi.status() == WL_CONNECTED) {
      joinAt = onlineAt = millis();
      if (millis() - goOnAt > 5000) {
        goOnAt = millis();
        if (downloadsGoOn()) manga::worker::goOn();
      }
      pumpNetwork();
      if (clientFd < 0 && millis() - lastCallAt > 10000) callOut();
    } else if (millis() - joinAt > 60000) {
      joinAt = millis();
      const auto list = networks();
      if (!list.empty()) beginJoin(list[next++ % list.size()]);
    }
    if (clientFd < 0 && millis() - lastWorkAt > 5000 && millis() - signalAt > findbeacon::EVERY_S * 1000) {
      signalAt = millis();
      // A download turns the saving of the Wi-Fi off, and Bluetooth does not live with that: it has to rest.
      if (downloadsHeld(15000, pressed)) {
        WiFi.setSleep(true);  // Bluetooth and Wi-Fi share the radio only like this
        if (findbeacon::ready()) findbeacon::send(findbeacon::FOR_MS, pressed);
        WiFi.setSleep(false);
      }
      manga::worker::hold(false);
      batterylog::background(batterylog::User::Signal, true, 0, 0);
      LOG_INF("LINK", "Still on the cable, %u KB free", static_cast<unsigned>(ESP.getFreeHeap() / 1024));
      if (ESP.getFreeHeap() < (manga::worker::working() ? 20000 : 40000)) holdOnCable();  // a fresh start, without a sound
    }
    resetTaskWatchdogIfSubscribed();
    delay(clientFd >= 0 ? 1 : 15);
  }
  LOG_INF("LINK", "Nothing keeps it on: the cable is out, or the battery is full");
}

void nap() {
  napping = true;
  if (falseCharges != 0) LOG_ERR("LINK", "The charge signal woke it %u times for nothing", falseCharges);
  falseCharges = 0;
  LOG_INF("LINK", "Nap: looking for the Mac");
  const uint32_t napFrom = millis();
  uint16_t battery = 100;
  const bool low = powerManager.readBatteryPercentage(battery) && battery < 15 && !gpio.isUsbConnected();
  if (napMissMagic != NAP_MISS_MAGIC) napMisses = 0;
  napMissMagic = NAP_MISS_MAGIC;

  const auto checkButton = [] {
    gpio.update();
    setSleepScreenLight();  // the cable can come or go while it looks for the PC
    if (gpio.isPressed(HalGPIO::BTN_POWER)) restartNow(true);
  };

  bool joined = false;
  if (!low) {
    if (!cardMissing) {
      WIFI_STORE.loadFromFile();
      SETTINGS.loadFromFile();
      bookplaces::apply();  // a book may arrive, and the shelf goes by it
    }
    if (sleepLightReady) Frontlight.setWarmth(SETTINGS.frontlightWarmth);  // it came on before the settings were read
    setSleepScreenLight();
    for (const auto& network : networks()) {
      beginJoin(network);
      const uint32_t start = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) {
        checkButton();
        delay(20);
      }
      joined = WiFi.status() == WL_CONNECTED;
      if (joined) break;
    }
  }
  if (joined) {
    napMisses = 0;
    WiFi.setSleep(false);
    keepNetwork();
    const uint32_t start = millis();
    // Four seconds for the Mac to answer; after it has been here, until it has nothing more.
    while (millis() - start < (findbeacon::rung() ? 15000u : 4000u) || clientFd >= 0 || (everServed && millis() - lastCommandAt < 5000)) {
      checkButton();
      pumpNetwork();
      if (clientFd < 0 && millis() - lastCallAt > 700) callOut();
      if (wantFullStart) restartNow(true, true);
      if (wantRestart) restartNow(false);
      if (wantSleep) break;
      resetTaskWatchdogIfSubscribed();
      delay(2);
    }
  } else if (!low) {
    ++napMisses;
  }
  if (heldStart || computerOnCable() || gpio.isUsbConnected() || (joined && downloadsGoOn())) stayOnCable();
  settleDownloads();
  updateIsGood();
  closeSockets();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  checkButton();
  LOG_INF("LINK", "Nap over");
  batterylog::background(batterylog::User::PcLink, gpio.isUsbConnected(), 0, low ? 0 : millis() - napFrom);
  batterylog::save();
  if (!cardMissing) Storage.prepareForDeepSleep();
  setSleepScreenLight(true);
  armNapTimer();
  powerManager.startDeepSleep(gpio);
}

void setCardMissing(const bool missing) {
  cardMissing = missing;
  cardLooked = true;
}

void tick(GfxRenderer& renderer, MappedInputManager& mapped) {
  screen = &renderer;
  input = &mapped;
  if (millis() > 90000) updateIsGood();
  if (wantRestart) restartNow(false);
  tickWifi();
  if (job && lastPassAt != 0) slowestPass = std::max<uint32_t>(slowestPass, millis() - lastPassAt);
  lastPassAt = job ? millis() : 0;
#ifndef SIMULATOR
  if (clockDue && sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
    clockDue = false;
    if (halClock.storeSystemTime()) {
      LOG_INF("LINK", "Clock set");
      if (!SETTINGS.clockHasBeenSynced) {
        SETTINGS.clockHasBeenSynced = 1;
        SETTINGS.saveToFile();
      }
      if (strcmp(activityManager.currentScreenName(), "Home") == 0) activityManager.requestUpdate();
    }
  }
  HalPowerManager::slowWifiOk = ourWifi && clientFd < 0;
#endif
  if (net != Net::Up) return;
#ifndef SIMULATOR
  // Only on a connection of this link's own, once the clock is set and nobody is copying files.
  const bool quiet = ourWifi && !clockDue && clientFd < 0;
  if (quiet && !wordle::asking() && whereabouts::tick() && strcmp(activityManager.currentScreenName(), "Home") == 0)
    activityManager.requestUpdate();
  if (quiet || wordle::wanted() || wordle::asking()) wordle::tick();
#endif
  static uint32_t mangaAt = 0;
  if (millis() > 20000 && millis() - mangaAt > 10000) {
    mangaAt = millis();
    if (!cardMissing) manga::worker::goOn();
  }
  pumpNetwork();
  if (clientFd < 0 && millis() - lastCallAt > (pairOpen ? 1000 : 10000)) callOut();
}

void cableUpdate(const char* what) {
  char* rest = nullptr;
  const size_t size = strtoul(what, &rest, 10);
  std::string sha = rest && *rest == ' ' ? rest + 1 : "";
  if (cable) dropCable("started again");
  const char* no = size < 100000 || size > 0x7E0000 || sha.size() != 64 ? "not an update"
                   : cardMissing                                       ? "no card"
                   : job || clientFd >= 0                              ? "the Wi-Fi link is in use"
                   : activityManager.requiresExclusiveStorageLoop()    ? "the card is in use"
                                                                       : nullptr;
  if (!no) {
    cable = std::make_unique<CableUpdate>();
    if (!Storage.openFileForWrite("LINK", UPDATE_FILE, cable->file)) {
      cable.reset();
      no = "the card cannot be written";
    }
  }
  if (no) {
    logSerial.printf("UPDATE_ERR %s\n", no);
    return;
  }
  LOG_INF("LINK", "An update comes by the cable, %u KB", static_cast<unsigned>(size / 1024));
  cable->size = size;
  cable->sha = std::move(sha);
  cable->heardAt = cable->toldAt = millis();
  mbedtls_sha256_starts(&cable->hash, 0);
  showArrival(UPDATE_FILE, size);
  logSerial.print("UPDATE_AT 0\n");
}

bool cableStep() {
  if (!cable) return false;
  HalPowerManager::Lock fullSpeed;
  CableUpdate& c = *cable;
  // Not longer than this: the main loop also has to ask for the next picture.
  for (const uint32_t from = millis(); c.done < c.size && millis() - from < 60;) {
    const size_t want = std::min(CABLE_BLOCK, c.size - c.done);
    const int here = logSerial.available();
    if (here <= 0) {
      if (millis() - c.heardAt > 10000) {
        dropCable("nothing came any more");
        return true;
      }
      if (millis() - c.heardAt > 400 && millis() - c.toldAt > 400) {
        c.at = 0;
        c.toldAt = millis();
        logSerial.printf("UPDATE_AGAIN %u\n", static_cast<unsigned>(c.done));
      }
      delay(1);
      continue;
    }
    for (int i = 0; i < here && c.at < want; ++i) c.block[c.at++] = static_cast<uint8_t>(logSerial.read());
    c.heardAt = millis();
    if (c.at < want) continue;
    if (c.file.write(c.block, want) != want) {
      dropCable("the card stopped writing");
      return true;
    }
    mbedtls_sha256_update(&c.hash, c.block, want);
    c.done += want;
    c.at = 0;
    c.toldAt = millis();
    logSerial.printf("UPDATE_AT %u\n", static_cast<unsigned>(c.done));
  }
  resetTaskWatchdogIfSubscribed();
  lastWorkAt = millis();
  arrivalPercent = static_cast<int>(static_cast<uint64_t>(c.done) * 50 / c.size);
  arrivalSince = millis();
  if (c.done < c.size) return true;
  uint8_t digest[32];
  mbedtls_sha256_finish(&c.hash, digest);
  if (hex(digest, sizeof(digest)) != c.sha) {
    dropCable("it came over damaged");
    return true;
  }
  if (!c.file.close()) {
    dropCable("the card did not keep it");
    return true;
  }
  cable.reset();
  arrivalNow(Stage::Ready, 50);
  logSerial.print("UPDATE_INSTALLING\n");
  doUpdate(UPDATE_FILE);  // checks the program itself once more, from the card
  logSerial.print(wantRestart ? "UPDATE_DONE\n" : "UPDATE_ERR it was not installed\n");
  return true;
}

bool busy() {
  if (job || cable) lastWorkAt = millis();
  return job || (lastWorkAt != 0 && millis() - lastWorkAt < LINGER_MS) ||
         (awakeUntil != 0 && !reached(awakeUntil));
}

bool wifiFirst() { return called; }

void personHere() { lastPersonAt = millis(); }

Arrival arrival() {
  Arrival now{};
  now.stage = arrivalStage;
  now.percent = arrivalPercent;
  now.update = arrivalIsUpdate;
  const uint32_t still = millis() - arrivalSince;
  // "Ready" waits for the word to install; a sender that went away must not leave the screen standing.
  now.over = (now.stage == Stage::Done && still > 1500) || (now.stage == Stage::Failed && still > 4000) ||
             (now.stage == Stage::Ready && still > 20000);
  portENTER_CRITICAL(&arrivalNameLock);
  memcpy(now.name, arrivalName, sizeof(now.name));
  portEXIT_CRITICAL(&arrivalNameLock);
  return now;
}

void hideArrival() { arrivalHidden = true; }

void arrivalClosed() { arrivalUp = false; }

const char* build() { return OUR_BUILD; }

void letGoOfCard() {
  downloadsAtSleep = downloadsGoOn();
  if (job) closeClient();
  dropCable("going to sleep");
}

bool sleepRequested() {
  const bool wanted = wantSleep;
  wantSleep = false;
  return wanted;
}


void beginPairing() {
  pairOpen = true;
  pairAllow = pairDeny = false;
  pairCode[0] = '\0';
  pairSetStage(PairStage::Waiting);
  pairSerial++;
}

void endPairing() {
  pairOpen = false;
  pairCloseAll();
  pairStage = PairStage::Closed;
  pairCode[0] = '\0';
}

void allowPairing() {
  if (pairStage == PairStage::Offered) pairAllow = true;
}

void denyPairing() {
  if (pairStage == PairStage::Offered) pairDeny = true;
}

PairView pairView() {
  PairView view{};
  view.stage = static_cast<uint8_t>(pairStage);
  view.serial = pairSerial;
  const String ip = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("");
  snprintf(view.address, sizeof(view.address), "%s", ip.c_str());
  snprintf(view.code, sizeof(view.code), "%s", pairStage == PairStage::Offered ? pairCode : "");
  return view;
}

}  // namespace maclink
