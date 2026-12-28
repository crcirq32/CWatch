// The interface. Change this file to make it your own.
#pragma once
#include <lvgl.h>
#include "board.h"

// Provided by pocket_panel.ino
void uiSetBrightness(int percent);
void uiSaveSettings(int brightness, int accent);

#define ACCENT_COUNT 3
static const uint32_t ACCENTS[ACCENT_COUNT] = {0xFF4A3D, 0x38D991, 0x4AA3FF};
#define COL_BG 0x000000
#define COL_CARD 0x1C1F22
#define COL_TEXT 0xFFFFFF
#define COL_DIM 0x9BA3AA

static int uiBrightness, uiAccent;

static lv_obj_t *tiles, *dots[3];
static lv_obj_t *ring, *timeLabel, *stateLabel, *startBtn, *startText;
static lv_obj_t *slider, *brightLabel, *swatches[ACCENT_COUNT];
static lv_obj_t *batteryVal, *memoryVal, *uptimeVal;

static bool running = false;
static uint32_t startedAt = 0, banked = 0;

static uint32_t elapsedMs() { return banked + (running ? millis() - startedAt : 0); }

// ---------- small helpers ----------

static lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  return l;
}

static lv_obj_t *button(lv_obj_t *parent, int w, uint32_t color, lv_event_cb_t cb) {
  lv_obj_t *b = lv_button_create(parent);
  lv_obj_set_size(b, w, 72);
  lv_obj_set_style_radius(b, 36, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  return b;
}

// ---------- state to screen ----------

static void showTimer() {
  uint32_t ms = elapsedMs();
  uint32_t s = ms / 1000;
  lv_label_set_text_fmt(timeLabel, "%02d:%02d.%d", (int)(s / 60 % 100), (int)(s % 60), (int)(ms / 100 % 10));
  lv_arc_set_value(ring, (int)(ms % 60000 / 100));
  lv_label_set_text(stateLabel, running ? "Running" : ms ? "Paused" : "Ready");
  lv_label_set_text(startText, running ? "Pause" : ms ? "Resume" : "Start");
}

static void showDevice() {
  int pct = batteryPercent();
  if (pct < 0) lv_label_set_text(batteryVal, "Not connected");
  else lv_label_set_text_fmt(batteryVal, "%d%%%s", pct, batteryCharging() ? " charging" : "");
  lv_label_set_text_fmt(memoryVal, "%d KB", (int)(ESP.getFreePsram() / 1024));
  uint32_t m = millis() / 60000;
  lv_label_set_text_fmt(uptimeVal, "%dh %02dm", (int)(m / 60), (int)(m % 60));
}

static void showDots() {
  if (!dots[2]) return;
  int page = (lv_obj_get_scroll_x(tiles) + SCREEN_W / 2) / SCREEN_W;
  for (int i = 0; i < 3; i++)
    lv_obj_set_style_bg_color(dots[i], lv_color_hex(i == page ? ACCENTS[uiAccent] : 0x3A4046), 0);
}

static void showAccent() {
  lv_color_t c = lv_color_hex(ACCENTS[uiAccent]);
  lv_obj_set_style_arc_color(ring, c, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(startBtn, c, 0);
  lv_obj_set_style_bg_color(slider, c, LV_PART_INDICATOR);
  for (int i = 0; i < ACCENT_COUNT; i++)
    lv_obj_set_style_border_width(swatches[i], i == uiAccent ? 5 : 0, 0);
  showDots();
}

// ---------- events ----------

static void onStart(lv_event_t *e) {
  (void)e;
  if (running) {
    banked = elapsedMs();
    running = false;
  } else {
    startedAt = millis();
    running = true;
  }
  showTimer();
}

static void onReset(lv_event_t *e) {
  (void)e;
  running = false;
  banked = 0;
  showTimer();
}

static void onSlide(lv_event_t *e) {
  uiBrightness = lv_slider_get_value(slider);
  lv_label_set_text_fmt(brightLabel, "%d%%", uiBrightness);
  uiSetBrightness(uiBrightness);
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) uiSaveSettings(uiBrightness, uiAccent);
}

static void onAccent(lv_event_t *e) {
  uiAccent = (int)(intptr_t)lv_event_get_user_data(e);
  showAccent();
  uiSaveSettings(uiBrightness, uiAccent);
}

static void onScroll(lv_event_t *e) {
  (void)e;
  showDots();
}

static void onFastTimer(lv_timer_t *t) {
  (void)t;
  if (running) showTimer();
}

static void onSlowTimer(lv_timer_t *t) {
  (void)t;
  showDevice();
}

// ---------- pages ----------

static void buildTimer(lv_obj_t *page) {
  ring = lv_arc_create(page);
  lv_obj_set_size(ring, 276, 276);
  lv_obj_align(ring, LV_ALIGN_TOP_MID, 0, 24);
  lv_arc_set_rotation(ring, 270);
  lv_arc_set_bg_angles(ring, 0, 360);
  lv_arc_set_range(ring, 0, 600);
  lv_arc_set_value(ring, 0);
  lv_obj_remove_style(ring, NULL, LV_PART_KNOB);
  lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(ring, 14, LV_PART_MAIN);
  lv_obj_set_style_arc_width(ring, 14, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(ring, lv_color_hex(COL_CARD), LV_PART_MAIN);

  timeLabel = label(page, "00:00.0", &lv_font_montserrat_48, COL_TEXT);
  lv_obj_set_width(timeLabel, 236);
  lv_obj_set_style_text_align(timeLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align_to(timeLabel, ring, LV_ALIGN_CENTER, 0, -8);
  stateLabel = label(page, "Ready", &lv_font_montserrat_20, COL_DIM);
  lv_obj_set_width(stateLabel, 160);
  lv_obj_set_style_text_align(stateLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align_to(stateLabel, ring, LV_ALIGN_CENTER, 0, 40);

  startBtn = button(page, 168, ACCENTS[0], onStart);
  lv_obj_align(startBtn, LV_ALIGN_TOP_LEFT, 28, 324);
  startText = label(startBtn, "Start", &lv_font_montserrat_28, 0x000000);
  lv_obj_center(startText);

  lv_obj_t *reset = button(page, 132, COL_CARD, onReset);
  lv_obj_align(reset, LV_ALIGN_TOP_RIGHT, -28, 324);
  lv_obj_center(label(reset, "Reset", &lv_font_montserrat_28, COL_TEXT));
}

static void buildDisplay(lv_obj_t *page) {
  lv_obj_align(label(page, "Display", &lv_font_montserrat_28, COL_TEXT), LV_ALIGN_TOP_LEFT, 32, 36);

  lv_obj_align(label(page, "Brightness", &lv_font_montserrat_20, COL_DIM), LV_ALIGN_TOP_LEFT, 32, 104);
  brightLabel = label(page, "", &lv_font_montserrat_20, COL_TEXT);
  lv_obj_align(brightLabel, LV_ALIGN_TOP_RIGHT, -32, 104);
  lv_label_set_text_fmt(brightLabel, "%d%%", uiBrightness);

  slider = lv_slider_create(page);
  lv_obj_set_size(slider, 272, 24);
  lv_obj_align(slider, LV_ALIGN_TOP_MID, 0, 154);
  lv_slider_set_range(slider, 10, 100);
  lv_slider_set_value(slider, uiBrightness, LV_ANIM_OFF);
  lv_obj_set_ext_click_area(slider, 20);
  lv_obj_set_style_bg_color(slider, lv_color_hex(COL_CARD), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(slider, lv_color_hex(COL_TEXT), LV_PART_KNOB);
  lv_obj_add_event_cb(slider, onSlide, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(slider, onSlide, LV_EVENT_RELEASED, NULL);

  lv_obj_align(label(page, "Accent", &lv_font_montserrat_20, COL_DIM), LV_ALIGN_TOP_LEFT, 32, 232);
  for (int i = 0; i < ACCENT_COUNT; i++) {
    lv_obj_t *s = lv_button_create(page);
    lv_obj_set_size(s, 84, 84);
    lv_obj_align(s, LV_ALIGN_TOP_LEFT, 32 + i * 110, 276);
    lv_obj_set_style_radius(s, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(s, 0, 0);
    lv_obj_set_style_bg_color(s, lv_color_hex(ACCENTS[i]), 0);
    lv_obj_set_style_border_color(s, lv_color_hex(COL_TEXT), 0);
    lv_obj_add_event_cb(s, onAccent, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    swatches[i] = s;
  }
}

static lv_obj_t *deviceRow(lv_obj_t *page, int row, const char *name) {
  int y = 100 + row * 72;
  lv_obj_align(label(page, name, &lv_font_montserrat_20, COL_DIM), LV_ALIGN_TOP_LEFT, 32, y);
  lv_obj_t *v = label(page, "", &lv_font_montserrat_20, COL_TEXT);
  lv_obj_align(v, LV_ALIGN_TOP_RIGHT, -32, y);
  if (row < 3) {
    lv_obj_t *line = lv_obj_create(page);
    lv_obj_remove_style_all(line);
    lv_obj_set_size(line, SCREEN_W - 64, 2);
    lv_obj_align(line, LV_ALIGN_TOP_MID, 0, y + 46);
    lv_obj_set_style_bg_color(line, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
  }
  return v;
}

static void buildDevice(lv_obj_t *page) {
  lv_obj_align(label(page, "Device", &lv_font_montserrat_28, COL_TEXT), LV_ALIGN_TOP_LEFT, 32, 36);
  batteryVal = deviceRow(page, 0, "Battery");
  lv_label_set_text(deviceRow(page, 1, "Board"), boardName());
  memoryVal = deviceRow(page, 2, "Free PSRAM");
  uptimeVal = deviceRow(page, 3, "Uptime");
}

static void uiBuild(int brightness, int accent) {
  uiBrightness = brightness;
  uiAccent = accent;

  lv_obj_t *scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);

  tiles = lv_tileview_create(scr);
  lv_obj_set_style_bg_color(tiles, lv_color_hex(COL_BG), 0);
  lv_obj_set_scrollbar_mode(tiles, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_event_cb(tiles, onScroll, LV_EVENT_SCROLL, NULL);

  buildTimer(lv_tileview_add_tile(tiles, 0, 0, LV_DIR_RIGHT));
  buildDisplay(lv_tileview_add_tile(tiles, 1, 0, LV_DIR_HOR));
  buildDevice(lv_tileview_add_tile(tiles, 2, 0, LV_DIR_LEFT));

  for (int i = 0; i < 3; i++) {
    dots[i] = lv_obj_create(scr);
    lv_obj_remove_style_all(dots[i]);
    lv_obj_set_size(dots[i], 10, 10);
    lv_obj_set_style_radius(dots[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dots[i], LV_OPA_COVER, 0);
    lv_obj_align(dots[i], LV_ALIGN_BOTTOM_MID, (i - 1) * 22, -20);
  }

  showAccent();
  showTimer();
  showDevice();
  lv_timer_create(onFastTimer, 50, NULL);
  lv_timer_create(onSlowTimer, 2000, NULL);
}
