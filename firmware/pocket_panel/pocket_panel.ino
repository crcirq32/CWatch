// Pocket Panel: a three-page touch interface for the
// Waveshare ESP32-S3-Touch-AMOLED-1.8 (V1 and V2 boards).
//
//   Page 1  Timer    start, pause, reset
//   Page 2  Display  brightness and accent colour (remembered after power-off)
//   Page 3  Device   battery, board revision, memory, uptime
//
// Swipe left and right to change page. The interface itself is in ui.h.

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>
#include "board.h"
#include "ui.h"

static Arduino_OLED *gfx = nullptr;
static Preferences prefs;
static volatile bool touchIrq = false;

static void IRAM_ATTR onTouchIrq() { touchIrq = true; }

static uint32_t tickMs() { return millis(); }

// LVGL hands over finished rectangles of pixels; send them to the panel.
static void flushDisplay(lv_display_t *disp, const lv_area_t *area, uint8_t *pixels) {
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)pixels,
                          lv_area_get_width(area), lv_area_get_height(area));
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

static void readTouch(lv_indev_t *indev, lv_indev_data_t *data) {
  static bool down = false;
  static int16_t lastX = 0, lastY = 0;
  (void)indev;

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
  data->point.x = lastX;
  data->point.y = lastY;
  data->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

// Called by the interface.
void uiSetBrightness(int percent) {
  gfx->setBrightness((uint8_t)map(percent, 0, 100, 0, 255));
}

void uiSaveSettings(int brightness, int accent) {
  prefs.putInt("bright", brightness);
  prefs.putInt("accent", accent);
}

static void stopWith(const char *why) {
  while (true) {
    Serial.println(why);
    delay(2000);
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nPocket Panel starting");

  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  boardReset();
  detectBoard();
  Serial.printf("Board: %s\n", boardName());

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

  pinMode(PIN_TOUCH_INT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_TOUCH_INT), onTouchIrq, FALLING);

  lv_init();
  lv_tick_set_cb(tickMs);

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

  prefs.begin("panel", false);
  int bright = constrain(prefs.getInt("bright", 80), 10, 100);
  int accent = constrain(prefs.getInt("accent", 0), 0, ACCENT_COUNT - 1);
  uiSetBrightness(bright);
  uiBuild(bright, accent);
  Serial.println("Ready");
}

void loop() {
  uint32_t wait = lv_timer_handler();
  delay(constrain(wait, (uint32_t)1, (uint32_t)10));
}
