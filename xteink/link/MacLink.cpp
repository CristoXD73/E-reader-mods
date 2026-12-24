#include "MacLink.h"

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
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "Build.generated.h"  // OUR_BUILD: when this program was built
#include "CrossPointSettings.h"
#include "LinkKey.generated.h"  // MACLINK_KEY: 32 bytes, made by xteink/link/key.py, never published
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "WifiCredentialStore.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"
#include "etch/EtchShow.h"
#include "network/ProtectedPaths.h"
#include "util/BookCacheUtils.h"
#include "util/TaskWatchdog.h"
#include "util/Timezones.h"
#include "util/Whereabouts.h"
#include "wordle/WordleDays.h"

#ifdef SIMULATOR
#include <netinet/tcp.h>

#include "SimulatorLifecycle.h"
#else
#include <esp_ota_ops.h>
#include <esp_sntp.h>
#include <nvs.h>

#include "network/FirmwareFlasher.h"
#include "network/OtaBootSwitch.h"
#endif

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
constexpr uint32_t NAP_WAKE_MAGIC = 0x4E415057;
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

GfxRenderer* screen = nullptr;
MappedInputManager* input = nullptr;

bool reached(const uint32_t deadline) { return static_cast<int32_t>(millis() - deadline) >= 0; }

void dropWork();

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
  const int len = snprintf(text, sizeof(text), "X4LINK1 %s %s", napping ? "nap" : "awake", CROSSPOINT_VERSION);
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
    if (strcmp(text, "X4LINK?") == 0) say(from);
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
  sleepImageChanged(path);
  if (library::isLibraryBookFile(path)) library::markLibraryIndexDirty();
}

bool makeParents(const std::string& path) {
  const size_t slash = path.rfind('/');
  return slash == 0 || slash == std::string::npos || Storage.ensureDirectoryExists(path.substr(0, slash).c_str());
}

// Work on a file that can take long. The main loop does it slice by slice.
enum class Work : uint8_t {
  Take,   // a file from the Mac, written next to its final place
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
  bool written = true;
  int told = 0;
  mbedtls_sha256_context hash;

  explicit Job(const Work kind) : work(kind) { mbedtls_sha256_init(&hash); }
  ~Job() { mbedtls_sha256_free(&hash); }
  Job(const Job&) = delete;
  Job& operator=(const Job&) = delete;
};

std::unique_ptr<Job> job;

// Given up halfway: nothing of it stays on the card.
void dropWork() {
  if (!job) return;
  job->file.close();
  if (!job->part.empty()) Storage.remove(job->part.c_str());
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
  if (Storage.exists(job->path.c_str())) clearBookCache(job->path);
  if (!Storage.replaceFile(job->part.c_str(), job->path.c_str())) return failWork("cannot put the file in its place");
  fileChanged(job->path.c_str());
  job.reset();
  return reply(doc);
}

// One piece of Check, Hash or Give.
bool stepWork() {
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
  const size_t sent = job->size;
  job->work = Work::Check;
  if (!startReading(job->part.c_str()) || job->size != sent) return failWork("the card did not keep the whole file");
  return true;
}

bool doPut(const std::string& path, const size_t size, const std::string& sha) {
  if (isFolder(path.c_str())) return fail("that is a folder");
  if (!makeParents(path)) return fail("cannot make the folder");
  job = std::make_unique<Job>(Work::Take);
  job->path = path;
  job->sha = sha;
  job->size = size;
  const std::string part = path + ".part";
  if (!Storage.openFileForWrite("LINK", part, job->file)) return failWork("the card does not take a new file");
  job->part = part;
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

bool doScreen() {
  const size_t size = display.getBufferSize();
  auto* copy = static_cast<uint8_t*>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM));
  if (!copy) return fail("not enough memory");
  {
    // The home page drawing itself holds the lock for seconds; half a line more or less does not matter.
    RenderLock lock(etch::playing() ? RenderLock::Mode::Try : RenderLock::Mode::Blocking);
    memcpy(copy, display.getFrameBuffer(), size);
  }
  JsonDocument head;
  head["width"] = display.getDisplayWidth();
  head["height"] = display.getDisplayHeight();
  head["orientation"] = static_cast<int>(screen->getOrientation());
  head["screen"] = activityManager.currentScreenName();
  bool sent = reply(head);
  for (size_t at = 0; sent && at < size; at += MAX_PAYLOAD) {
    sent = sendFrame('D', copy + at, std::min(MAX_PAYLOAD, size - at));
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
  } else if (what == "draw") {
    etch::next();
    activityManager.goHome();
  } else if (what == "library") {
    activityManager.goToLibrary();
  } else if (what == "manga") {
    activityManager.goToManga();
  } else if (what == "wordle") {
    activityManager.goToWordle();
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
  doc["card"] = !cardMissing;
  if (!cardMissing) doc["cardSize"] = static_cast<double>(Storage.sdTotalBytes());
  const auto heap = HalMemory::getInternalHeap();
  doc["freeMemory"] = heap.freeBytes;
  doc["lowestMemory"] = heap.minFreeBytes;
  doc["slowest"] = slowestPass;
  slowestPass = 0;
#ifndef SIMULATOR
  const esp_partition_t* running = esp_ota_get_running_partition();
  doc["slot"] = running ? running->label : "?";
#endif
  return reply(doc);
}

bool doUpdate(const char* path) {
#ifdef SIMULATOR
  (void)path;
  return fail("the simulator has no program slots");
#else
  const auto progress = [](const size_t written, const size_t total, void* ctx) {
    auto* last = static_cast<int*>(ctx);
    const int percent = static_cast<int>(written * 100 / total);
    resetTaskWatchdogIfSubscribed();
    if (percent < *last + 10) return;
    *last = percent;
    JsonDocument doc;
    doc["percent"] = percent;
    reply(doc);
  };
  int last = 0;
  HalPowerManager::Lock fullSpeed;
  const auto result = firmware_flash::flashFromSdPath(path, progress, &last);
  if (result != firmware_flash::Result::OK) return fail(firmware_flash::resultName(result));
  writeTrial(1);
  Storage.remove(path);
  wantRestart = true;
  return ok();
#endif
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
    if (what == "list") return doList(path.c_str());
    if (what == "get") return doRead(path.c_str(), Work::Give);
    if (what == "put") return doPut(path, request["size"] | 0U, request["sha256"] | "");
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
  if (what == "screen") return doScreen();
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
}

// --- Wi-Fi -------------------------------------------------------------------------------

// Saved networks, the last one used first. An empty name stands for the one that the chip
// itself remembers, which is how the reader's first software leaves it behind.
std::vector<WifiCredential> networks() {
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
uint32_t netSince = 0;
uint32_t tryAgainAt = 0;
size_t candidate = 0;

void tickWifi() {
  const bool radioOn = WiFi.getMode() != WIFI_MODE_NULL;
  const bool connected = radioOn && WiFi.status() == WL_CONNECTED;
  // A Bluetooth page turner needs the radio while reading; network screens run it themselves.
  const bool leaveAlone = SETTINGS.ble.enabled != 0 || (activityManager.preventAutoSleep() && !ourWifi);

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

[[noreturn]] void restartNow(const bool asPowerWake) {
  delay(150);  // the last answer has to leave first
  closeSockets();
#ifdef SIMULATOR
  (void)asPowerWake;
  SimulatorLifecycle::rebootAsPowerWake();
#else
  napWakeMagic = asPowerWake ? NAP_WAKE_MAGIC : 0;
  WiFi.disconnect(true);
  ESP.restart();
  while (true) delay(1000);
#endif
}

}  // namespace

void guardUpdate() {
#ifndef SIMULATOR
  const uint8_t starts = readTrial();
  if (starts == 0) return;
  if (starts < 4) {
    writeTrial(starts + 1);
    return;
  }
  LOG_ERR("LINK", "The update keeps crashing; back to the program before it");
  writeTrial(0);
  if (ota_boot::switchTo(esp_ota_get_next_update_partition(nullptr))) ESP.restart();
#endif
}

bool isNapWake() {
#ifdef SIMULATOR
  return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
#else
  return esp_reset_reason() == ESP_RST_DEEPSLEEP && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
#endif
}

bool wokenFromNap() {
  static const bool woken = napWakeMagic == NAP_WAKE_MAGIC;
  napWakeMagic = 0;
  return woken;
}

void armNapTimer() {
  if (napMissMagic != NAP_MISS_MAGIC) {
    napMissMagic = NAP_MISS_MAGIC;
    napMisses = 0;
  }
  const uint32_t minutes = gpio.isUsbConnected() ? CABLE_MINUTES : napMisses >= 4 ? AWAY_MINUTES : NAP_MINUTES;
  esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(minutes) * 60 * 1000000);
}

void nap() {
  napping = true;
  LOG_INF("LINK", "Nap: looking for the Mac");
  uint16_t battery = 100;
  const bool low = powerManager.readBatteryPercentage(battery) && battery < 15 && !gpio.isUsbConnected();
  if (napMissMagic != NAP_MISS_MAGIC) napMisses = 0;
  napMissMagic = NAP_MISS_MAGIC;

  const auto checkButton = [] {
    gpio.update();
    if (gpio.isPressed(HalGPIO::BTN_POWER)) restartNow(true);
  };

  bool joined = false;
  if (!low) {
    if (!cardMissing) {
      WIFI_STORE.loadFromFile();
      SETTINGS.loadFromFile();
    }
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
    while (millis() - start < 4000 || clientFd >= 0 || (everServed && millis() - lastCommandAt < 5000)) {
      checkButton();
      pumpNetwork();
      if (clientFd < 0 && millis() - lastCallAt > 700) callOut();
      if (wantFullStart) restartNow(true);
      if (wantRestart) restartNow(false);
      if (wantSleep) break;
      resetTaskWatchdogIfSubscribed();
      delay(2);
    }
  } else if (!low) {
    ++napMisses;
  }
  updateIsGood();
  closeSockets();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  checkButton();
  LOG_INF("LINK", "Nap over");
  if (!cardMissing) Storage.prepareForDeepSleep();
  armNapTimer();
  powerManager.startDeepSleep(gpio);
}

void setCardMissing(const bool missing) { cardMissing = missing; }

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
  const bool quiet = ourWifi && !clockDue && clientFd < 0 && !etch::playing();
  if (quiet && !wordle::asking() && whereabouts::tick() && strcmp(activityManager.currentScreenName(), "Home") == 0)
    activityManager.requestUpdate();
  if (quiet || wordle::wanted() || wordle::asking()) wordle::tick();
#endif
  pumpNetwork();
  if (clientFd < 0 && millis() - lastCallAt > 10000) callOut();
}

bool busy() {
  if (job) lastWorkAt = millis();
  return job || (lastWorkAt != 0 && millis() - lastWorkAt < LINGER_MS) ||
         (awakeUntil != 0 && !reached(awakeUntil));
}

void personHere() { lastPersonAt = millis(); }

void letGoOfCard() {
  if (job) closeClient();
}

bool sleepRequested() {
  const bool wanted = wantSleep;
  wantSleep = false;
  return wanted;
}

}  // namespace maclink
