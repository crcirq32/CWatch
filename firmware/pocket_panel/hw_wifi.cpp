// Wi-Fi, the time, and the Wi-Fi check.
#include <Arduino.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <atomic>
#include <esp_sntp.h>
#include <esp_wifi.h>
#include <ping/ping_sock.h>
#include <sys/time.h>
#include "board.h"
#include "hw.h"
#include "setup_link.h"

// ---------- Joining ----------

static char name[33], password[65], address[16];
static WifiState wifi = WIFI_NONE;
static uint32_t joinAt = 0;
static bool scanWanted = false, scanning = false;
static WifiNet nets[24];
static int netCount = -1;
static std::atomic<bool> checking{false};

static void join() {
  WiFi.disconnect();
  WiFi.begin(name, password[0] ? password : NULL);
  joinAt = millis();
  wifi = WIFI_JOINING;
}

void hwWifiJoin(const char *ssid, const char *pass) {
  snprintf(name, sizeof(name), "%s", ssid);
  snprintf(password, sizeof(password), "%s", pass);
  Preferences p;
  p.begin("wifi", false);
  p.putString("name", name);
  p.putString("pass", password);
  p.end();
  join();
}

void hwWifiForget() {
  Preferences p;
  p.begin("wifi", false);
  p.clear();
  p.end();
  WiFi.disconnect();
  name[0] = password[0] = 0;
  wifi = WIFI_NONE;
}

WifiState hwWifiState() { return wifi; }
const char *hwWifiName() { return name; }
const char *hwWifiAddress() { return address; }
int hwRssi() {
  static int value = -100;
  static uint32_t at = 0;
  if (millis() - at > 900) {
    at = millis();
    value = WiFi.RSSI();
  }
  return value;
}

void hwWifiScan() {
  netCount = -1;
  scanWanted = true;
}
int hwWifiScanCount() { return netCount; }
bool hwWifiScanItem(int i, WifiNet *out) {
  if (i < 0 || i >= netCount) return false;
  *out = nets[i];
  return true;
}

static void keepScan(int found) {
  int kept = 0;
  for (int i = 0; i < found && kept < 24; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool repeat = false;
    for (int k = 0; k < kept; k++) repeat |= s == nets[k].ssid;  // strongest comes first
    if (repeat) continue;
    snprintf(nets[kept].ssid, sizeof(nets[kept].ssid), "%s", s.c_str());
    nets[kept].rssi = WiFi.RSSI(i);
    nets[kept].locked = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    kept++;
  }
  netCount = kept;
}

// ---------- Time ----------

static std::atomic<bool> synced{false};
static char zone[64];

bool hwTime(struct tm *out) {
  time_t t = time(nullptr);
  localtime_r(&t, out);
  return t > 1767225600;  // 2026 or later
}

static void onSync(struct timeval *) { synced = true; }

void timeSet(time_t utc) {
  struct timeval tv = {utc, 0};
  settimeofday(&tv, NULL);
  rtcWrite(utc);
}

void timeZoneSet(const char *posix) {
  snprintf(zone, sizeof(zone), "%s", posix);
  Preferences p;
  p.begin("time", false);
  p.putString("zone", zone);
  p.end();
  setenv("TZ", zone, 1);
  tzset();
}

// ---------- Running ----------

void wifiBegin() {
  Preferences p;
  p.begin("time", true);
  snprintf(zone, sizeof(zone), "%s", p.getString("zone", "EST5EDT,M3.2.0,M11.1.0").c_str());
  p.end();
  setenv("TZ", zone, 1);
  tzset();
  time_t t;
  if (rtcRead(&t)) {
    struct timeval tv = {t, 0};
    settimeofday(&tv, NULL);
  }
  sntp_set_time_sync_notification_cb(onSync);

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("cwatch");
  WiFi.setAutoReconnect(true);
  p.begin("wifi", true);
  snprintf(name, sizeof(name), "%s", p.getString("name", "").c_str());
  snprintf(password, sizeof(password), "%s", p.getString("pass", "").c_str());
  p.end();
  if (name[0]) join();
}

void wifiLoop() {
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && wifi != WIFI_JOINED && name[0]) {
    wifi = WIFI_JOINED;
    snprintf(address, sizeof(address), "%s", WiFi.localIP().toString().c_str());
    configTzTime(zone, "pool.ntp.org", "time.google.com");
  } else if (!up && wifi == WIFI_JOINED) {
    joinAt = millis();
    wifi = WIFI_JOINING;
  } else if (wifi == WIFI_JOINING && millis() - joinAt > 20000) {
    wifi = WIFI_FAILED;
    joinAt = millis();
    WiFi.disconnect();  // stop trying, or a scan can't run
  } else if (wifi == WIFI_FAILED && !scanWanted && !scanning && millis() - joinAt > 60000) {
    join();
  }
  if (synced.exchange(false)) rtcWrite(time(nullptr));

  if (scanWanted && !scanning && !checking && wifi != WIFI_JOINING) {
    scanWanted = false;
    scanning = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
    if (!scanning) netCount = 0;
  }
  if (scanning) {
    int n = WiFi.scanComplete();
    if (n != WIFI_SCAN_RUNNING) {
      scanning = false;
      keepScan(max(n, 0));
      WiFi.scanDelete();
    }
  }
}

// ---------- Wi-Fi check ----------
// Looks only at the network the watch has joined, and only at its own traffic.

static CheckRow rows[CHECK_ROWS];
static int rowCount = 0;
static portMUX_TYPE rowLock = portMUX_INITIALIZER_UNLOCKED;

bool hwCheckRunning() { return checking; }

bool hwCheckRow(int i, CheckRow *out) {
  portENTER_CRITICAL(&rowLock);
  bool ok = i < rowCount;
  if (ok) *out = rows[i];
  portEXIT_CRITICAL(&rowLock);
  return ok;
}

static void beginRow(const char *title) {
  CheckRow r = {};
  snprintf(r.name, sizeof(r.name), "%s", title);
  snprintf(r.detail, sizeof(r.detail), "Checking");
  r.level = CHECK_WAIT;
  portENTER_CRITICAL(&rowLock);
  if (rowCount < CHECK_ROWS) rows[rowCount++] = r;
  portEXIT_CRITICAL(&rowLock);
}

static void endRow(CheckLevel l, const char *format, ...) {
  char text[sizeof(rows[0].detail)];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  portENTER_CRITICAL(&rowLock);
  memcpy(rows[rowCount - 1].detail, text, sizeof(text));
  rows[rowCount - 1].level = l;
  portEXIT_CRITICAL(&rowLock);
}

struct PingResult {
  uint32_t sent = 0, received = 0, average = 0;
};

static PingResult pingHost(IPAddress ip, int count) {
  PingResult result;
  struct Context {
    SemaphoreHandle_t done;
    uint32_t total;
  } context = {xSemaphoreCreateBinary(), 0};
  esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
  config.target_addr.type = ESP_IPADDR_TYPE_V4;
  config.target_addr.u_addr.ip4.addr = (uint32_t)ip;
  config.count = count;
  config.interval_ms = 250;
  config.timeout_ms = 1000;
  esp_ping_callbacks_t callbacks = {};
  callbacks.cb_args = &context;
  callbacks.on_ping_success = [](esp_ping_handle_t h, void *arg) {
    uint32_t ms = 0;
    esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &ms, sizeof(ms));
    ((Context *)arg)->total += ms;
  };
  callbacks.on_ping_end = [](esp_ping_handle_t, void *arg) { xSemaphoreGive(((Context *)arg)->done); };
  esp_ping_handle_t ping = nullptr;
  if (esp_ping_new_session(&config, &callbacks, &ping) == ESP_OK) {
    esp_ping_start(ping);
    xSemaphoreTake(context.done, portMAX_DELAY);  // the timeouts above bound this
    esp_ping_get_profile(ping, ESP_PING_PROF_REQUEST, &result.sent, sizeof(result.sent));
    esp_ping_get_profile(ping, ESP_PING_PROF_REPLY, &result.received, sizeof(result.received));
    esp_ping_delete_session(ping);
    if (result.received) result.average = context.total / result.received;
  }
  vSemaphoreDelete(context.done);
  return result;
}

static bool weak(wifi_auth_mode_t m) { return m == WIFI_AUTH_OPEN || m == WIFI_AUTH_WEP || m == WIFI_AUTH_WPA_PSK; }

static void checkTask(void *) {
  wifi_ap_record_t ap = {};
  esp_wifi_sta_get_ap_info(&ap);

  beginRow("Signal");
  int rssi = 0;
  for (int i = 0; i < 5; i++) {
    rssi += WiFi.RSSI();
    delay(120);
  }
  rssi /= 5;
  if (rssi >= -63) endRow(CHECK_GOOD, "%d dBm, strong", rssi);
  else if (rssi >= -72) endRow(CHECK_GOOD, "%d dBm, fair", rssi);
  else if (rssi >= -80) endRow(CHECK_WARN, "%d dBm, weak. Move closer to the router.", rssi);
  else endRow(CHECK_BAD, "%d dBm, very weak. Move closer to the router.", rssi);

  beginRow("Security");
  switch (ap.authmode) {
    case WIFI_AUTH_OPEN: endRow(CHECK_BAD, "None. Others nearby can read unprotected traffic."); break;
    case WIFI_AUTH_WEP: endRow(CHECK_BAD, "WEP, which is easy to break. Change it."); break;
    case WIFI_AUTH_WPA_PSK: endRow(CHECK_BAD, "WPA, which is outdated. Use WPA2 or WPA3."); break;
    case WIFI_AUTH_WPA_WPA2_PSK: endRow(CHECK_WARN, "WPA and WPA2. Turn off the older WPA."); break;
    case WIFI_AUTH_WPA2_PSK: endRow(CHECK_GOOD, "WPA2. Good; WPA3 is better."); break;
    case WIFI_AUTH_WPA2_WPA3_PSK: endRow(CHECK_GOOD, "WPA2 and WPA3"); break;
    case WIFI_AUTH_WPA3_PSK: endRow(CHECK_GOOD, "WPA3, the strongest"); break;
    default: endRow(CHECK_GOOD, "Enterprise or other modern security"); break;
  }

  beginRow("Channel");
  int found = WiFi.scanNetworks(), shared = 0, same = 0;
  bool fake = false;
  for (int i = 0; i < found; i++) {
    if (WiFi.SSID(i) == (const char *)ap.ssid) {
      same++;
      fake |= weak(WiFi.encryptionType(i)) && !weak(ap.authmode);
    } else if (abs(WiFi.channel(i) - ap.primary) < 4 && WiFi.RSSI(i) > -85) {
      shared++;
    }
  }
  WiFi.scanDelete();
  if (found < 0) endRow(CHECK_WARN, "%d. Couldn't scan for neighbours.", ap.primary);
  else endRow(shared > 4 ? CHECK_WARN : CHECK_GOOD, "%d, overlapped by %d other network%s", ap.primary, shared, shared == 1 ? "" : "s");
  delay(300);

  beginRow("Router");
  PingResult router = pingHost(WiFi.gatewayIP(), 6);
  if (!router.received) endRow(CHECK_WARN, "No reply. Some routers ignore pings.");
  else {
    int lost = (router.sent - router.received) * 100 / router.sent;
    endRow(lost > 20 || router.average > 100 ? CHECK_WARN : CHECK_GOOD, "%d ms, %d%% of replies lost", (int)router.average, lost);
  }

  beginRow("Internet");
  PingResult net = pingHost(IPAddress(1, 1, 1, 1), 10);
  bool pinged = net.received > 0;
  if (!pinged) endRow(CHECK_BAD, "No reply from 1.1.1.1");
  else {
    int lost = (net.sent - net.received) * 100 / net.sent;
    endRow(lost > 30 ? CHECK_BAD : lost > 0 || net.average > 150 ? CHECK_WARN : CHECK_GOOD, "%d ms, %d%% of replies lost", (int)net.average, lost);
  }

  beginRow("Name lookup");
  IPAddress ip;
  uint32_t t0 = millis();
  bool named = WiFi.hostByName("example.com", ip) == 1;
  uint32_t took = millis() - t0;
  if (named) endRow(took > 500 ? CHECK_WARN : CHECK_GOOD, "Works, %d ms", (int)took);
  else endRow(CHECK_BAD, "Failed. The network's DNS isn't answering.");

  beginRow("Web access");
  HTTPClient http;
  http.setConnectTimeout(6000);
  http.setTimeout(6000);
  int code = http.begin("http://connectivitycheck.gstatic.com/generate_204") ? http.GET() : -1;
  http.end();
  if (code == 204) endRow(CHECK_GOOD, "Open, no login page");
  else if (code > 0) endRow(CHECK_WARN, "Something is intercepting web pages, such as a login page.");
  else endRow(CHECK_BAD, "Web pages can't be reached");

  beginRow("Copycats");
  if (found < 0) endRow(CHECK_WARN, "Couldn't scan");
  else if (fake) endRow(CHECK_BAD, "A less secure network is using this name. It could be a fake.");
  else if (same > 1) endRow(CHECK_GOOD, "%d access points share this name and are all secured", same);
  else endRow(CHECK_GOOD, "None using this name");

  checking = false;
  vTaskDelete(NULL);
}

void hwCheckStart() {
  if (scanning || checking.exchange(true)) return;
  portENTER_CRITICAL(&rowLock);
  rowCount = 0;
  portEXIT_CRITICAL(&rowLock);
  if (xTaskCreatePinnedToCore(checkTask, "check", 8192, NULL, 1, NULL, 0) != pdPASS) checking = false;
}
