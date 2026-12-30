// Updates over Wi-Fi. The flasher site lists the newest build; the watch
// downloads it into the spare half of its flash, checks it, and restarts.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <atomic>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include "build_number.h"
#include "hw.h"
#include "setup_link.h"
#include "web.h"

#define SITE "https://crcirq32.github.io/CWatch/"
#define CHECK_EVERY (12UL * 3600 * 1000)

static std::atomic<UpdateState> state{UPDATE_NONE};
static std::atomic<int> progress{0}, newest{0};
static std::atomic<bool> busy{false};
static char problem[96];
static size_t newSize = 0;
static char newHash[65];

UpdateState hwUpdateState() { return state; }
int hwUpdateProgress() { return progress; }
int hwUpdateBuild() { return newest; }
int hwThisBuild() { return BUILD_NUMBER; }
const char *hwUpdateProblem() { return problem; }

static void fail(const char *why) {
  Serial.printf("Update: %s\n", why);
  snprintf(problem, sizeof(problem), "%s", why);
  state = UPDATE_FAILED;
}

static bool never() { return false; }

static bool readList() {
  std::string body;
  // The random part stops a cache from handing back an old list.
  int status = webRequest("GET", std::string(SITE "version.json?t=") + std::to_string(esp_random()), "", {},
                          [&](int, const char *d, size_t n) {
                            if (body.size() < 2000) body.append(d, n);
                          }, never);
  JsonDocument d;
  if (status != 200 || deserializeJson(d, body)) return false;
  int build = d["build"] | 0;
  const char *hash = d["sha256"] | "";
  newSize = d["size"] | 0;
  if (build <= 0 || strlen(hash) != 64 || newSize < 100000) return false;
  snprintf(newHash, sizeof(newHash), "%s", hash);
  newest = build;
  return true;
}

static void checkTask(void *) {
  if (!readList()) fail("Couldn't check for updates. Try again later.");
  else state = newest > BUILD_NUMBER ? UPDATE_READY : UPDATE_CURRENT;
  busy = false;
  vTaskDelete(NULL);
}

static void installTask(void *) {
  [&]() {
    if (!readList()) return fail("Couldn't reach the update site. Try again.");
    if (!Update.begin(newSize)) return fail("There's no room for the update.");
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    size_t got = 0;
    bool wrote = true;
    int status = webRequest("GET", SITE "app-" + std::to_string(newest) + ".bin", "", {}, [&](int code, const char *d, size_t n) {
      if (code != 200 || !wrote) return;
      mbedtls_sha256_update(&sha, (const uint8_t *)d, n);
      wrote = Update.write((uint8_t *)d, n) == n;
      got += n;
      progress = (int)(got * 100 / newSize);
    }, [&]() { return !wrote; });
    uint8_t sum[32];
    mbedtls_sha256_finish(&sha, sum);
    mbedtls_sha256_free(&sha);
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", sum[i]);
    if (!wrote || status != 200 || got != newSize) {
      Update.abort();
      return fail("The download stopped early. Your watch is unchanged. Try again.");
    }
    if (strcmp(hex, newHash) != 0) {
      Update.abort();
      return fail("The download was damaged, so it wasn't installed. Try again.");
    }
    if (!Update.end()) return fail("The update couldn't be installed. Your watch is unchanged.");
    state = UPDATE_RESTARTING;
    delay(1500);
    ESP.restart();
  }();
  busy = false;
  vTaskDelete(NULL);
}

static void run(TaskFunction_t task, UpdateState now) {
  if (busy.exchange(true)) return;
  progress = 0;
  state = now;
  if (xTaskCreatePinnedToCore(task, "update", 12288, NULL, 1, NULL, 0) != pdPASS) {
    busy = false;
    fail("Not enough memory. Restart the watch and try again.");
  }
}

void hwUpdateCheck() {
  if (hwWifiState() == WIFI_JOINED) run(checkTask, UPDATE_CHECKING);
}

void hwUpdateInstall() {
  if (hwWifiState() != WIFI_JOINED) return fail("Join a Wi-Fi network first.");
  if (hwBattery() >= 0 && hwBattery() < 20 && !hwCharging()) return fail("The battery is low. Plug the watch in first.");
  run(installTask, UPDATE_INSTALLING);
}

// Ask the starting code not to accept a new version until it has run a while.
// If it crashes before then, the bootloader can go back to the previous one.
extern "C" bool verifyRollbackLater() { return true; }

void updateLoop() {
  static bool accepted = false;
  static uint32_t joinedAt = 0, checkedAt = 0;
  uint32_t now = millis();
  if (!accepted && now > 20000) {
    accepted = true;
    esp_ota_mark_app_valid_cancel_rollback();
  }
  if (hwWifiState() != WIFI_JOINED) {
    joinedAt = 0;
    return;
  }
  if (!joinedAt) joinedAt = now | 1;
  if (busy || now - joinedAt < 15000 || (checkedAt && now - checkedAt < CHECK_EVERY)) return;
  if (hwAskState() == ASK_IDLE || hwAskState() == ASK_DONE) {
    checkedAt = now | 1;
    hwUpdateCheck();
  }
}
