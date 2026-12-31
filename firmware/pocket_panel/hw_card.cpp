// SD card and packet capture. Captures are ordinary .pcap files for Wireshark.
//
// Two kinds, both limited to the network the watch has joined:
//   This watch      complete packets the watch sends and receives
//   Whole network   radio frames of the joined access point. Data frames are cut
//                   to their header, so nobody's content (or password handshake)
//                   is stored: only which devices talk, when and how much.
#include <Arduino.h>
#include <WiFi.h>
#include <atomic>
#include <dirent.h>
#include <driver/sdmmc_host.h>
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <esp_vfs_fat.h>
#include <esp_wifi.h>
#include <freertos/ringbuf.h>
#include <lwip/netif.h>
#include <lwip/pbuf.h>
#include <sdmmc_cmd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include "board.h"
#include "hw.h"

#define MOUNT "/sdcard"
#define FOLDER MOUNT "/CWatch"
#define MB (1024 * 1024)
#define LONGEST 3600        // seconds
#define BIGGEST (200 * MB)  // bytes
#define KEEP_FREE_MB 20

static std::atomic<CardState> card{CARD_UNKNOWN};
static std::atomic<int> sizeMb{0}, freeMb{0};
static std::atomic<bool> cardBusy{false};
static sdmmc_card_t *mounted = nullptr;

CardState hwCardState() { return card; }
int hwCardSizeMb() { return sizeMb; }
int hwCardFreeMb() { return freeMb; }

static esp_err_t mountCard(bool format = false) {
  if (mounted) return ESP_OK;
  cardPinHigh();
  delay(10);
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.flags = SDMMC_HOST_FLAG_1BIT;
  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.width = 1;
  slot.clk = (gpio_num_t)PIN_SD_CLK;
  slot.cmd = (gpio_num_t)PIN_SD_CMD;
  slot.d0 = (gpio_num_t)PIN_SD_DATA;
  slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
  esp_vfs_fat_sdmmc_mount_config_t config = {};
  config.format_if_mount_failed = format;
  config.max_files = 3;
  config.allocation_unit_size = 32 * 1024;
  esp_err_t e = esp_vfs_fat_sdmmc_mount(MOUNT, &host, &slot, &config, &mounted);
  if (e != ESP_OK) mounted = nullptr;
  return e;
}

static void unmountCard() {
  if (mounted) esp_vfs_fat_sdcard_unmount(MOUNT, mounted);
  mounted = nullptr;
}

static void measure() {
  uint64_t total = 0, unused = 0;
  if (esp_vfs_fat_info(MOUNT, &total, &unused) == ESP_OK) {
    sizeMb = total / MB;
    freeMb = unused / MB;
  }
}

static void checkTask(void *) {
  unmountCard();  // it may have been swapped
  esp_err_t e = mountCard();
  if (e == ESP_OK) measure();
  // ESP_FAIL means the card answered but its file system can't be used here,
  // which is normal for cards over 32 GB as they come from the shop.
  card = e == ESP_OK ? CARD_READY : e == ESP_FAIL ? CARD_UNREADABLE : CARD_MISSING;
  unmountCard();
  cardBusy = false;
  vTaskDelete(NULL);
}

static void formatTask(void *) {
  unmountCard();
  esp_err_t e = mountCard();
  if (e == ESP_OK) e = esp_vfs_fat_sdcard_format(MOUNT, mounted);
  else if (e == ESP_FAIL) e = mountCard(true);
  if (e == ESP_OK) measure();
  card = e == ESP_OK ? CARD_READY : CARD_FAILED;
  unmountCard();
  cardBusy = false;
  vTaskDelete(NULL);
}

static void cardJob(TaskFunction_t task, CardState now) {
  if (hwCaptureRunning() || cardBusy.exchange(true)) return;
  card = now;
  if (xTaskCreatePinnedToCore(task, "card", 6144, NULL, 1, NULL, 0) != pdPASS) {
    card = CARD_FAILED;
    cardBusy = false;
  }
}

void hwCardCheck() { cardJob(checkTask, CARD_CHECKING); }
void hwCardFormat() { cardJob(formatTask, CARD_FORMATTING); }

// ---------- Shared hold, so the Reader and the upload server can keep the card
// mounted while they use it. Reference counted; refused while a capture runs.

static SemaphoreHandle_t sdMx = nullptr;
static int sdHolds = 0;

bool hwSdHold() {
  if (!sdMx) sdMx = xSemaphoreCreateMutex();
  xSemaphoreTake(sdMx, portMAX_DELAY);
  bool ok = true;
  if (sdHolds == 0) {
    if (hwCaptureRunning() || cardBusy.exchange(true)) {
      xSemaphoreGive(sdMx);
      return false;
    }
    if (mountCard() != ESP_OK) {
      unmountCard();
      cardBusy = false;
      card = CARD_MISSING;
      xSemaphoreGive(sdMx);
      return false;
    }
    measure();
    card = CARD_READY;
  }
  if (ok) sdHolds++;
  xSemaphoreGive(sdMx);
  return ok;
}

void hwSdRelease() {
  if (!sdMx) return;
  xSemaphoreTake(sdMx, portMAX_DELAY);
  if (sdHolds > 0 && --sdHolds == 0) {
    unmountCard();
    cardBusy = false;
  }
  xSemaphoreGive(sdMx);
}

const char *hwSdPath() { return MOUNT; }

// ---------- Capture ----------

struct Record {  // as it appears in a .pcap file
  uint32_t seconds, micros, kept, original;
};

static std::atomic<bool> running{false}, stopping{false};
static std::atomic<int> packets{0}, missed{0}, bytesKb{0};
static uint32_t startedAt, ranFor;
static CaptureKind kind;
static char fileName[40];
static const char *problem = nullptr;
static uint8_t accessPoint[6];

static StaticRingbuffer_t ringState;
static uint8_t *ringSpace = nullptr;
static RingbufHandle_t ring = nullptr;
static std::atomic<bool> collecting{false};

bool hwCaptureRunning() { return running; }
int hwCapturePackets() { return packets; }
int hwCaptureMissed() { return missed; }
int hwCaptureKb() { return bytesKb; }
int hwCaptureSeconds() { return ((running ? millis() : ranFor) - startedAt) / 1000; }
const char *hwCaptureFile() { return fileName; }
const char *hwCaptureProblem() { return problem; }

// Reserves room for one packet. The caller fills it, then calls SendComplete.
static Record *reserve(size_t kept, size_t original) {
  void *room = nullptr;
  if (!collecting || xRingbufferSendAcquire(ring, &room, sizeof(Record) + kept, 0) != pdTRUE) {
    if (collecting) missed++;
    return nullptr;
  }
  struct timeval now;
  gettimeofday(&now, NULL);
  Record *r = (Record *)room;
  *r = {(uint32_t)now.tv_sec, (uint32_t)now.tv_usec, (uint32_t)kept, (uint32_t)original};
  return r;
}

// ---- This watch: copy packets as they pass between Wi-Fi and the network stack

static netif_input_fn realInput = nullptr;
static netif_linkoutput_fn realOutput = nullptr;

static void copyPacket(struct pbuf *p) {
  size_t n = min((size_t)p->tot_len, (size_t)1600);
  if (Record *r = reserve(n, p->tot_len)) {
    pbuf_copy_partial(p, r + 1, n, 0);
    xRingbufferSendComplete(ring, r);
  }
}

static err_t onInput(struct pbuf *p, struct netif *n) {
  copyPacket(p);
  return realInput(p, n);
}

static err_t onOutput(struct netif *n, struct pbuf *p) {
  copyPacket(p);
  return realOutput(n, p);
}

// The hooks stay in place once set; "collecting" turns them on and off.
static esp_err_t addHooks(void *) {
  esp_netif_t *station = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  struct netif *n = station ? (struct netif *)esp_netif_get_netif_impl(station) : nullptr;
  if (!n || !n->input || !n->linkoutput) return ESP_FAIL;
  if (n->input != onInput) {
    realInput = n->input;
    n->input = onInput;
  }
  if (n->linkoutput != onOutput) {
    realOutput = n->linkoutput;
    n->linkoutput = onOutput;
  }
  return ESP_OK;
}

// ---- Whole network: radio frames of the joined access point

static void onFrame(void *buf, wifi_promiscuous_pkt_type_t type) {
  const wifi_promiscuous_pkt_t *f = (const wifi_promiscuous_pkt_t *)buf;
  const uint8_t *d = f->payload;
  int size = (int)f->rx_ctrl.sig_len - 4;  // without the checksum
  if (size < 24 || (type != WIFI_PKT_MGMT && type != WIFI_PKT_DATA)) return;
  if (memcmp(d + 4, accessPoint, 6) && memcmp(d + 10, accessPoint, 6) && memcmp(d + 16, accessPoint, 6)) return;
  int kept = min(size, 1600);
  if (type == WIFI_PKT_DATA) kept = min(size, 24 + ((d[1] & 3) == 3 ? 6 : 0) + (d[0] & 0x80 ? 2 : 0));
  if (Record *r = reserve(kept, size)) {
    memcpy(r + 1, d, kept);
    xRingbufferSendComplete(ring, r);
  }
}

static bool startCollecting() {
  if (kind == CAPTURE_WATCH) {
    if (esp_netif_tcpip_exec(addHooks, NULL) != ESP_OK) return false;
    collecting = true;
    return true;
  }
  memcpy(accessPoint, WiFi.BSSID(), 6);
  wifi_promiscuous_filter_t filter = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA};
  esp_wifi_set_promiscuous_filter(&filter);
  esp_wifi_set_promiscuous_rx_cb(onFrame);
  collecting = true;
  return esp_wifi_set_promiscuous(true) == ESP_OK;
}

static void stopCollecting() {
  if (kind == CAPTURE_NETWORK) esp_wifi_set_promiscuous(false);
  collecting = false;
  delay(30);  // let a packet that is being copied finish
}

static void chooseName(char *path, size_t size) {
  mkdir(FOLDER, 0777);
  struct tm t;
  struct stat s;
  const char *what = kind == CAPTURE_WATCH ? "watch" : "network";
  if (hwTime(&t)) {
    char when[20];
    strftime(when, sizeof(when), "%Y%m%d-%H%M%S", &t);
    snprintf(fileName, sizeof(fileName), "%s-%s.pcap", what, when);
  } else {
    for (int i = 1; i < 10000; i++) {
      snprintf(fileName, sizeof(fileName), "%s-%04d.pcap", what, i);
      snprintf(path, size, FOLDER "/%s", fileName);
      if (stat(path, &s) != 0) return;
    }
  }
  snprintf(path, size, FOLDER "/%s", fileName);
}

static void captureTask(void *) {
  char path[72];
  FILE *file = nullptr;
  esp_err_t e = mountCard();
  if (e != ESP_OK) {
    card = e == ESP_FAIL ? CARD_UNREADABLE : CARD_MISSING;
    problem = e == ESP_FAIL ? "The SD card needs formatting first. Tap SD card." : "No SD card found. Push it in until it clicks.";
  } else {
    measure();
    card = CARD_READY;
    chooseName(path, sizeof(path));
    if (freeMb < KEEP_FREE_MB) problem = "The SD card is full.";
    else if (!(file = fopen(path, "wb"))) problem = "Couldn't write to the SD card. Is its lock switch on?";
  }
  if (file) {
    static char buffer[8192];
    setvbuf(file, buffer, _IOFBF, sizeof(buffer));
    struct {
      uint32_t magic = 0xA1B2C3D4;
      uint16_t major = 2, minor = 4;
      int32_t zone = 0;
      uint32_t accuracy = 0, longest = 65535, link;
    } header;
    header.link = kind == CAPTURE_WATCH ? 1 : 105;  // Ethernet, or bare 802.11
    bool good = fwrite(&header, sizeof(header), 1, file) == 1;
    uint64_t written = sizeof(header);
    uint64_t room = min((uint64_t)BIGGEST, (uint64_t)(freeMb - KEEP_FREE_MB / 2) * MB);
    if (!startCollecting()) problem = "The capture couldn't start. Rejoin the Wi-Fi and try again.";
    uint32_t savedAt = millis();
    while (good && !problem) {
      size_t n = 0;
      void *item = xRingbufferReceive(ring, &n, pdMS_TO_TICKS(100));
      if (item) {
        size_t real = sizeof(Record) + ((Record *)item)->kept;
        good = fwrite(item, 1, real, file) == real;
        vRingbufferReturnItem(ring, item);
        written += real;
        packets++;
        bytesKb = written / 1024;
      } else if (stopping) {
        break;  // stopped, and everything collected is saved
      }
      if (millis() - savedAt > 3000) {  // so pulling the card loses little
        savedAt = millis();
        good = good && fflush(file) == 0 && fsync(fileno(file)) == 0;
      }
      if (!stopping && (written > room || millis() - startedAt > LONGEST * 1000UL)) {
        stopping = true;
        stopCollecting();
      } else if (stopping && collecting) {
        stopCollecting();
      }
    }
    if (collecting) stopCollecting();
    if (fclose(file) != 0) good = false;
    if (!good) problem = "Writing to the SD card failed. Was it taken out?";
    measure();
  }
  unmountCard();
  ranFor = millis();
  running = false;
  cardBusy = false;
  vTaskDelete(NULL);
}

const char *hwCaptureStart(CaptureKind wanted) {
  if (hwWifiState() != WIFI_JOINED) return "Join a Wi-Fi network first.";
  if (cardBusy.exchange(true)) return "The SD card is busy. Try again in a moment.";
  if (!ring) {
    const size_t size = 512 * 1024;
    ringSpace = (uint8_t *)heap_caps_aligned_alloc(4, size, MALLOC_CAP_SPIRAM);
    if (ringSpace) ring = xRingbufferCreateStatic(size, RINGBUF_TYPE_NOSPLIT, ringSpace, &ringState);
  }
  if (!ring) {
    cardBusy = false;
    return "Not enough memory. Restart the watch and try again.";
  }
  size_t n;
  while (void *old = xRingbufferReceive(ring, &n, 0)) vRingbufferReturnItem(ring, old);
  kind = wanted;
  packets = missed = bytesKb = 0;
  problem = nullptr;
  fileName[0] = 0;
  stopping = false;
  startedAt = millis();
  running = true;
  if (xTaskCreatePinnedToCore(captureTask, "capture", 8192, NULL, 2, NULL, 0) != pdPASS) {
    running = false;
    cardBusy = false;
    return "Not enough memory. Restart the watch and try again.";
  }
  return nullptr;
}

void hwCaptureStop() { stopping = true; }
