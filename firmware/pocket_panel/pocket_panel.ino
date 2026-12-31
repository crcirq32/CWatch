// CWatch for the Waveshare ESP32-S3-Touch-AMOLED-1.8 (V1 and V2 boards).
//
//   ui.cpp            every screen
//   hw_ask.cpp        microphone, AI service, alarm sound
//   hw_card.cpp       SD card, packet capture
//   hw_wifi.cpp       Wi-Fi, time, Wi-Fi check
//   hw_scan.cpp       port scanner
//   hw_steps.cpp      step counter
//   hw_bluetooth.cpp  media remote
//   hw_update.cpp     updates over Wi-Fi
//   board.cpp         touch, battery, clock chip, sound chip
//
// Questions go to open models hosted by Groq. This file starts everything, drives the display, and takes settings over USB.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include <lvgl.h>
#include "board.h"
#include "build_number.h"
#include "hw.h"
#include "setup_link.h"
#include "ui.h"

#define VERSION "2.0"
#define SLEEP_AFTER 60000  // screen off after a minute untouched

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

Settings settings;
static Arduino_OLED *gfx = nullptr;
static uint16_t *colorMap = nullptr;  // every RGB565 colour, recoloured
static bool recolor = false;
static bool asleep = false, swallowTouch = false;
static volatile bool touchIrq = false;

static void IRAM_ATTR onTouchIrq() { touchIrq = true; }

// ---------- Display ----------

static void flushDisplay(lv_display_t *disp, const lv_area_t *area, uint8_t *pixels) {
  uint16_t *p = (uint16_t *)pixels;
  int32_t w = lv_area_get_width(area), h = lv_area_get_height(area);
  if (recolor)
    for (int32_t i = 0; i < w * h; i++) p[i] = colorMap[p[i]];
  gfx->draw16bitRGBBitmap(area->x1, area->y1, p, w, h);
  mirrorCapture(area->x1, area->y1, w, h, p);  // keep the phone mirror in step
  lv_display_flush_ready(disp);
}

// Both panels only accept rectangles that start on even and end on odd pixels.
static void evenArea(lv_event_t *e) {
  lv_area_t *a = (lv_area_t *)lv_event_get_param(e);
  a->x1 &= ~1;
  a->y1 &= ~1;
  a->x2 |= 1;
  a->y2 |= 1;
}

void hwApplyDisplay() {
  static int madeFor = 100;
  gfx->setBrightness(asleep ? 0 : map(settings.brightness, 0, 100, 0, 255));
  int sat = settings.mono ? 0 : settings.saturation;
  if (sat == madeFor) return;
  if (sat != 100 && !colorMap) colorMap = (uint16_t *)ps_malloc(65536 * 2);
  if (sat != 100 && colorMap) {
    for (int c = 0; c < 65536; c++) {
      int r = (c >> 11) * 255 / 31, g = (c >> 5 & 63) * 255 / 63, b = (c & 31) * 255 / 31;
      int y = (77 * r + 150 * g + 29 * b) >> 8;
      r = constrain(y + (r - y) * sat / 100, 0, 255);
      g = constrain(y + (g - y) * sat / 100, 0, 255);
      b = constrain(y + (b - y) * sat / 100, 0, 255);
      colorMap[c] = (r * 31 + 127) / 255 << 11 | (g * 63 + 127) / 255 << 5 | (b * 31 + 127) / 255;
    }
  }
  recolor = sat != 100 && colorMap;
  madeFor = sat;
  if (lv_screen_active()) lv_obj_invalidate(lv_screen_active());
}

static void sleepNow(bool sleep) {
  asleep = sleep;
  gfx->setBrightness(sleep ? 0 : map(settings.brightness, 0, 100, 0, 255));
  if (!sleep) lv_display_trigger_activity(NULL);
}

// ---------- Touch ----------

static void readTouch(lv_indev_t *indev, lv_indev_data_t *data) {
  static bool down = false;
  static int16_t lastX = 0, lastY = 0;
  (void)indev;
  // A phone mirror, when one is driving, stands in for the touch panel.
  int16_t rx, ry;
  bool rdown;
  if (mirrorTouchState(&rx, &ry, &rdown)) {
    if (rdown && asleep) {
      sleepNow(false);
      swallowTouch = true;
    }
    if (!rdown) swallowTouch = false;
    data->point.x = rx;
    data->point.y = ry;
    data->state = rdown && !swallowTouch ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    return;
  }
  // The V2 touch chip sleeps between touches and ignores I2C until its
  // interrupt fires, so only talk to it when there is something to read.
  if (touchIrq || down || boardRev == BOARD_V1) {
    touchIrq = false;
    int16_t x, y;
    down = touchRead(&x, &y);
    if (down) {
      lastX = x;
      lastY = y;
    }
  }
  if (down && asleep) {
    sleepNow(false);
    swallowTouch = true;  // the touch that wakes the screen presses nothing
  }
  if (!down) swallowTouch = false;
  data->point.x = lastX;
  data->point.y = lastY;
  data->state = down && !swallowTouch ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

// ---------- Saved settings ----------

static void loadSettings() {
  Preferences p;
  p.begin("panel", true);
  settings.brightness = constrain(p.getInt("bright", 80), 10, 100);
  settings.saturation = constrain(p.getInt("sat", 100), 0, 200);
  settings.mono = p.getBool("mono", false);
  settings.bluetooth = p.getBool("bt", false);
  settings.alarmOn = p.getBool("alarm", false);
  settings.alarmHour = constrain(p.getInt("hour", 7), 0, 23);
  settings.alarmMinute = constrain(p.getInt("minute", 0), 0, 59);
  settings.volume = constrain(p.getInt("vol", 90), 0, 100);
  p.end();
}

void hwSaveSettings() {
  Preferences p;
  p.begin("panel", false);
  p.putInt("bright", settings.brightness);
  p.putInt("sat", settings.saturation);
  p.putBool("mono", settings.mono);
  p.putBool("bt", settings.bluetooth);
  p.putBool("alarm", settings.alarmOn);
  p.putInt("hour", settings.alarmHour);
  p.putInt("minute", settings.alarmMinute);
  p.putInt("vol", settings.volume);
  p.end();
}

// ---------- Setup over USB ----------
// The flasher page sends one line: CWATCH {json}. The reply never includes
// the Wi-Fi password or any key.

static void usbReply(const char *problem) {
  JsonDocument d;
  static const char *const states[] = {"none", "joining", "joined", "failed"};
  d["version"] = VERSION;
  d["build"] = BUILD_NUMBER;
  d["board"] = hwBoardName();
  d["wifi"] = states[hwWifiState()];
  d["ssid"] = hwWifiName();
  d["ai"] = hwAskHasKey();
  d["model"] = aiModel();
  d["builder"] = aiHasBuilder();
  if (problem) d["problem"] = problem;
  Serial.print("CWATCH ");
  serializeJson(d, Serial);
  Serial.println();
}

static void usbLine(const String &line) {
  if (!line.startsWith("CWATCH ")) return;
  JsonDocument d;
  if (deserializeJson(d, line.c_str() + 7)) {
    usbReply("The message was damaged. Try again.");
    return;
  }
  if (d["tz"].is<const char *>()) timeZoneSet(d["tz"]);
  if (d["time"].is<long>()) timeSet(d["time"].as<long>());
  if (d["ai"].is<JsonObject>()) {
    JsonObject a = d["ai"];
    if (!aiConfigure(a["key"] | "", a["model"] | "", a["fireUrl"] | "", a["fireToken"] | "")) {
      usbReply("The task URL must start with https://api.anthropic.com/");
      return;
    }
  }
  if (d["forgetAi"] | false) aiForget();
  if (d["ssid"].is<const char *>()) hwWifiJoin(d["ssid"], d["pass"] | "");
  usbReply(nullptr);
}

static void readUsb() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      line.trim();
      usbLine(line);
      line = "";
    } else if (line.length() < 1500) {
      line += c;
    }
  }
}

// ---------- Start ----------

static void stopWith(const char *why) {
  while (true) {
    Serial.println(why);
    delay(2000);
  }
}

void setup() {
  Serial.setRxBufferSize(2048);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(20);  // never wait for a computer that isn't listening
  boardBegin();
  Serial.printf("\nCWatch %s build %d, board %s\n", VERSION, BUILD_NUMBER, hwBoardName());
  loadSettings();

  Arduino_DataBus *bus = new Arduino_ESP32QSPI(
      PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2, PIN_LCD_D3);
  if (boardRev == BOARD_V1) {
    gfx = new Arduino_SH8601(bus, GFX_NOT_DEFINED, 0, SCREEN_W, SCREEN_H);
  } else {
    // On V2 the visible picture starts 16 columns into the controller memory.
    gfx = new Arduino_CO5300(bus, GFX_NOT_DEFINED, 0, SCREEN_W, SCREEN_H, 16, 0, 16, 0);
  }
  if (!gfx->begin()) stopWith("Display did not start");
  gfx->fillScreen(0x0000);

  pinMode(PIN_BOOT, INPUT_PULLUP);
  pinMode(PIN_TOUCH_INT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_TOUCH_INT), onTouchIrq, FALLING);

  lv_init();
  lv_tick_set_cb([]() -> uint32_t { return millis(); });
  const size_t bufBytes = SCREEN_W * 40 * sizeof(uint16_t);
  void *buf = heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!buf) stopWith("Not enough memory for the display buffer");
  lv_display_t *disp = lv_display_create(SCREEN_W, SCREEN_H);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(disp, flushDisplay);
  lv_display_add_event_cb(disp, evenArea, LV_EVENT_INVALIDATE_AREA, NULL);
  lv_display_set_buffers(disp, buf, NULL, bufBytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, readTouch);

  askBegin();
  wifiBegin();
  stepsBegin();
  mirrorBegin();
  hwApplyDisplay();
  uiBegin();
  if (settings.bluetooth) hwBluetooth(true);
  Serial.printf("Ready. Free memory: %u KB internal, %u KB PSRAM\n", (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getFreePsram() / 1024));
}

void loop() {
  static bool wasPressed = false;
  static uint32_t pressedAt = 0;
  bool pressed = digitalRead(PIN_BOOT) == LOW;
  if (pressed && !wasPressed && millis() - pressedAt > 200) {
    pressedAt = millis();
    if (asleep) sleepNow(false);
    lv_display_trigger_activity(NULL);
    uiAskButton();
  }
  wasPressed = pressed;

  readUsb();
  wifiLoop();
  updateLoop();
  stepsLoop();
  if (uiKeepAwake() || mirrorAwake()) {
    if (asleep) sleepNow(false);
    lv_display_trigger_activity(NULL);
  } else if (!asleep && lv_display_get_inactive_time(NULL) > SLEEP_AFTER) {
    sleepNow(true);
  }
  uint32_t wait = lv_timer_handler();
  delay(constrain(wait, (uint32_t)1, (uint32_t)10));
}
