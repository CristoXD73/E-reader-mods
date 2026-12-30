#include "Beacon.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <esp_bt.h>

#include <atomic>
#include <cstring>

namespace findbeacon {
namespace {
constexpr size_t KEY = 28;
RTC_DATA_ATTR uint8_t key[KEY];
RTC_DATA_ATTR bool known = false;
RTC_DATA_ATTR uint32_t count = 0;

// Straight to the radio: the Bluetooth host of the page turner is built without the sending half.
std::atomic<int> answer{-1};  // status of the last command, -1 while it is on its way

uint8_t expected[CALLS][8];
uint8_t phoneLink[CALLS][16], phoneWake[CALLS][16];
bool phoneExpected = false;
bool expecting = false;
std::atomic<bool> called{false}, wake{false};

// The radio sends such a name back to front.
bool sameName(const uint8_t* heard, const uint8_t* name) {
  for (int i = 0; i < 16; ++i)
    if (heard[i] != name[15 - i]) return false;
  return true;
}

// One advertisement: a row of length, kind, contents. The call is kind 0xFF, maker 0xFFFF, "X4" and its 8 bytes.
void heard(const uint8_t* ad, const size_t len) {
  for (size_t at = 0; at + 1 < len && ad[at] != 0; at += ad[at] + 1) {
    const uint8_t kind = ad[at + 1];
    if (phoneExpected && (kind == 0x06 || kind == 0x07) && at + 1 + ad[at] <= len) {
      for (size_t name = at + 2; name + 16 <= at + 1 + ad[at]; name += 16)
        for (int i = 0; i < CALLS; ++i) {
          if (sameName(ad + name, phoneWake[i])) wake = called = true;
          if (sameName(ad + name, phoneLink[i])) called = true;
        }
      continue;
    }
    if (ad[at] != 13 || at + 14 > len || memcmp(ad + at + 1, "\xFF\xFF\xFFX4", 5) != 0) continue;
    for (const auto& call : expected)
      if (memcmp(ad + at + 6, call, sizeof(call)) == 0) called = true;
  }
}

int received(uint8_t* data, const uint16_t len) {
  if (len >= 7 && data[0] == 0x04 && data[1] == 0x0E) answer = data[6];
  // LE meta event, advertising report. This radio always reports them one by one.
  if (expecting && len > 14 && data[0] == 0x04 && data[1] == 0x3E && data[3] == 0x02 && data[4] == 1 && 14 + data[13] <= len)
    heard(data + 14, data[13]);
  return 0;
}
void mayWrite() {}

bool command(const uint16_t code, const uint8_t* data, const uint8_t len) {
  uint8_t packet[4 + 32] = {0x01, static_cast<uint8_t>(code & 0xFF), static_cast<uint8_t>(code >> 8), len};
  if (len) memcpy(packet + 4, data, len);
  const uint32_t from = millis();
  while (!esp_vhci_host_check_send_available()) {
    if (millis() - from > 300) return false;
    delay(1);
  }
  answer = -1;
  esp_vhci_host_send_packet(packet, 4 + len);
  while (answer < 0 && millis() - from < 600) delay(1);
  if (answer != 0) LOG_ERR("BEACON", "Command %04x: %d", code, answer.load());
  return answer == 0;
}

bool startListening() {
  constexpr uint8_t events[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x3F};  // without this the reports are kept back
  constexpr uint8_t how[7] = {0x00, 0x30, 0x00, 0x30, 0x00, 0x00, 0x00};           // only listening, all the time
  constexpr uint8_t on[2] = {0x01, 0x00};
  return command(0x0C01, events, 8) && command(0x200B, how, 7) && command(0x200C, on, 2);
}

bool start() {
  uint8_t address[6];
  for (int i = 0; i < 6; ++i) address[i] = key[5 - i];
  address[5] |= 0xC0;
  uint8_t data[32] = {31, 0x1E, 0xFF, 0x4C, 0x00, 0x12, 0x19, 0x00};
  memcpy(data + 8, key + 6, KEY - 6);
  data[30] = key[0] >> 6;
  // Every 100 ms, nobody can connect, from the address above, on all three channels.
  constexpr uint8_t how[15] = {0xA0, 0x00, 0xA0, 0x00, 0x03, 0x01, 0, 0, 0, 0, 0, 0, 0, 0x07, 0x00};
  constexpr uint8_t on = 1;
  return command(0x2005, address, 6) && command(0x2006, how, 15) && command(0x2008, data, 32) &&
         command(0x200A, &on, 1);
}
}  // namespace

void loadKey() {
  uint8_t fresh[KEY + 1];
  HalFile file;
  known = Storage.exists(KEY_PATH) && Storage.openFileForRead("BEACON", KEY_PATH, file) &&
          file.read(fresh, sizeof(fresh)) == static_cast<int>(KEY);
  if (known) memcpy(key, fresh, KEY);
}

bool ready() { return known; }
uint32_t sent() { return count; }

static bool radio(const uint32_t ms, const bool signal, bool (*stop)()) {
  esp_bt_controller_config_t config = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  static constexpr esp_vhci_host_callback_t callbacks = {mayWrite, received};
  esp_err_t error = esp_bt_controller_init(&config);
  if (error == ESP_OK && (error = esp_bt_controller_enable(ESP_BT_MODE_BLE)) == ESP_OK)
    error = esp_vhci_host_register_callback(&callbacks);
  bool ok = error == ESP_OK;
  if (!ok) LOG_ERR("BEACON", "Radio: %s", esp_err_to_name(error));
  if (ok) {
    ok = command(0x0C03, nullptr, 0);
    if (ok && signal) {
      esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, ESP_PWR_LVL_P9);
      ok = start();
    }
    const bool listening = ok && expecting && startListening();
    const uint32_t from = millis();
    while (ok && millis() - from < ms && !called && !(stop && stop())) delay(5);
    constexpr uint8_t off[2] = {0, 0};
    if (listening) command(0x200C, off, 2);
    if (signal) command(0x200A, off, 1);
    if (ok && signal) ++count;
  }
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED) esp_bt_controller_disable();
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED) esp_bt_controller_deinit();
  return ok;
}

bool send(const uint32_t ms, bool (*stop)()) { return known && radio(ms, true, stop); }
bool listen(const uint32_t ms, bool (*stop)()) { return expecting && radio(ms, false, stop); }

void expectCall(const uint8_t (&calls)[CALLS][8]) {
  memcpy(expected, calls, sizeof(expected));
  expecting = true;
}
bool rung() { return called; }

void expectPhone(const uint8_t (&link)[CALLS][16], const uint8_t (&wakeUp)[CALLS][16]) {
  memcpy(phoneLink, link, sizeof(phoneLink));
  memcpy(phoneWake, wakeUp, sizeof(phoneWake));
  phoneExpected = true;
}
bool wanted() { return wake; }

}  // namespace findbeacon