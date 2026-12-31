// Every screen on the watch: home, Ask, Clock, Wi-Fi check, Settings, Remote.
#include <lvgl.h>
#include <stdio.h>
#include <string.h>
#include "hw.h"
#include "ui.h"

LV_FONT_DECLARE(font_text);
LV_FONT_DECLARE(font_icons);
LV_FONT_DECLARE(font_icons_small);
LV_FONT_DECLARE(font_clock);

LV_IMAGE_DECLARE(bg_home);
LV_IMAGE_DECLARE(icon_ask);
LV_IMAGE_DECLARE(icon_clock);
LV_IMAGE_DECLARE(icon_wifi);
LV_IMAGE_DECLARE(icon_settings);
LV_IMAGE_DECLARE(icon_steps);
LV_IMAGE_DECLARE(icon_remote);
LV_IMAGE_DECLARE(icon_reader);
LV_IMAGE_DECLARE(icon_music);
LV_IMAGE_DECLARE(icon_files);

#define ICON_MIC "\xEF\x84\xB0"
#define ICON_CLOCK "\xEF\x80\x97"
#define ICON_STOPWATCH "\xEF\x8B\xB2"
#define ICON_TIMER "\xEF\x89\x92"
#define ICON_SHIELD "\xEF\x8F\xAD"
#define ICON_BELL "\xEF\x83\xB3"
#define ICON_GEAR "\xEF\x80\x93"
#define ICON_WIFI "\xEF\x87\xAB"
#define ICON_KEYS "\xEF\x84\x9C"
#define ICON_PLAY "\xEF\x81\x8B"
#define ICON_PREV "\xEF\x81\x88"
#define ICON_NEXT "\xEF\x81\x91"
#define ICON_LOUD "\xEF\x80\xA8"
#define ICON_QUIET "\xEF\x80\xA7"
#define ICON_BACK "\xEF\x81\x93"
#define ICON_STOP "\xEF\x81\x8D"
#define ICON_PLUS "\xEF\x81\xA7"
#define ICON_REMOTE "\xEF\x8F\x8D"
#define ICON_CLOSE "\xEF\x80\x8D"
#define ICON_REDO "\xEF\x8B\xB1"

#define C_BG 0x000000
#define C_CARD 0x1C1F22
#define C_CARD2 0x33393E
#define C_TEXT 0xFFFFFF
#define C_DIM 0xA3ABB2
#define C_ASK 0xFF5A4C
#define C_CLOCK 0xFFB020
#define C_WIFI 0x38D991
#define C_SET 0x4AA3FF
#define C_BAD 0xFF4A3D

#define F20 &lv_font_montserrat_20
#define F28 &lv_font_montserrat_28
#define F48 &lv_font_montserrat_48

// ---------- Building blocks ----------

static void (*screenTick)() = nullptr;  // refreshes the open screen, 10 times a second

static lv_obj_t *label(lv_obj_t *p, const char *text, const lv_font_t *font, uint32_t color) {
  lv_obj_t *l = lv_label_create(p);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  return l;
}

static lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

static lv_obj_t *button(lv_obj_t *p, int w, int h, uint32_t color, lv_event_cb_t cb, void *data = nullptr) {
  lv_obj_t *b = lv_button_create(p);
  lv_obj_remove_style_all(b);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, h > 100 ? 32 : h / 2, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_60, LV_STATE_PRESSED);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, data);
  return b;
}

static lv_obj_t *textButton(lv_obj_t *p, int w, int h, uint32_t color, uint32_t ink, const char *text,
                            lv_event_cb_t cb, void *data = nullptr) {
  lv_obj_t *b = button(p, w, h, color, cb, data);
  lv_obj_center(label(b, text, F20, ink));
  return b;
}

static lv_obj_t *iconButton(lv_obj_t *p, int size, uint32_t color, uint32_t ink, const char *icon,
                            lv_event_cb_t cb, void *data = nullptr) {
  lv_obj_t *b = button(p, size, size, color, cb, data);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_center(label(b, icon, size > 90 ? &font_icons : &font_icons_small, ink));
  return b;
}

static lv_obj_t *centred(lv_obj_t *s, const lv_font_t *font, uint32_t color, int y) {
  lv_obj_t *l = label(s, "", font, color);
  lv_obj_set_width(l, SCREEN_W - 40);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
  return l;
}

static lv_obj_t *column(lv_obj_t *p, int y, int h) {
  lv_obj_t *c = box(p, 0, y, SCREEN_W, h);
  lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(c, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(c, LV_SCROLLBAR_MODE_ACTIVE);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_hor(c, 24, 0);
  lv_obj_set_style_pad_bottom(c, 40, 0);
  lv_obj_set_style_pad_row(c, 12, 0);
  return c;
}

// Change text only when it differs, so nothing is redrawn needlessly.
static void setText(lv_obj_t *l, const char *text) {
  if (strcmp(lv_label_get_text(l), text) != 0) lv_label_set_text(l, text);
}

static void show(lv_obj_t *o, bool on) {
  if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// Swap to an empty black screen. The old one is deleted once its event is over.
// Dimming of the starfield behind the next screen (0 = full brightness).
// Home sets this to 0; app screens darken it a little so text stays readable.
static lv_opa_t nextDim = 150;

static lv_obj_t *newScreen(void (*tick)()) {
  lv_obj_t *old = lv_screen_active();
  lv_obj_t *s = lv_obj_create(NULL);
  lv_obj_remove_style_all(s);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_BG), 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_image_src(s, &bg_home, 0);
  lv_obj_set_style_bg_image_recolor(s, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_image_recolor_opa(s, nextDim, 0);
  nextDim = 150;
  lv_obj_set_style_text_font(s, F20, 0);
  lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  screenTick = tick;
  lv_screen_load(s);
  if (old) lv_obj_delete_async(old);
  return s;
}

static void openHome(lv_event_t *e);
static void openReader(lv_event_t *e);
static void openBook(lv_event_t *e);
static void openUpload(lv_event_t *e);
static void openMusic(lv_event_t *e);
static void openFiles(lv_event_t *e);

static lv_obj_t *appScreen(const char *title, void (*tick)(), lv_event_cb_t back = openHome) {
  lv_obj_t *s = newScreen(tick);
  lv_obj_t *b = iconButton(s, 56, C_BG, C_TEXT, ICON_BACK, back);
  lv_obj_set_pos(b, 14, 10);
  lv_obj_set_ext_click_area(b, 14);
  lv_obj_align(label(s, title, F28, C_TEXT), LV_ALIGN_TOP_MID, 0, 22);
  return s;
}

// ---------- On-screen keyboard ----------

static lv_obj_t *typeArea;
static void (*typeDone)(const char *);
static lv_event_cb_t typeBack;

// ---------- On-screen keyboard: big keys in a scrollable pad ----------

static lv_obj_t *keyPad;
static int kbPage;  // 0 lower, 1 upper, 2 symbols
static bool kbNumeric;

enum { K_CHAR, K_CAPS, K_SYM, K_ABC, K_SPACE, K_BKSP, K_ENTER };

static void buildKeys();

static void kbSend() {
  static char text[400];
  snprintf(text, sizeof(text), "%s", lv_textarea_get_text(typeArea));
  if (text[0]) typeDone(text);
}

static void onKey(lv_event_t *e) {
  int code = (int)(intptr_t)lv_event_get_user_data(e);
  lv_obj_t *b = (lv_obj_t *)lv_event_get_target(e);
  switch (code) {
    case K_CHAR: lv_textarea_add_text(typeArea, lv_label_get_text(lv_obj_get_child(b, 0))); break;
    case K_SPACE: lv_textarea_add_text(typeArea, " "); break;
    case K_BKSP: lv_textarea_delete_char(typeArea); break;
    case K_CAPS: kbPage = kbPage == 0 ? 1 : 0; buildKeys(); break;
    case K_SYM: kbPage = 2; buildKeys(); break;
    case K_ABC: kbPage = 0; buildKeys(); break;
    case K_ENTER: kbSend(); break;
  }
}

static lv_obj_t *keyRow(int height) {
  lv_obj_t *row = lv_obj_create(keyPad);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, lv_pct(100), height);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, 6, 0);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return row;
}

static void addKey(lv_obj_t *row, const char *text, int code, int grow, uint32_t color, const lv_font_t *font) {
  lv_obj_t *b = lv_button_create(row);
  lv_obj_remove_style_all(b);
  lv_obj_set_height(b, lv_pct(100));
  lv_obj_set_flex_grow(b, grow);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_50, LV_STATE_PRESSED);
  lv_obj_add_event_cb(b, onKey, LV_EVENT_CLICKED, (void *)(intptr_t)code);
  lv_obj_center(label(b, text, font, C_TEXT));
}

static void addChars(const char *chars, int height) {
  lv_obj_t *row = keyRow(height);
  char one[2] = {0, 0};
  for (const char *p = chars; *p; p++) {
    one[0] = *p;
    addKey(row, one, K_CHAR, 10, C_CARD2, F28);
  }
}

static void addLetterRow(const char *chars, const char *leftKey, int leftCode, uint32_t leftColor) {
  lv_obj_t *row = keyRow(58);
  addKey(row, leftKey, leftCode, 15, leftColor, F20);
  char one[2] = {0, 0};
  for (const char *p = chars; *p; p++) {
    one[0] = *p;
    addKey(row, one, K_CHAR, 10, C_CARD2, F28);
  }
  addKey(row, "Del", K_BKSP, 15, C_CARD, F20);
}

static void buildKeys() {
  lv_obj_clean(keyPad);
  if (kbNumeric) {
    addChars("123", 72);
    addChars("456", 72);
    addChars("789", 72);
    lv_obj_t *row = keyRow(72);
    addKey(row, ".", K_CHAR, 10, C_CARD2, F28);
    addKey(row, "0", K_CHAR, 10, C_CARD2, F28);
    addKey(row, "Del", K_BKSP, 10, C_CARD, F20);
    addKey(keyRow(72), "Enter", K_ENTER, 10, C_WIFI, F20);
    return;
  }
  addChars("1234567890", 58);
  if (kbPage == 2) {
    addChars("@#$%&*-_+=", 58);
    addChars("()!?.,/:;'", 58);
    addChars("\"\\|~^`{}[]", 58);
  } else if (kbPage == 1) {
    addChars("QWERTYUIOP", 58);
    addChars("ASDFGHJKL", 58);
    addLetterRow("ZXCVBNM", "caps", K_CAPS, C_SET);
  } else {
    addChars("qwertyuiop", 58);
    addChars("asdfghjkl", 58);
    addLetterRow("zxcvbnm", "caps", K_CAPS, C_CARD);
  }
  lv_obj_t *row = keyRow(58);
  addKey(row, kbPage == 2 ? "ABC" : "#+=", kbPage == 2 ? K_ABC : K_SYM, 15, C_CARD, F20);
  addKey(row, "Space", K_SPACE, 40, C_CARD2, F20);
  addKey(row, "Enter", K_ENTER, 20, C_WIFI, F20);
}

static lv_obj_t *openKeyboard(const char *title, int limit, bool numeric, bool multiline, lv_event_cb_t back,
                              void (*done)(const char *)) {
  typeDone = done;
  typeBack = back;
  kbNumeric = numeric;
  kbPage = 0;
  lv_obj_t *s = appScreen(title, nullptr, back);
  int taH = multiline ? 100 : 60;
  typeArea = lv_textarea_create(s);
  lv_obj_set_size(typeArea, SCREEN_W - 32, taH);
  lv_obj_align(typeArea, LV_ALIGN_TOP_MID, 0, 66);
  lv_obj_set_style_text_font(typeArea, F20, 0);
  lv_obj_set_style_bg_color(typeArea, lv_color_hex(C_CARD), 0);
  lv_obj_set_style_text_color(typeArea, lv_color_hex(C_TEXT), 0);
  lv_obj_set_style_border_width(typeArea, 0, 0);
  lv_obj_set_style_radius(typeArea, 14, 0);
  lv_textarea_set_max_length(typeArea, limit);
  lv_textarea_set_one_line(typeArea, !multiline);
  // Shown as typed, not hidden: mistakes are easy to make on a small screen.
  int top = taH + 76;
  keyPad = box(s, 0, top, SCREEN_W, SCREEN_H - top);
  lv_obj_add_flag(keyPad, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(keyPad, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(keyPad, LV_SCROLLBAR_MODE_ON);
  lv_obj_set_flex_flow(keyPad, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(keyPad, 6, 0);
  lv_obj_set_style_pad_row(keyPad, 6, 0);
  lv_obj_set_style_pad_right(keyPad, 14, 0);  // leave room for the scrollbar
  buildKeys();
  return typeArea;
}
// ---------- Ask ----------

static lv_obj_t *askScroll, *askPrompt, *askHint, *askQuestion, *askAnswer, *askMic, *askMicIcon, *askPulse, *askSpinner;
static lv_obj_t *askLeft, *askRight, *askFix, *askYes, *askNo;
static uint32_t askVersion;
static int askShown;
static char askQ[400], askA[6000];

static void openAsk(lv_event_t *e);
static void openWifi(lv_event_t *e);

static bool askBusy() {
  AskState s = hwAskState();
  return s == ASK_HEARING || s == ASK_THINKING || s == ASK_ANSWERING;
}

static const char *askProblem() {
  if (hwWifiState() != WIFI_JOINED) return "Join a Wi-Fi network to ask questions.";
  if (!hwAskHasKey())
    return "One more step: add your free Groq key.\n\nOn a computer, open crcirq32.github.io/CWatch in Chrome, plug in the "
           "watch and use Set up watch.";
  return nullptr;
}

static void tickAsk() {
  AskState s = hwAskState();
  const char *problem = s == ASK_IDLE || s == ASK_ERROR ? askProblem() : nullptr;
  if (hwAskRead(&askVersion, askQ, sizeof(askQ), askA, sizeof(askA))) {
    lv_label_set_text(askQuestion, askQ);
    if (s == ASK_CONFIRM) lv_label_set_text_fmt(askAnswer, "Send this to Claude Code to build?\n\n%s", askA);
    else lv_label_set_text(askAnswer, askA);
  }
  bool asking = s == ASK_LISTENING || s == ASK_HEARING;
  bool talk = !problem && !asking && (askQ[0] || askA[0]);
  show(askScroll, talk);
  show(askPrompt, !talk);
  show(askHint, !talk && !problem && s != ASK_HEARING);
  setText(askHint, s == ASK_LISTENING ? "Listening. Tap when you're done." : "Tap to talk");
  if (problem) setText(askPrompt, problem);
  else if (s == ASK_HEARING) setText(askPrompt, "One moment.");
  else setText(askPrompt, "What do you want to know?");

  if (s != askShown) {
    askShown = s;
    lv_obj_set_style_text_font(askPrompt, F28, 0);
    lv_obj_set_style_text_color(askAnswer, lv_color_hex(s == ASK_ERROR ? 0xFF8B80 : C_TEXT), 0);
    if (s == ASK_THINKING) lv_obj_scroll_to_y(askScroll, 0, LV_ANIM_OFF);
    setText(askMicIcon, askBusy() ? ICON_STOP : ICON_MIC);
  }
  if (problem) lv_obj_set_style_text_font(askPrompt, F20, 0);
  show(askSpinner, askBusy());
  show(askPulse, s == ASK_LISTENING);
  if (s == ASK_LISTENING) {
    int d = 100 + hwAskLevel() * 40 / 100;
    lv_obj_set_size(askPulse, d, d);
    lv_obj_align(askPulse, LV_ALIGN_BOTTOM_MID, 0, -66 + d / 2);
  }
  bool confirm = s == ASK_CONFIRM;
  show(askYes, confirm);
  show(askNo, confirm);
  bool rest = s == ASK_IDLE || s == ASK_DONE || s == ASK_ERROR;
  show(askLeft, rest && !problem);
  show(askRight, rest && !problem && askQ[0]);
  show(askMic, !problem && !confirm);
  show(askFix, problem && hwWifiState() != WIFI_JOINED);
}

static void onMic(lv_event_t *e) {
  (void)e;
  AskState s = hwAskState();
  if (s == ASK_LISTENING) hwAskFinish();
  else if (askBusy()) hwAskCancel();
  else hwAskListen();
  tickAsk();
}

static void onSendRequest(lv_event_t *e) {
  (void)e;
  hwAskSendRequest();
  tickAsk();
}

static void onDropRequest(lv_event_t *e) {
  (void)e;
  hwAskCancel();
  tickAsk();
}

static void onNewChat(lv_event_t *e) {
  (void)e;
  hwAskNewChat();
  tickAsk();
}

static void onTyped(const char *text) {
  hwAskText(text);
  openAsk(nullptr);
}

static void onAskType(lv_event_t *e) {
  (void)e;
  openKeyboard("Question", 390, false, true, openAsk, onTyped);
}

static void onAskBack(lv_event_t *e) {
  if (hwAskState() == ASK_LISTENING) hwAskCancel();
  openHome(e);
}

static void openAsk(lv_event_t *e) {
  lv_obj_t *s = appScreen("Ask", tickAsk, onAskBack);
  askVersion = 0;
  askShown = -1;
  askQ[0] = askA[0] = 0;

  askScroll = column(s, 72, 270);
  askQuestion = label(askScroll, "", &font_text, C_DIM);
  lv_obj_set_width(askQuestion, SCREEN_W - 48);
  askAnswer = label(askScroll, "", &font_text, C_TEXT);
  lv_obj_set_width(askAnswer, SCREEN_W - 48);
  lv_obj_set_style_text_line_space(askAnswer, 3, 0);

  askPrompt = label(s, "", F28, C_TEXT);
  lv_obj_set_width(askPrompt, SCREEN_W - 64);
  lv_obj_set_style_text_align(askPrompt, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(askPrompt, LV_ALIGN_CENTER, 0, -44);

  askHint = centred(s, F20, C_DIM, 246);
  askPulse = box(s, 0, 0, 100, 100);
  lv_obj_set_style_radius(askPulse, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(askPulse, lv_color_hex(C_ASK), 0);
  lv_obj_set_style_bg_opa(askPulse, LV_OPA_40, 0);
  askMic = button(s, 88, 88, C_ASK, onMic);
  lv_obj_set_style_radius(askMic, LV_RADIUS_CIRCLE, 0);
  lv_obj_align(askMic, LV_ALIGN_BOTTOM_MID, 0, -10);
  askMicIcon = label(askMic, ICON_MIC, &font_icons_small, 0x000000);
  lv_obj_center(askMicIcon);
  askSpinner = lv_spinner_create(s);
  lv_obj_set_size(askSpinner, 100, 100);
  lv_obj_align(askSpinner, LV_ALIGN_BOTTOM_MID, 0, -4);
  lv_obj_remove_flag(askSpinner, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(askSpinner, 5, LV_PART_MAIN);
  lv_obj_set_style_arc_width(askSpinner, 5, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(askSpinner, lv_color_hex(C_CARD), LV_PART_MAIN);
  lv_obj_set_style_arc_color(askSpinner, lv_color_hex(C_TEXT), LV_PART_INDICATOR);
  askLeft = iconButton(s, 64, C_CARD, C_TEXT, ICON_KEYS, onAskType);
  lv_obj_align(askLeft, LV_ALIGN_BOTTOM_LEFT, 34, -22);
  askRight = iconButton(s, 64, C_CARD, C_TEXT, ICON_PLUS, onNewChat);
  lv_obj_align(askRight, LV_ALIGN_BOTTOM_RIGHT, -34, -22);
  askYes = textButton(s, 152, 64, C_ASK, 0x000000, "Send", onSendRequest);
  lv_obj_align(askYes, LV_ALIGN_BOTTOM_LEFT, 26, -22);
  askNo = textButton(s, 152, 64, C_CARD2, C_TEXT, "Don't send", onDropRequest);
  lv_obj_align(askNo, LV_ALIGN_BOTTOM_RIGHT, -26, -22);
  askFix = textButton(s, 200, 64, C_ASK, 0x000000, "Choose Wi-Fi", openWifi);
  lv_obj_align(askFix, LV_ALIGN_BOTTOM_MID, 0, -28);

  // Opened from the home screen: start listening straight away.
  if (e && lv_event_get_user_data(e) && !askProblem() && !askBusy() && hwAskState() != ASK_CONFIRM) hwAskListen();
  tickAsk();
}

// ---------- Clock, alarm, timer, stopwatch ----------

// These keep counting while other screens are open.
static bool timerOn, timerPaused, watchOn;
static uint32_t timerEnd, timerLeft, timerTotal = 300000;
static uint32_t watchStart, watchBank, laps[3];
static int lapCount;
static lv_obj_t *ringing;
static int ringingKind;  // 1 alarm, 2 timer
static bool snoozed;
static uint32_t snoozeAt;
static int alarmDoneDay = -1;

static uint32_t now() { return lv_tick_get(); }
static uint32_t timerRemaining() {
  if (timerPaused) return timerLeft;
  int32_t left = (int32_t)(timerEnd - now());
  return left > 0 ? left : 0;
}
static uint32_t watchElapsed() { return watchBank + (watchOn ? now() - watchStart : 0); }

static void formatHour(char *out, int size, int h, int m) {
  snprintf(out, size, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
}

static void stopRinging() {
  hwChime(false);
  if (ringing) lv_obj_delete_async(ringing);
  ringing = nullptr;
}

static void onRingStop(lv_event_t *e) {
  (void)e;
  snoozed = false;
  stopRinging();
}

static void onSnooze(lv_event_t *e) {
  (void)e;
  snoozed = true;
  snoozeAt = now() + 9 * 60000;
  stopRinging();
}

static void ring(int kind) {
  if (ringing) stopRinging();
  if (hwAskState() == ASK_LISTENING) hwAskCancel();
  ringingKind = kind;
  hwChime(true);
  ringing = box(lv_layer_top(), 0, 0, SCREEN_W, SCREEN_H);
  lv_obj_set_style_bg_color(ringing, lv_color_hex(C_CLOCK), 0);
  lv_obj_set_style_bg_opa(ringing, LV_OPA_COVER, 0);
  lv_obj_add_flag(ringing, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(label(ringing, kind == 1 ? ICON_BELL : ICON_TIMER, &font_icons, 0x000000), LV_ALIGN_TOP_MID, 0, 60);
  char text[24] = "Time's up";
  if (kind == 1) formatHour(text, sizeof(text), settings.alarmHour, settings.alarmMinute);
  lv_obj_align(label(ringing, text, F48, 0x000000), LV_ALIGN_TOP_MID, 0, 134);
  lv_obj_align(textButton(ringing, 280, 84, 0x000000, C_TEXT, "Stop", onRingStop), LV_ALIGN_BOTTOM_MID, 0, kind == 1 ? -124 : -60);
  if (kind == 1)
    lv_obj_align(textButton(ringing, 280, 68, 0xD98F0C, 0x000000, "Snooze 9 minutes", onSnooze), LV_ALIGN_BOTTOM_MID, 0, -36);
}

static void tickAlarms() {
  if (timerOn && !timerPaused && timerRemaining() == 0) {
    timerOn = false;
    ring(2);
  }
  if (snoozed && (int32_t)(now() - snoozeAt) >= 0) {
    snoozed = false;
    ring(1);
  }
  struct tm t;
  if (settings.alarmOn && hwTime(&t)) {
    bool due = t.tm_hour == settings.alarmHour && t.tm_min == settings.alarmMinute;
    if (due && alarmDoneDay != t.tm_yday) {
      alarmDoneDay = t.tm_yday;
      ring(1);
    } else if (!due) {
      alarmDoneDay = -1;
    }
  }
}

static int clockTab;
static lv_obj_t *clockBig, *clockAmPm, *clockDate, *clockNote;
static lv_obj_t *rollA, *rollB, *rollC, *clockArc, *clockBtnText, *clockSecondText;

static void openClock(lv_event_t *e);

static lv_obj_t *roller(lv_obj_t *p, const char *options, int selected, int w, lv_event_cb_t cb) {
  lv_obj_t *r = lv_roller_create(p);
  lv_roller_set_options(r, options, LV_ROLLER_MODE_INFINITE);
  lv_obj_set_width(r, w);
  lv_obj_set_style_text_font(r, F28, 0);
  lv_obj_set_style_text_line_space(r, 22, 0);
  lv_roller_set_visible_row_count(r, 3);
  lv_roller_set_selected(r, selected, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(r, lv_color_hex(C_BG), 0);
  lv_obj_set_style_border_width(r, 0, 0);
  lv_obj_set_style_text_color(r, lv_color_hex(0x6B737A), 0);
  lv_obj_set_style_bg_color(r, lv_color_hex(C_CARD), LV_PART_SELECTED);
  lv_obj_set_style_text_color(r, lv_color_hex(C_TEXT), LV_PART_SELECTED);
  if (cb) lv_obj_add_event_cb(r, cb, LV_EVENT_VALUE_CHANGED, NULL);
  return r;
}

static const char *numbers(int from, int to, bool pad) {
  static char out[400];
  int n = 0;
  for (int i = from; i <= to; i++) n += snprintf(out + n, sizeof(out) - n, pad ? "%02d%s" : "%d%s", i, i < to ? "\n" : "");
  return out;
}

static void tickFace() {
  struct tm t;
  if (!hwTime(&t)) {
    setText(clockBig, "--:--");
    setText(clockDate, "Join Wi-Fi to set the time");
    setText(clockAmPm, "");
    return;
  }
  char text[48];
  snprintf(text, sizeof(text), "%d:%02d", t.tm_hour % 12 ? t.tm_hour % 12 : 12, t.tm_min);
  setText(clockBig, text);
  snprintf(text, sizeof(text), "%s  %02d s", t.tm_hour < 12 ? "AM" : "PM", t.tm_sec);
  setText(clockAmPm, text);
  strftime(text, sizeof(text), "%A, %B ", &t);
  snprintf(text + strlen(text), 4, "%d", t.tm_mday);
  setText(clockDate, text);
  if (settings.alarmOn) {
    char when[16];
    formatHour(when, sizeof(when), settings.alarmHour, settings.alarmMinute);
    snprintf(text, sizeof(text), "Alarm %s", when);
    setText(clockNote, text);
  }
}

static void tickAlarmTab() {
  struct tm t;
  char text[48] = "Off";
  if (settings.alarmOn && hwTime(&t)) {
    int mins = (settings.alarmHour * 60 + settings.alarmMinute - t.tm_hour * 60 - t.tm_min + 1440) % 1440;
    if (mins == 0) mins = 1440;
    snprintf(text, sizeof(text), "Rings in %d h %d min", mins / 60, mins % 60);
  } else if (settings.alarmOn) {
    snprintf(text, sizeof(text), "Needs Wi-Fi once to set the time");
  }
  setText(clockNote, text);
}

static void onAlarmRoll(lv_event_t *e) {
  (void)e;
  settings.alarmHour = (lv_roller_get_selected(rollA) + 1) % 12 + (lv_roller_get_selected(rollC) ? 12 : 0);
  settings.alarmMinute = lv_roller_get_selected(rollB);
  alarmDoneDay = -1;
  hwSaveSettings();
  tickAlarmTab();
}

static void onAlarmSwitch(lv_event_t *e) {
  settings.alarmOn = lv_obj_has_state((lv_obj_t *)lv_event_get_target(e), LV_STATE_CHECKED);
  // Switching on during the chosen minute means tomorrow, not now.
  struct tm t;
  if (hwTime(&t)) alarmDoneDay = t.tm_yday;
  snoozed = false;
  hwSaveSettings();
  tickAlarmTab();
}

static void tickTimerTab() {
  if (!clockArc) return;
  if (!timerOn) {
    openClock(nullptr);
    return;
  }
  uint32_t left = timerRemaining(), s = (left + 999) / 1000;
  char text[16];
  snprintf(text, sizeof(text), "%02d:%02d", (int)(s / 60), (int)(s % 60));
  setText(clockBig, text);
  lv_arc_set_value(clockArc, timerTotal ? (int)((uint64_t)left * 1000 / timerTotal) : 0);
  setText(clockBtnText, timerPaused ? "Resume" : "Pause");
}

static void onTimerMain(lv_event_t *e) {
  (void)e;
  if (!timerOn) {
    timerTotal = (lv_roller_get_selected(rollA) * 60 + lv_roller_get_selected(rollB)) * 1000;
    if (!timerTotal) return;
    timerEnd = now() + timerTotal;
    timerOn = true;
    timerPaused = false;
    openClock(nullptr);
  } else if (timerPaused) {
    timerEnd = now() + timerLeft;
    timerPaused = false;
  } else {
    timerLeft = timerRemaining();
    timerPaused = true;
  }
}

static void onTimerCancel(lv_event_t *e) {
  (void)e;
  timerOn = timerPaused = false;
  openClock(nullptr);
}

static void formatWatch(char *out, int size, uint32_t ms) {
  if (ms >= 3600000) snprintf(out, size, "%d:%02d:%02d", (int)(ms / 3600000), (int)(ms / 60000 % 60), (int)(ms / 1000 % 60));
  else snprintf(out, size, "%02d:%02d.%d", (int)(ms / 60000), (int)(ms / 1000 % 60), (int)(ms / 100 % 10));
}

static void tickStopwatch() {
  char text[96];
  formatWatch(text, sizeof(text), watchElapsed());
  setText(clockBig, text);
  setText(clockBtnText, watchOn ? "Pause" : watchElapsed() ? "Resume" : "Start");
  setText(clockSecondText, watchOn ? "Lap" : "Reset");
  int n = 0;
  text[0] = 0;
  for (int i = 0; i < 3 && i < lapCount; i++) {
    char one[16];
    formatWatch(one, sizeof(one), laps[i]);
    n += snprintf(text + n, sizeof(text) - n, "%sLap %d   %s", i ? "\n" : "", lapCount - i, one);
  }
  setText(clockNote, text);
}

static void onWatchMain(lv_event_t *e) {
  (void)e;
  if (watchOn) watchBank = watchElapsed();
  else watchStart = now();
  watchOn = !watchOn;
  tickStopwatch();
}

static void onWatchSecond(lv_event_t *e) {
  (void)e;
  if (watchOn) {
    laps[2] = laps[1];
    laps[1] = laps[0];
    laps[0] = watchElapsed();
    lapCount++;
  } else {
    watchBank = 0;
    lapCount = 0;
  }
  tickStopwatch();
}

static void onClockTab(lv_event_t *e) {
  clockTab = (int)(intptr_t)lv_event_get_user_data(e);
  openClock(nullptr);
}

static void bigLabel(lv_obj_t *s, const lv_font_t *font, int y) {
  clockBig = label(s, "", font, C_TEXT);
  lv_obj_set_width(clockBig, SCREEN_W);
  lv_obj_set_style_text_align(clockBig, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_y(clockBig, y);
}

static void openClock(lv_event_t *e) {
  (void)e;
  static const char *const titles[] = {"Clock", "Alarm", "Timer", "Stopwatch"};
  static const char *const icons[] = {ICON_CLOCK, ICON_BELL, ICON_TIMER, ICON_STOPWATCH};
  static void (*const ticks[])() = {tickFace, tickAlarmTab, tickTimerTab, tickStopwatch};
  clockArc = nullptr;
  lv_obj_t *s = appScreen(titles[clockTab], ticks[clockTab]);

  if (clockTab == 0) {
    bigLabel(s, &font_clock, 112);
    clockAmPm = centred(s, F28, C_CLOCK, 222);
    clockDate = centred(s, F20, C_TEXT, 272);
    clockNote = centred(s, F20, C_DIM, 306);
  } else if (clockTab == 1) {
    rollA = roller(s, numbers(1, 12, false), (settings.alarmHour + 11) % 12, 84, onAlarmRoll);
    rollB = roller(s, numbers(0, 59, true), settings.alarmMinute, 84, onAlarmRoll);
    rollC = roller(s, "AM\nPM", settings.alarmHour / 12, 92, onAlarmRoll);
    lv_roller_set_options(rollC, "AM\nPM", LV_ROLLER_MODE_NORMAL);
    lv_roller_set_selected(rollC, settings.alarmHour / 12, LV_ANIM_OFF);
    lv_obj_align(rollA, LV_ALIGN_TOP_LEFT, 40, 78);
    lv_obj_align(rollB, LV_ALIGN_TOP_LEFT, 136, 78);
    lv_obj_align(rollC, LV_ALIGN_TOP_LEFT, 232, 78);
    clockNote = label(s, "", F20, C_DIM);
    lv_obj_align(clockNote, LV_ALIGN_TOP_LEFT, 32, 298);
    lv_obj_t *sw = lv_switch_create(s);
    lv_obj_set_size(sw, 76, 42);
    lv_obj_align(sw, LV_ALIGN_TOP_RIGHT, -30, 288);
    lv_obj_set_style_bg_color(sw, lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_bg_color(sw, lv_color_hex(C_CLOCK), LV_PART_INDICATOR | LV_STATE_CHECKED);
    if (settings.alarmOn) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, onAlarmSwitch, LV_EVENT_VALUE_CHANGED, NULL);
  } else if (clockTab == 2 && !timerOn) {
    rollA = roller(s, numbers(0, 99, true), timerTotal / 60000, 100, NULL);
    rollB = roller(s, numbers(0, 59, true), timerTotal / 1000 % 60, 100, NULL);
    lv_obj_align(rollA, LV_ALIGN_TOP_LEFT, 40, 78);
    lv_obj_align(rollB, LV_ALIGN_TOP_LEFT, 194, 78);
    lv_obj_align(label(s, "min", F20, C_DIM), LV_ALIGN_TOP_LEFT, 146, 154);
    lv_obj_align(label(s, "sec", F20, C_DIM), LV_ALIGN_TOP_LEFT, 300, 154);
    lv_obj_align(textButton(s, 200, 60, C_CLOCK, 0x000000, "Start", onTimerMain), LV_ALIGN_TOP_MID, 0, 282);
  } else if (clockTab == 2) {
    clockArc = lv_arc_create(s);
    lv_obj_set_size(clockArc, 190, 190);
    lv_obj_align(clockArc, LV_ALIGN_TOP_MID, 0, 76);
    lv_arc_set_rotation(clockArc, 270);
    lv_arc_set_bg_angles(clockArc, 0, 360);
    lv_arc_set_range(clockArc, 0, 1000);
    lv_obj_remove_style(clockArc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(clockArc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(clockArc, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_width(clockArc, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(clockArc, lv_color_hex(C_CARD), LV_PART_MAIN);
    lv_obj_set_style_arc_color(clockArc, lv_color_hex(C_CLOCK), LV_PART_INDICATOR);
    bigLabel(s, F48, 144);
    lv_obj_t *b = textButton(s, 148, 60, C_CLOCK, 0x000000, "Pause", onTimerMain);
    clockBtnText = lv_obj_get_child(b, 0);
    lv_obj_align(b, LV_ALIGN_TOP_LEFT, 28, 282);
    lv_obj_align(textButton(s, 148, 60, C_CARD2, C_TEXT, "Cancel", onTimerCancel), LV_ALIGN_TOP_RIGHT, -28, 282);
  } else {
    bigLabel(s, F48, 96);
    clockNote = centred(s, F20, C_DIM, 174);
    lv_obj_t *b = textButton(s, 148, 60, C_CLOCK, 0x000000, "Start", onWatchMain);
    clockBtnText = lv_obj_get_child(b, 0);
    lv_obj_align(b, LV_ALIGN_TOP_LEFT, 28, 282);
    lv_obj_t *c = textButton(s, 148, 60, C_CARD2, C_TEXT, "Reset", onWatchSecond);
    clockSecondText = lv_obj_get_child(c, 0);
    lv_obj_align(c, LV_ALIGN_TOP_RIGHT, -28, 282);
  }

  for (int i = 0; i < 4; i++) {
    lv_obj_t *b = iconButton(s, 62, i == clockTab ? C_CLOCK : C_CARD, i == clockTab ? 0x000000 : C_TEXT, icons[i], onClockTab,
                             (void *)(intptr_t)i);
    lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 36 + i * 78, -20);
  }
  ticks[clockTab]();
}

static void openClockAt(lv_event_t *e) {
  clockTab = (int)(intptr_t)lv_event_get_user_data(e);
  openClock(nullptr);
}

// ---------- Wi-Fi check ----------

static lv_obj_t *checkSignal, *checkBars[5], *checkVerdict, *checkDots[CHECK_ROWS], *checkText[CHECK_ROWS], *checkRun, *checkList;

static uint32_t levelColor(CheckLevel l) {
  return l == CHECK_GOOD ? C_WIFI : l == CHECK_WARN ? C_CLOCK : l == CHECK_BAD ? C_BAD : 0x555D64;
}

static int signalBars(int rssi) { return rssi >= -55 ? 5 : rssi >= -63 ? 4 : rssi >= -70 ? 3 : rssi >= -78 ? 2 : 1; }

static void tickCheck() {
  bool joined = hwWifiState() == WIFI_JOINED;
  int rssi = joined ? hwRssi() : 0, bars = joined ? signalBars(rssi) : 0;
  char text[96];
  if (joined) snprintf(text, sizeof(text), "%d dBm", rssi);
  else snprintf(text, sizeof(text), "No Wi-Fi");
  setText(checkSignal, text);
  for (int i = 0; i < 5; i++)
    lv_obj_set_style_bg_color(checkBars[i], lv_color_hex(i < bars ? (bars > 2 ? C_WIFI : bars == 2 ? C_CLOCK : C_BAD) : C_CARD2), 0);

  int bad = 0, warn = 0, seen = 0;
  for (int i = 0; i < CHECK_ROWS; i++) {
    CheckRow r;
    bool on = hwCheckRow(i, &r);
    show(lv_obj_get_parent(checkDots[i]), on);
    if (!on) continue;
    seen++;
    bad += r.level == CHECK_BAD;
    warn += r.level == CHECK_WARN;
    lv_obj_set_style_bg_color(checkDots[i], lv_color_hex(levelColor(r.level)), 0);
    snprintf(text, sizeof(text), "%s\n%s", r.name, r.detail);
    setText(checkText[i], text);
  }
  bool running = hwCheckRunning();
  if (!joined && !running) snprintf(text, sizeof(text), "Join a network in Settings first.");
  else if (running) snprintf(text, sizeof(text), "Checking %s", hwWifiName());
  else if (!seen) snprintf(text, sizeof(text), "Ready to check %s", hwWifiName());
  else if (bad) snprintf(text, sizeof(text), "%d problem%s found", bad, bad > 1 ? "s" : "");
  else if (warn) snprintf(text, sizeof(text), "Working, with %d thing%s to note", warn, warn > 1 ? "s" : "");
  else snprintf(text, sizeof(text), "No problems found");
  setText(checkVerdict, text);
  show(checkRun, !running);
  setText(lv_obj_get_child(checkRun, 0), joined ? "Check again" : "Choose Wi-Fi");
}

static void onCheck(lv_event_t *e) {
  if (hwWifiState() == WIFI_JOINED) {
    hwCheckStart();
    lv_obj_scroll_to_y(checkList, 0, LV_ANIM_OFF);
    tickCheck();
  } else {
    openWifi(e);
  }
}

static void openCheck(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Wi-Fi check", tickCheck);
  checkList = column(s, 72, SCREEN_H - 72);
  lv_obj_t *head = box(checkList, 0, 0, SCREEN_W - 48, 62);
  checkSignal = label(head, "", F48, C_TEXT);
  for (int i = 0; i < 5; i++) {
    checkBars[i] = box(head, 0, 0, 12, 14 + i * 9);
    lv_obj_set_style_radius(checkBars[i], 4, 0);
    lv_obj_set_style_bg_opa(checkBars[i], LV_OPA_COVER, 0);
    lv_obj_align(checkBars[i], LV_ALIGN_BOTTOM_RIGHT, -(4 - i) * 17, -8);
  }
  checkVerdict = label(checkList, "", F20, C_DIM);
  lv_obj_set_width(checkVerdict, SCREEN_W - 48);
  for (int i = 0; i < CHECK_ROWS; i++) {
    lv_obj_t *row = box(checkList, 0, 0, SCREEN_W - 48, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(row, lv_color_hex(C_CARD), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(row, 18, 0);
    lv_obj_set_style_pad_all(row, 14, 0);
    checkDots[i] = box(row, 0, 5, 14, 14);
    lv_obj_set_style_radius(checkDots[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(checkDots[i], LV_OPA_COVER, 0);
    checkText[i] = label(row, "", F20, C_TEXT);
    lv_obj_set_pos(checkText[i], 28, 0);
    lv_obj_set_width(checkText[i], SCREEN_W - 48 - 28 - 28);
  }
  checkRun = textButton(checkList, SCREEN_W - 48, 60, C_WIFI, 0x000000, "Check again", onCheck);
  if (hwWifiState() == WIFI_JOINED && !hwCheckRunning()) hwCheckStart();
  tickCheck();
}

// ---------- Settings ----------

static lv_obj_t *setBright, *setSat, *setVol, *setWifi, *setBt, *setUpdate, *setInfo, *satSlider;

static void openSettings(lv_event_t *e);
static void openBluetooth(lv_event_t *e);
static void openUpdate(lv_event_t *e);
static void openDeveloper(lv_event_t *e);
static void openMirror(lv_event_t *e);

static lv_obj_t *card(lv_obj_t *p, int h) {
  lv_obj_t *c = box(p, 0, 0, SCREEN_W - 48, h);
  lv_obj_set_style_bg_color(c, lv_color_hex(C_CARD), 0);
  lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(c, 22, 0);
  lv_obj_set_style_pad_hor(c, 18, 0);
  return c;
}

static lv_obj_t *slider(lv_obj_t *p, const char *name, int lo, int hi, int value, lv_event_cb_t cb, lv_obj_t **valueLabel) {
  lv_obj_t *c = card(p, 104);
  lv_obj_set_pos(label(c, name, F20, C_TEXT), 0, 16);
  *valueLabel = label(c, "", F20, C_DIM);
  lv_obj_align(*valueLabel, LV_ALIGN_TOP_RIGHT, 0, 16);
  lv_obj_t *s = lv_slider_create(c);
  lv_obj_set_size(s, SCREEN_W - 48 - 36 - 24, 20);
  lv_obj_align(s, LV_ALIGN_TOP_MID, 0, 62);
  lv_obj_set_ext_click_area(s, 16);
  lv_slider_set_range(s, lo, hi);
  lv_slider_set_value(s, value, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_CARD2), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_SET), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_TEXT), LV_PART_KNOB);
  lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(s, cb, LV_EVENT_RELEASED, NULL);
  return s;
}

static lv_obj_t *switchRow(lv_obj_t *p, const char *name, bool on, lv_event_cb_t cb) {
  lv_obj_t *c = card(p, 70);
  lv_obj_align(label(c, name, F20, C_TEXT), LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t *sw = lv_switch_create(c);
  lv_obj_set_size(sw, 76, 42);
  lv_obj_align(sw, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_style_bg_color(sw, lv_color_hex(C_CARD2), 0);
  lv_obj_set_style_bg_color(sw, lv_color_hex(C_SET), LV_PART_INDICATOR | LV_STATE_CHECKED);
  if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
  lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, NULL);
  return sw;
}

static lv_obj_t *linkRow(lv_obj_t *p, const char *name, lv_event_cb_t cb) {
  lv_obj_t *b = button(p, SCREEN_W - 48, 70, C_CARD, cb);
  lv_obj_set_style_radius(b, 22, 0);
  lv_obj_set_style_pad_hor(b, 18, 0);
  lv_obj_align(label(b, name, F20, C_TEXT), LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t *v = label(b, "", F20, C_DIM);
  lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
  lv_obj_set_size(v, 160, 24);
  lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(v, LV_ALIGN_RIGHT_MID, 0, 0);
  return v;
}

static void tickSettings() {
  char text[96];
  snprintf(text, sizeof(text), "%d%%", settings.brightness);
  setText(setBright, text);
  snprintf(text, sizeof(text), "%d%%", settings.volume);
  setText(setVol, text);
  if (settings.mono) snprintf(text, sizeof(text), "Off");
  else snprintf(text, sizeof(text), "%d%%", settings.saturation);
  setText(setSat, text);
  WifiState w = hwWifiState();
  setText(setWifi, w == WIFI_JOINED ? hwWifiName() : w == WIFI_JOINING ? "Joining" : "Not joined");
  setText(setBt, !settings.bluetooth ? "Off" : hwBluetoothLinked() ? "Connected" : "On");
  UpdateState u = hwUpdateState();
  setText(setUpdate, u == UPDATE_READY ? "Ready" : u == UPDATE_CURRENT ? "Up to date" : u == UPDATE_CHECKING ? "Checking" : u == UPDATE_INSTALLING ? "Installing" : "");
  lv_obj_set_style_text_color(setUpdate, lv_color_hex(u == UPDATE_READY ? C_SET : C_DIM), 0);
  int b = hwBattery();
  if (b < 0) snprintf(text, sizeof(text), "No battery\nBoard %s", hwBoardName());
  else snprintf(text, sizeof(text), "Battery %d%%%s\nBoard %s", b, hwCharging() ? ", charging" : "", hwBoardName());
  setText(setInfo, text);
}

static void onBright(lv_event_t *e) {
  settings.brightness = lv_slider_get_value((lv_obj_t *)lv_event_get_target(e));
  hwApplyDisplay();
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) hwSaveSettings();
  tickSettings();
}

static void onSat(lv_event_t *e) {
  settings.saturation = lv_slider_get_value((lv_obj_t *)lv_event_get_target(e));
  if (settings.saturation > 94 && settings.saturation < 106) settings.saturation = 100;
  tickSettings();
  // Recolouring the whole screen is slow, so do it once the finger lifts.
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
    hwApplyDisplay();
    hwSaveSettings();
  }
}

static void onVol(lv_event_t *e) {
  hwSetVolume(lv_slider_get_value((lv_obj_t *)lv_event_get_target(e)));
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) hwSaveSettings();
  tickSettings();
}

static void onMono(lv_event_t *e) {
  settings.mono = lv_obj_has_state((lv_obj_t *)lv_event_get_target(e), LV_STATE_CHECKED);
  if (settings.mono) lv_obj_add_state(satSlider, LV_STATE_DISABLED);
  else lv_obj_remove_state(satSlider, LV_STATE_DISABLED);
  hwApplyDisplay();
  hwSaveSettings();
  tickSettings();
}

static void openSettings(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Settings", tickSettings);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);
  slider(c, "Brightness", 10, 100, settings.brightness, onBright, &setBright);
  satSlider = slider(c, "Saturation", 0, 200, settings.saturation, onSat, &setSat);
  slider(c, "Volume", 0, 100, settings.volume, onVol, &setVol);
  if (settings.mono) lv_obj_add_state(satSlider, LV_STATE_DISABLED);
  switchRow(c, "Black and white", settings.mono, onMono);
  setWifi = linkRow(c, "Wi-Fi", openWifi);
  setBt = linkRow(c, "Bluetooth", openBluetooth);
  setUpdate = linkRow(c, "Update", openUpdate);
  linkRow(c, "Developer", openDeveloper);
  setInfo = label(c, "", F20, C_DIM);
  tickSettings();
}

// ---------- Update ----------

static lv_obj_t *updateText, *updateBar, *updateBtn;

static void tickUpdate() {
  char text[160];
  UpdateState u = hwUpdateState();
  bool joined = hwWifiState() == WIFI_JOINED;
  switch (u) {
    case UPDATE_READY: snprintf(text, sizeof(text), "Build %d is ready. You have build %d.\n\nYour settings are kept. It takes a minute or two.", hwUpdateBuild(), hwThisBuild()); break;
    case UPDATE_CURRENT: snprintf(text, sizeof(text), "You're up to date.\nBuild %d", hwThisBuild()); break;
    case UPDATE_CHECKING: snprintf(text, sizeof(text), "Checking for updates"); break;
    case UPDATE_INSTALLING: snprintf(text, sizeof(text), "Installing, %d%%\n\nLeave the watch on.", hwUpdateProgress()); break;
    case UPDATE_RESTARTING: snprintf(text, sizeof(text), "Done. Restarting."); break;
    case UPDATE_FAILED: snprintf(text, sizeof(text), "%s", hwUpdateProblem()); break;
    default: snprintf(text, sizeof(text), joined ? "Build %d" : "Join a Wi-Fi network to check for updates.\nBuild %d", hwThisBuild()); break;
  }
  setText(updateText, text);
  bool working = u == UPDATE_CHECKING || u == UPDATE_INSTALLING || u == UPDATE_RESTARTING;
  show(updateBar, u == UPDATE_INSTALLING);
  lv_bar_set_value(updateBar, hwUpdateProgress(), LV_ANIM_OFF);
  show(updateBtn, !working && joined);
  setText(lv_obj_get_child(updateBtn, 0), u == UPDATE_READY ? "Install" : "Check for updates");
}

static void onUpdate(lv_event_t *e) {
  (void)e;
  if (hwUpdateState() == UPDATE_READY) hwUpdateInstall();
  else hwUpdateCheck();
  tickUpdate();
}

static void openUpdate(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Update", tickUpdate, openSettings);
  updateText = label(s, "", F20, C_TEXT);
  lv_obj_set_width(updateText, SCREEN_W - 64);
  lv_obj_set_pos(updateText, 32, 96);
  updateBar = lv_bar_create(s);
  lv_obj_set_size(updateBar, SCREEN_W - 64, 16);
  lv_obj_align(updateBar, LV_ALIGN_TOP_MID, 0, 220);
  lv_obj_set_style_bg_color(updateBar, lv_color_hex(C_CARD2), LV_PART_MAIN);
  lv_obj_set_style_bg_color(updateBar, lv_color_hex(C_SET), LV_PART_INDICATOR);
  updateBtn = textButton(s, 260, 68, C_SET, 0x000000, "", onUpdate);
  lv_obj_align(updateBtn, LV_ALIGN_BOTTOM_MID, 0, -40);
  tickUpdate();
}

// ---------- Developer: signal meter and port scanner ----------

#define SIGNAL_POINTS 60  // one a second
static lv_obj_t *devSignal, *devRange, *devChart;
static lv_chart_series_t *devLine;
static uint32_t devAt;
static int devLow, devHigh;

static void openScanner(lv_event_t *e);
static void openCapture(lv_event_t *e);
static void openSteps(lv_event_t *e);
static lv_obj_t *devCapture;

static void tickDeveloper() {
  setText(devCapture, hwCaptureRunning() ? "Capturing" : "");
  if (now() - devAt < 1000) return;
  devAt = now();
  char text[64];
  if (hwWifiState() != WIFI_JOINED) {
    setText(devSignal, "No Wi-Fi");
    setText(devRange, "Join a network in Settings");
    lv_chart_set_next_value(devChart, devLine, LV_CHART_POINT_NONE);
    return;
  }
  int rssi = hwRssi(), bars = signalBars(rssi);
  if (rssi < devLow) devLow = rssi;
  if (rssi > devHigh) devHigh = rssi;
  snprintf(text, sizeof(text), "%d dBm", rssi);
  setText(devSignal, text);
  snprintf(text, sizeof(text), "Weakest %d, strongest %d", devLow, devHigh);
  setText(devRange, text);
  uint32_t color = bars > 2 ? C_WIFI : bars == 2 ? C_CLOCK : C_BAD;
  lv_obj_set_style_text_color(devSignal, lv_color_hex(color), 0);
  lv_chart_set_series_color(devChart, devLine, lv_color_hex(color));
  lv_chart_set_next_value(devChart, devLine, rssi);
}

static void openDeveloper(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Developer", tickDeveloper, openSettings);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);
  lv_obj_t *k = card(c, 246);
  lv_obj_set_pos(label(k, "Wi-Fi signal", F20, C_DIM), 0, 14);
  devSignal = label(k, "", F48, C_TEXT);
  lv_obj_set_pos(devSignal, 0, 40);
  devChart = lv_chart_create(k);
  lv_obj_set_size(devChart, SCREEN_W - 48 - 36, 96);
  lv_obj_set_pos(devChart, 0, 102);
  lv_obj_set_style_bg_opa(devChart, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(devChart, 0, 0);
  lv_obj_set_style_pad_all(devChart, 0, 0);
  lv_obj_set_style_line_color(devChart, lv_color_hex(C_CARD2), LV_PART_MAIN);
  lv_obj_set_style_line_width(devChart, 3, LV_PART_ITEMS);
  lv_obj_set_style_size(devChart, 0, 0, LV_PART_INDICATOR);
  lv_obj_remove_flag(devChart, LV_OBJ_FLAG_CLICKABLE);
  lv_chart_set_type(devChart, LV_CHART_TYPE_LINE);
  lv_chart_set_div_line_count(devChart, 3, 0);
  lv_chart_set_range(devChart, LV_CHART_AXIS_PRIMARY_Y, -95, -30);
  lv_chart_set_point_count(devChart, SIGNAL_POINTS);
  devLine = lv_chart_add_series(devChart, lv_color_hex(C_WIFI), LV_CHART_AXIS_PRIMARY_Y);
  devRange = label(k, "", F20, C_DIM);
  lv_obj_set_pos(devRange, 0, 208);
  linkRow(c, "Phone mirror", openMirror);
  linkRow(c, "Port scanner", openScanner);
  devCapture = linkRow(c, "Packet capture", openCapture);
  lv_obj_set_width(devCapture, 110);
  lv_obj_set_style_text_color(devCapture, lv_color_hex(C_BAD), 0);
  devLow = 0;
  devHigh = -127;
  devAt = now() - 1000;
  tickDeveloper();
}

// ---------- Phone mirror ----------

static lv_obj_t *mirrorUrlLbl;

static void tickMirror() {
  const char *url = hwMirrorUrl();
  setText(mirrorUrlLbl, url[0] ? url : "Join Wi-Fi first");
}

static void openMirror(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Phone mirror", tickMirror, openDeveloper);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);

  lv_obj_t *k = card(c, 118);
  lv_obj_set_pos(label(k, "Open on your phone", F20, C_DIM), 0, 14);
  mirrorUrlLbl = label(k, "", F28, C_WIFI);
  lv_label_set_long_mode(mirrorUrlLbl, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(mirrorUrlLbl, SCREEN_W - 48 - 36);
  lv_obj_set_pos(mirrorUrlLbl, 0, 44);

  lv_obj_t *h = card(c, 232);
  lv_obj_t *steps = label(h,
      "1. Put your phone on the same Wi-Fi as the watch.\n\n"
      "2. Open that web address in your browser.\n\n"
      "3. Tap Share, then Add to Home Screen, to keep it like an app.\n\n"
      "The watch screen shows on your phone, and your taps control it.",
      F20, C_TEXT);
  lv_label_set_long_mode(steps, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(steps, SCREEN_W - 48 - 36);
  lv_obj_set_pos(steps, 0, 12);

  tickMirror();
}

static char scanTarget[16], scanDone[16];  // what is typed, and what was last scanned
static const char *scanProblem;
static lv_obj_t *scanAddress, *scanBtn, *scanStatus, *scanBar, *scanList, *scanAsk;
static int scanShown;

static void tickScanner() {
  char text[128];
  bool running = hwScanRunning();
  int n = scanDone[0] ? hwScanCount() : 0;
  if (scanProblem) snprintf(text, sizeof(text), "%s", scanProblem);
  else if (running) snprintf(text, sizeof(text), "Scanning %s, %d%%", scanDone, hwScanProgress());
  else if (!scanDone[0]) snprintf(text, sizeof(text), "Tries %d common ports on one device. Scan only devices you own or may test.", hwScanTotal());
  else if (n) snprintf(text, sizeof(text), "%d open on %s", n, scanDone);
  else if (hwScanAnswered()) snprintf(text, sizeof(text), "%s answered. No common ports are open.", scanDone);
  else snprintf(text, sizeof(text), "No answer from %s. It may be off, or hiding.", scanDone);
  setText(scanStatus, text);
  show(scanBar, running);
  lv_bar_set_value(scanBar, hwScanProgress(), LV_ANIM_OFF);
  show(scanBtn, !running);
  show(scanAsk, !running && !scanProblem && n);
  for (; scanShown < n; scanShown++) {
    OpenPort p;
    if (!hwScanItem(scanShown, &p)) break;
    lv_obj_t *row = box(scanList, 0, 0, SCREEN_W - 48, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(row, lv_color_hex(C_CARD), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(row, 18, 0);
    lv_obj_set_style_pad_all(row, 14, 0);
    lv_obj_t *dot = box(row, 0, 5, 14, 14);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(p.note[0] ? C_CLOCK : C_WIFI), 0);
    snprintf(text, sizeof(text), "%d  %s%s%s", p.port, p.name, p.note[0] ? "\n" : "", p.note);
    lv_obj_t *l = label(row, text, F20, C_TEXT);
    lv_obj_set_pos(l, 28, 0);
    lv_obj_set_width(l, SCREEN_W - 48 - 56);
  }
}

static void onScan(lv_event_t *e) {
  (void)e;
  scanProblem = hwScanStart(scanTarget);
  if (!scanProblem) snprintf(scanDone, sizeof(scanDone), "%s", scanTarget);
  else scanDone[0] = 0;
  scanShown = 0;
  lv_obj_clean(scanList);
  tickScanner();
}

static void onAddress(const char *text) {
  if (!hwScanRunning()) {
    snprintf(scanTarget, sizeof(scanTarget), "%s", text);
    scanProblem = nullptr;
    scanDone[0] = 0;
  }
  openScanner(nullptr);
}

static void onEditAddress(lv_event_t *e) {
  (void)e;
  if (hwScanRunning()) return;
  openKeyboard("Address", 15, true, false, openScanner, onAddress);
  lv_textarea_set_text(typeArea, scanTarget);
}

static void onScanAsk(lv_event_t *e) {
  (void)e;
  char q[390];
  int used = snprintf(q, sizeof(q), "I scanned a device on my home network. Open ports:");
  OpenPort p;
  for (int i = 0; hwScanItem(i, &p) && used < 270; i++) used += snprintf(q + used, sizeof(q) - used, "%s %d %s", i ? "," : "", p.port, p.name);
  snprintf(q + used, sizeof(q) - used, ". What is it likely to be, and what should I secure first?");
  if (!askProblem()) hwAskText(q);
  openAsk(nullptr);
}

static void openScanner(lv_event_t *e) {
  (void)e;
  if (!scanTarget[0]) snprintf(scanTarget, sizeof(scanTarget), "%s", hwRouterAddress());
  lv_obj_t *s = appScreen("Port scanner", tickScanner, openDeveloper);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);
  scanAddress = linkRow(c, "Device", onEditAddress);
  lv_label_set_text(scanAddress, scanTarget[0] ? scanTarget : "Tap to enter");
  lv_obj_set_style_text_color(scanAddress, lv_color_hex(C_SET), 0);
  scanBtn = textButton(c, SCREEN_W - 48, 60, C_SET, 0x000000, "Scan", onScan);
  scanStatus = label(c, "", F20, C_DIM);
  lv_obj_set_width(scanStatus, SCREEN_W - 48);
  scanBar = lv_bar_create(c);
  lv_obj_set_size(scanBar, SCREEN_W - 48, 12);
  lv_obj_set_style_bg_color(scanBar, lv_color_hex(C_CARD2), LV_PART_MAIN);
  lv_obj_set_style_bg_color(scanBar, lv_color_hex(C_SET), LV_PART_INDICATOR);
  scanList = box(c, 0, 0, SCREEN_W - 48, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(scanList, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(scanList, 10, 0);
  scanAsk = textButton(c, SCREEN_W - 48, 60, C_ASK, 0x000000, "Ask AI about this", onScanAsk);
  scanShown = 0;
  tickScanner();
}

// ---------- Packet capture and SD card ----------

static CaptureKind capKind = CAPTURE_WATCH;
static const char *capProblem;
static bool capUsed;  // there is a finished or running capture to describe
static lv_obj_t *capCard, *capKinds[2], *capAbout, *capBtn, *capStatus;
static lv_obj_t *cardText, *cardBtn, *cardNo;
static bool cardSure;

static void openCard(lv_event_t *e);

static void cardSummary(char *out, int size) {
  switch (hwCardState()) {
    case CARD_READY: snprintf(out, size, "%d.%d GB free", hwCardFreeMb() / 1024, hwCardFreeMb() % 1024 * 10 / 1024); break;
    case CARD_MISSING: snprintf(out, size, "Not found"); break;
    case CARD_UNREADABLE: snprintf(out, size, "Needs format"); break;
    case CARD_FORMATTING: snprintf(out, size, "Formatting"); break;
    case CARD_FAILED: snprintf(out, size, "Problem"); break;
    default: snprintf(out, size, "Checking"); break;
  }
}

static void tickCapture() {
  char text[200];
  bool running = hwCaptureRunning();
  cardSummary(text, sizeof(text));
  setText(capCard, text);
  for (int i = 0; i < 2; i++) {
    lv_obj_set_style_bg_color(capKinds[i], lv_color_hex(i == capKind ? C_SET : C_CARD2), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(capKinds[i], 0), lv_color_hex(i == capKind ? 0x000000 : C_TEXT), 0);
  }
  setText(capAbout, capKind == CAPTURE_WATCH ? "Complete packets to and from this watch."
                                             : "Which devices talk on your Wi-Fi, when and how much. Not what they say.");
  lv_obj_set_style_bg_color(capBtn, lv_color_hex(running ? C_BAD : C_WIFI), 0);
  setText(lv_obj_get_child(capBtn, 0), running ? "Stop" : "Start");
  const char *why = capProblem ? capProblem : hwCaptureProblem();
  int s = hwCaptureSeconds(), kb = hwCaptureKb();
  if (why && !running) snprintf(text, sizeof(text), "%s", why);
  else if (!capUsed && !running) snprintf(text, sizeof(text), "Open the file in Wireshark on a computer. Capture only networks you own or may test.");
  else {
    int n = snprintf(text, sizeof(text), "%s %d packets, %d.%d MB, %d:%02d", running ? "Capturing." : "Saved.", hwCapturePackets(), kb / 1024,
                     kb % 1024 * 10 / 1024, s / 60, s % 60);
    if (hwCaptureMissed()) n += snprintf(text + n, sizeof(text) - n, "\n%d missed: too fast to save", hwCaptureMissed());
    if (!running) snprintf(text + n, sizeof(text) - n, "\nCWatch/%s", hwCaptureFile());
  }
  setText(capStatus, text);
}

static void onCapKind(lv_event_t *e) {
  if (hwCaptureRunning()) return;
  capKind = (CaptureKind)(intptr_t)lv_event_get_user_data(e);
  tickCapture();
}

static void onCapture(lv_event_t *e) {
  (void)e;
  if (hwCaptureRunning()) {
    hwCaptureStop();
  } else {
    capProblem = hwCaptureStart(capKind);
    capUsed = !capProblem;
  }
  tickCapture();
}

static void openCapture(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Capture", tickCapture, openDeveloper);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);
  capCard = linkRow(c, "SD card", openCard);
  lv_obj_t *row = box(c, 0, 0, SCREEN_W - 48, 56);
  static const char *const names[] = {"This watch", "Network"};
  for (int i = 0; i < 2; i++) {
    capKinds[i] = textButton(row, 154, 56, C_CARD2, C_TEXT, names[i], onCapKind, (void *)(intptr_t)i);
    lv_obj_set_pos(capKinds[i], i * 166, 0);
  }
  capAbout = label(c, "", F20, C_DIM);
  lv_obj_set_width(capAbout, SCREEN_W - 48);
  capBtn = textButton(c, SCREEN_W - 48, 60, C_WIFI, 0x000000, "Start", onCapture);
  capStatus = label(c, "", F20, C_TEXT);
  lv_obj_set_width(capStatus, SCREEN_W - 48);
  if (!hwCaptureRunning()) hwCardCheck();
  tickCapture();
}

static void tickCard() {
  char text[220];
  CardState s = hwCardState();
  switch (s) {
    case CARD_READY:
      snprintf(text, sizeof(text), "Ready to use.\n%d.%d GB card, %d.%d GB free", hwCardSizeMb() / 1024, hwCardSizeMb() % 1024 * 10 / 1024,
               hwCardFreeMb() / 1024, hwCardFreeMb() % 1024 * 10 / 1024);
      break;
    case CARD_MISSING: snprintf(text, sizeof(text), "No card found. Push it in until it clicks, then check again."); break;
    case CARD_UNREADABLE: snprintf(text, sizeof(text), "The watch can't read this card yet. Format it to use it here. Macs and PCs can still read it."); break;
    case CARD_FORMATTING: snprintf(text, sizeof(text), "Formatting. Leave the card in and the watch on."); break;
    case CARD_FAILED: snprintf(text, sizeof(text), "Formatting failed. Check the card's lock switch, or try another card."); break;
    default: snprintf(text, sizeof(text), "Checking the card"); break;
  }
  bool idle = s != CARD_CHECKING && s != CARD_FORMATTING && s != CARD_UNKNOWN && !hwCaptureRunning();
  if (!idle) cardSure = false;
  if (cardSure) snprintf(text, sizeof(text), "Erase this card?\n\nEverything on it will be deleted. This can't be undone.");
  setText(cardText, text);
  show(cardBtn, idle);
  show(cardNo, cardSure);
  bool format = s == CARD_READY || s == CARD_UNREADABLE || s == CARD_FAILED;
  setText(lv_obj_get_child(cardBtn, 0), cardSure ? "Erase and format" : format ? "Format card" : "Check again");
  lv_obj_set_style_bg_color(cardBtn, lv_color_hex(cardSure ? C_BAD : s == CARD_READY ? C_CARD2 : C_SET), 0);
  lv_obj_set_style_text_color(lv_obj_get_child(cardBtn, 0), lv_color_hex(!cardSure && s == CARD_READY ? C_TEXT : 0x000000), 0);
}

static void onCardMain(lv_event_t *e) {
  (void)e;
  if (cardSure) {
    cardSure = false;
    hwCardFormat();
  } else if (hwCardState() == CARD_MISSING) {
    hwCardCheck();
  } else {
    cardSure = true;
  }
  tickCard();
}

static void onCardNo(lv_event_t *e) {
  (void)e;
  cardSure = false;
  tickCard();
}

static void openCard(lv_event_t *e) {
  (void)e;
  cardSure = false;
  lv_obj_t *s = appScreen("SD card", tickCard, openCapture);
  cardText = label(s, "", F20, C_TEXT);
  lv_obj_set_width(cardText, SCREEN_W - 64);
  lv_obj_set_pos(cardText, 32, 90);
  cardNo = textButton(s, 280, 64, C_TEXT, 0x000000, "Keep it", onCardNo);
  lv_obj_align(cardNo, LV_ALIGN_BOTTOM_MID, 0, -28);
  cardBtn = textButton(s, 280, 64, C_CARD2, C_TEXT, "", onCardMain);
  lv_obj_align(cardBtn, LV_ALIGN_BOTTOM_MID, 0, -106);
  tickCard();
}

// ---------- Wi-Fi settings ----------

static lv_obj_t *wifiStatus, *wifiForget, *wifiList;
static bool wifiListed;
static char wifiPick[33];

static void onPassword(const char *text) {
  hwWifiJoin(wifiPick, text);
  openWifi(nullptr);
}

static void onNetwork(lv_event_t *e) {
  WifiNet n;
  if (!hwWifiScanItem((int)(intptr_t)lv_event_get_user_data(e), &n)) return;
  snprintf(wifiPick, sizeof(wifiPick), "%s", n.ssid);
  if (n.locked) {
    openKeyboard("Password", 63, false, false, openWifi, onPassword);
  } else {
    hwWifiJoin(wifiPick, "");
    openWifi(nullptr);
  }
}

static void onForget(lv_event_t *e) {
  (void)e;
  hwWifiForget();
}

static void onRescan(lv_event_t *e) {
  (void)e;
  hwWifiScan();
  wifiListed = false;
  lv_obj_clean(wifiList);
}

static void tickWifi() {
  char text[128];
  WifiState w = hwWifiState();
  if (w == WIFI_JOINED) snprintf(text, sizeof(text), "Joined %s\n%s", hwWifiName(), hwWifiAddress());
  else if (w == WIFI_JOINING) snprintf(text, sizeof(text), "Joining %s", hwWifiName());
  else if (w == WIFI_FAILED) snprintf(text, sizeof(text), "Couldn't join %s. Check the password, or move closer to the router.", hwWifiName());
  else snprintf(text, sizeof(text), "Choose a network");
  setText(wifiStatus, text);
  show(wifiForget, w != WIFI_NONE);
  int n = hwWifiScanCount();
  if (wifiListed || n < 0) return;
  wifiListed = true;
  lv_obj_clean(wifiList);
  for (int i = 0; i < n; i++) {
    WifiNet net;
    if (!hwWifiScanItem(i, &net)) continue;
    lv_obj_t *b = button(wifiList, SCREEN_W - 48, 64, C_CARD, onNetwork, (void *)(intptr_t)i);
    lv_obj_set_style_radius(b, 20, 0);
    lv_obj_set_style_pad_hor(b, 18, 0);
    lv_obj_t *l = label(b, net.ssid, F20, C_TEXT);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_size(l, 196, 24);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(label(b, net.locked ? "" : "Open", F20, C_CLOCK), LV_ALIGN_RIGHT_MID, -44, 0);
    int bars = signalBars(net.rssi);
    for (int k = 0; k < 4; k++) {
      lv_obj_t *bar = box(b, 0, 0, 6, 8 + k * 5);
      lv_obj_set_style_radius(bar, 2, 0);
      lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
      lv_obj_set_style_bg_color(bar, lv_color_hex(k < bars ? C_TEXT : 0x4A5359), 0);
      lv_obj_align(bar, LV_ALIGN_BOTTOM_RIGHT, -(3 - k) * 9, -20);
    }
  }
  if (!n) label(wifiList, "No networks found", F20, C_DIM);
}

static void openWifi(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Wi-Fi", tickWifi, openSettings);
  lv_obj_t *r = iconButton(s, 56, C_BG, C_TEXT, ICON_REDO, onRescan);
  lv_obj_align(r, LV_ALIGN_TOP_RIGHT, -14, 10);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);
  wifiStatus = label(c, "", F20, C_DIM);
  lv_obj_set_width(wifiStatus, SCREEN_W - 48);
  wifiForget = textButton(c, SCREEN_W - 48, 56, C_CARD2, C_TEXT, "Forget this network", onForget);
  wifiList = box(c, 0, 0, SCREEN_W - 48, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(wifiList, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(wifiList, 10, 0);
  label(wifiList, "Looking for networks", F20, C_DIM);
  wifiListed = false;
  if (hwWifiState() != WIFI_JOINING) hwWifiScan();
  tickWifi();
}

// ---------- Bluetooth ----------

static lv_obj_t *btStatus;

static void tickBluetooth() {
  setText(btStatus, !settings.bluetooth       ? "Off"
                    : hwBluetoothLinked()     ? "Connected. The Remote button on the second home page controls your music."
                                              : "On. In your phone's or Mac's Bluetooth settings, choose CWatch.");
}

static void onBtSwitch(lv_event_t *e) {
  settings.bluetooth = lv_obj_has_state((lv_obj_t *)lv_event_get_target(e), LV_STATE_CHECKED);
  hwBluetooth(settings.bluetooth);
  hwSaveSettings();
  tickBluetooth();
}

static void openBluetooth(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Bluetooth", tickBluetooth, openSettings);
  lv_obj_t *c = column(s, 80, SCREEN_H - 80);
  switchRow(c, "Bluetooth", settings.bluetooth, onBtSwitch);
  btStatus = label(c, "", F20, C_DIM);
  lv_obj_set_width(btStatus, SCREEN_W - 48);
  tickBluetooth();
}

// ---------- Remote ----------

static lv_obj_t *remoteStatus;

static void tickRemote() {
  setText(remoteStatus, hwBluetoothLinked() ? "Connected" : settings.bluetooth ? "Waiting for your phone or Mac" : "Turn on Bluetooth in Settings");
}

static void onRemote(lv_event_t *e) { hwRemoteKey((RemoteKey)(intptr_t)lv_event_get_user_data(e)); }

static void openRemote(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Remote", tickRemote);
  remoteStatus = centred(s, F20, C_DIM, 76);
  lv_obj_align(iconButton(s, 116, C_SET, 0x000000, ICON_PLAY, onRemote, (void *)KEY_PLAY), LV_ALIGN_CENTER, 0, 24);
  lv_obj_align(iconButton(s, 84, C_CARD, C_TEXT, ICON_PREV, onRemote, (void *)KEY_PREVIOUS), LV_ALIGN_CENTER, -118, 24);
  lv_obj_align(iconButton(s, 84, C_CARD, C_TEXT, ICON_NEXT, onRemote, (void *)KEY_NEXT), LV_ALIGN_CENTER, 118, 24);
  lv_obj_align(iconButton(s, 84, C_CARD, C_TEXT, ICON_QUIET, onRemote, (void *)KEY_QUIETER), LV_ALIGN_CENTER, -64, 142);
  lv_obj_align(iconButton(s, 84, C_CARD, C_TEXT, ICON_LOUD, onRemote, (void *)KEY_LOUDER), LV_ALIGN_CENTER, 64, 142);
  tickRemote();
}

// ---------- Home ----------

static lv_obj_t *homeTime, *homeStatus, *homeWifi, *homeNew;

static void tickHome() {
  struct tm t;
  char text[24] = "--:--";  // until the clock is set over Wi-Fi
  if (hwTime(&t)) formatHour(text, sizeof(text), t.tm_hour, t.tm_min);
  setText(homeTime, text);
  int b = hwBattery();
  if (b >= 0) snprintf(text, sizeof(text), "%d%%", b);
  else text[0] = 0;
  setText(homeStatus, text);
  show(homeNew, hwUpdateState() == UPDATE_READY);
  lv_obj_set_style_text_color(homeWifi, lv_color_hex(hwWifiState() == WIFI_JOINED ? C_TEXT : 0x555D64), 0);
}

// ---------- Steps ----------

static lv_obj_t *stepsArc, *stepsNum, *stepsCap, *stepsSub;

static void tickSteps() {
  if (!hwStepsAvailable()) {
    setText(stepsNum, "--");
    setText(stepsCap, "");
    setText(stepsSub, "No motion sensor on this board");
    lv_arc_set_value(stepsArc, 0);
    return;
  }
  int n = hwSteps(), goal = hwStepGoal();
  char t[64];
  snprintf(t, sizeof(t), "%d", n);
  setText(stepsNum, t);
  setText(stepsCap, "steps");
  lv_arc_set_value(stepsArc, goal ? (int)((long)(n < goal ? n : goal) * 1000 / goal) : 1000);
  int m = n * 72 / 100;  // a stride is roughly 0.72 m
  if (m >= 1000) snprintf(t, sizeof(t), "of %d\n%d.%02d km", goal, m / 1000, (m % 1000) / 10);
  else snprintf(t, sizeof(t), "of %d\n%d m", goal, m);
  setText(stepsSub, t);
}

static void openSteps(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Steps", tickSteps);
  stepsArc = lv_arc_create(s);
  lv_obj_set_size(stepsArc, 250, 250);
  lv_obj_align(stepsArc, LV_ALIGN_TOP_MID, 0, 80);
  lv_arc_set_rotation(stepsArc, 270);
  lv_arc_set_bg_angles(stepsArc, 0, 360);
  lv_arc_set_range(stepsArc, 0, 1000);
  lv_obj_remove_style(stepsArc, NULL, LV_PART_KNOB);
  lv_obj_remove_flag(stepsArc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(stepsArc, 18, LV_PART_MAIN);
  lv_obj_set_style_arc_width(stepsArc, 18, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(stepsArc, lv_color_hex(C_CARD), LV_PART_MAIN);
  lv_obj_set_style_arc_color(stepsArc, lv_color_hex(0xB45CF0), LV_PART_INDICATOR);
  stepsNum = label(s, "", F48, C_TEXT);
  lv_obj_align_to(stepsNum, stepsArc, LV_ALIGN_CENTER, 0, -8);
  stepsCap = label(s, "", F20, C_DIM);
  lv_obj_align_to(stepsCap, stepsArc, LV_ALIGN_CENTER, 0, 34);
  stepsSub = centred(s, F20, C_DIM, 352);
  tickSteps();
}

// ---------- Home ----------

// A round app button with its name beneath it, in a 2 x 3 grid.
static lv_obj_t *tile(lv_obj_t *page, int i, const char *name, const lv_image_dsc_t *icon, uint32_t color,
                      lv_event_cb_t cb, void *data) {
  int cx = 92 + (i % 2) * 184, top = 56 + (i / 2) * 128, dia = 104;
  lv_obj_t *b = button(page, dia, dia, color, cb, data);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(b, 240, 0);
  lv_obj_set_pos(b, cx - dia / 2, top);
  lv_obj_t *im = lv_image_create(b);
  lv_image_set_src(im, icon);
  lv_obj_set_style_image_recolor(im, lv_color_hex(0x000000), 0);
  lv_obj_set_style_image_recolor_opa(im, LV_OPA_COVER, 0);
  lv_obj_center(im);
  lv_obj_t *l = label(page, name, F20, C_TEXT);
  lv_obj_set_width(l, 180);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(l, cx - 90, top + dia + 2);
  return b;
}

// ---------- Reader ----------

static lv_obj_t *readBtn, *readStatus, *upCount;

static void leaveReader(lv_event_t *e) {
  hwSpeakStop();
  hwUploadStop();
  hwReaderLeave();
  openHome(e);
}

static void leaveBook(lv_event_t *e) {
  hwSpeakStop();
  openReader(e);  // back to the list; the card stays mounted
}

static void stopUpload(lv_event_t *e) {
  hwUploadStop();
  openReader(e);
}

static void tickBook() {
  SpeakState s = hwSpeakState();
  lv_obj_t *lbl = lv_obj_get_child(readBtn, 0);
  if (s == SPEAK_FETCHING) {
    setText(lbl, "Stop");
    setText(readStatus, "Preparing...");
  } else if (s == SPEAK_PLAYING) {
    setText(lbl, "Stop");
    char b[24];
    snprintf(b, sizeof(b), "Reading %d%%", hwSpeakProgress());
    setText(readStatus, b);
  } else if (s == SPEAK_ERROR) {
    setText(lbl, "Read aloud");
    setText(readStatus, hwSpeakProblem());
  } else {
    setText(lbl, "Read aloud");
    setText(readStatus, "");
  }
}

static void onReadAloud(lv_event_t *e) {
  (void)e;
  SpeakState s = hwSpeakState();
  if (s == SPEAK_FETCHING || s == SPEAK_PLAYING) hwSpeakStop();
  else hwSpeak(hwReaderText());
  tickBook();
}

static void openBook(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (!hwReaderLoad(i)) {
    openReader(e);
    return;
  }
  lv_obj_t *s = appScreen("Reader", tickBook, leaveBook);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72 - 76);  // space for the control bar
  lv_obj_t *t = label(c, hwReaderText(), F20, C_TEXT);
  lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(t, SCREEN_W - 48);

  readStatus = label(s, "", F20, C_DIM);
  lv_obj_align(readStatus, LV_ALIGN_BOTTOM_MID, 0, -76);
  readBtn = textButton(s, 200, 54, C_ASK, 0x000000, "Read aloud", onReadAloud);
  lv_obj_align(readBtn, LV_ALIGN_BOTTOM_MID, 0, -14);
  tickBook();
}

static void tickUpload() {
  if (!upCount) return;
  char b[36];
  int n = hwUploadCount();
  snprintf(b, sizeof(b), "%d file%s received", n, n == 1 ? "" : "s");
  setText(upCount, b);
}

static void openUpload(lv_event_t *e) {
  (void)e;
  hwUploadStart();
  lv_obj_t *s = appScreen("Upload", tickUpload, stopUpload);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);

  lv_obj_t *k = card(c, 196);
  lv_obj_set_pos(label(k, "1. On your phone, join Wi-Fi:", F20, C_DIM), 0, 10);
  lv_obj_set_pos(label(k, hwUploadSsid(), F28, C_WIFI), 0, 36);
  char pw[40];
  snprintf(pw, sizeof(pw), "Password: %s", hwUploadPass());
  lv_obj_set_pos(label(k, pw, F20, C_DIM), 0, 78);
  lv_obj_set_pos(label(k, "2. Open this address:", F20, C_DIM), 0, 118);
  lv_obj_set_pos(label(k, hwUploadUrl(), F28, C_WIFI), 0, 144);

  lv_obj_t *h = card(c, 86);
  lv_obj_t *tip = label(h, "Pick a .txt file to send. It shows up in your Reader list.", F20, C_TEXT);
  lv_label_set_long_mode(tip, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(tip, SCREEN_W - 48 - 36);
  lv_obj_set_pos(tip, 0, 12);

  upCount = label(c, "", F20, C_DIM);
  textButton(c, SCREEN_W - 48, 54, C_BAD, 0xFFFFFF, "Turn off hotspot", stopUpload);
  tickUpload();
}

static void openReader(lv_event_t *e) {
  (void)e;
  int n = hwReaderEnter();
  upCount = nullptr;
  readBtn = nullptr;
  lv_obj_t *s = appScreen("Reader", nullptr, leaveReader);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);

  if (n < 0) {  // no card at all
    lv_obj_t *msg = label(c, hwReaderProblem(), F20, C_DIM);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(msg, SCREEN_W - 48);
    return;
  }

  textButton(c, SCREEN_W - 48, 54, C_WIFI, 0x000000, "Upload files", openUpload);

  if (n == 0) {
    lv_obj_t *msg = label(c, hwReaderProblem(), F20, C_DIM);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(msg, SCREEN_W - 48);
    return;
  }
  for (int i = 0; i < n; i++) {
    char nm[40];
    hwReaderName(i, nm, sizeof(nm));
    lv_obj_t *row = button(c, SCREEN_W - 48, 60, C_CARD, openBook, (void *)(intptr_t)i);
    lv_obj_set_style_radius(row, 16, 0);
    lv_obj_t *nmL = label(row, nm, F20, C_TEXT);
    lv_label_set_long_mode(nmL, LV_LABEL_LONG_DOT);
    lv_obj_set_width(nmL, SCREEN_W - 48 - 100);
    lv_obj_align(nmL, LV_ALIGN_LEFT_MID, 14, 0);
    char sz[16];
    snprintf(sz, sizeof(sz), "%ld KB", hwReaderBytes(i) / 1024);
    lv_obj_align(label(row, sz, F20, C_DIM), LV_ALIGN_RIGHT_MID, -14, 0);
  }
}

// ---------- Files (SD card browser) ----------

static bool filesActive = false;

static bool isTextName(const char *n) {
  const char *dot = strrchr(n, '.');
  if (!dot) return false;
  static const char *ok[] = {".txt", ".md", ".csv", ".log", ".json", ".ini", ".cfg",
                             ".html", ".htm", ".xml", ".c", ".h", ".cpp", ".py", ".sh", nullptr};
  for (int i = 0; ok[i]; i++)
    if (strcasecmp(dot, ok[i]) == 0) return true;
  return false;
}

static void sizeText(long bytes, char *out, int n) {
  if (bytes >= 1024 * 1024) snprintf(out, n, "%ld MB", bytes / (1024 * 1024));
  else if (bytes >= 1024) snprintf(out, n, "%ld KB", bytes / 1024);
  else snprintf(out, n, "%ld B", bytes);
}

static void leaveFiles(lv_event_t *e) {
  filesActive = false;
  hwFilesLeave();
  openHome(e);
}

static void filesBack(lv_event_t *e) {
  if (hwFilesPath()[0]) {
    hwFilesUp();
    openFiles(e);
  } else {
    leaveFiles(e);
  }
}

static void openFileView(const char *name) {
  if (!hwFilesOpenText(name)) {
    openFiles(nullptr);
    return;
  }
  lv_obj_t *s = appScreen("File", nullptr, openFiles);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);
  lv_obj_t *ttl = label(c, hwFilesTitle(), F20, C_DIM);
  lv_label_set_long_mode(ttl, LV_LABEL_LONG_DOT);
  lv_obj_set_width(ttl, SCREEN_W - 48);
  lv_obj_t *t = label(c, hwFilesText(), F20, C_TEXT);
  lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(t, SCREEN_W - 48);
}

static void onFilesTap(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  char name[40];
  bool isDir;
  long sz;
  if (!hwFilesItem(i, name, sizeof(name), &isDir, &sz)) return;
  if (isDir) {
    hwFilesDown(name);
    openFiles(e);
  } else if (isTextName(name)) {
    openFileView(name);
  }
}

static void openFiles(lv_event_t *e) {
  (void)e;
  int n = filesActive ? hwFilesScan() : hwFilesEnter();
  filesActive = true;
  const char *path = hwFilesPath();
  lv_obj_t *s = appScreen(path[0] ? path : "Files", nullptr, filesBack);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);

  if (n < 0) {
    filesActive = false;
    lv_obj_t *msg = label(c, hwFilesProblem(), F20, C_DIM);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(msg, SCREEN_W - 48);
    return;
  }
  if (n == 0) {
    lv_obj_t *msg = label(c, "This folder is empty.", F20, C_DIM);
    lv_obj_set_width(msg, SCREEN_W - 48);
    return;
  }
  for (int i = 0; i < n; i++) {
    char name[40];
    bool isDir;
    long sz;
    hwFilesItem(i, name, sizeof(name), &isDir, &sz);
    lv_obj_t *row = button(c, SCREEN_W - 48, 56, C_CARD, onFilesTap, (void *)(intptr_t)i);
    lv_obj_set_style_radius(row, 14, 0);
    lv_obj_t *nmL = label(row, name, F20, isDir ? C_WIFI : C_TEXT);
    lv_label_set_long_mode(nmL, LV_LABEL_LONG_DOT);
    lv_obj_set_width(nmL, SCREEN_W - 48 - 96);
    lv_obj_align(nmL, LV_ALIGN_LEFT_MID, 14, 0);
    char right[16];
    if (isDir) snprintf(right, sizeof(right), ">");
    else sizeText(sz, right, sizeof(right));
    lv_obj_align(label(row, right, F20, C_DIM), LV_ALIGN_RIGHT_MID, -14, 0);
  }
}

// ---------- Music (coming soon) ----------

static void openMusic(lv_event_t *e) {
  (void)e;
  lv_obj_t *s = appScreen("Music", nullptr, openHome);
  lv_obj_t *c = column(s, 72, SCREEN_H - 72);
  lv_obj_t *k = card(c, 170);
  lv_obj_t *m = label(k,
      "Music player is on the way. You'll send songs to the watch the same way "
      "as books -- over the 192.168.8.8 hotspot -- and play them here.",
      F20, C_TEXT);
  lv_label_set_long_mode(m, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(m, SCREEN_W - 48 - 36);
  lv_obj_set_pos(m, 0, 12);
}

static lv_obj_t *homeDots[2];

static void paintDots(int active) {
  for (int i = 0; i < 2; i++)
    lv_obj_set_style_bg_opa(homeDots[i], i == active ? LV_OPA_COVER : LV_OPA_40, 0);
}

static void onHomeScroll(lv_event_t *e) {
  lv_obj_t *pager = (lv_obj_t *)lv_event_get_target(e);
  paintDots(lv_obj_get_scroll_x(pager) > SCREEN_W / 2 ? 1 : 0);
}

// A full-width page inside the horizontal pager.
static lv_obj_t *homePage(lv_obj_t *pager) {
  lv_obj_t *p = box(pager, 0, 0, SCREEN_W, SCREEN_H);
  lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
  return p;
}

static void openHome(lv_event_t *e) {
  (void)e;
  nextDim = 0;  // home shows the starfield at full brightness
  lv_obj_t *s = newScreen(tickHome);

  // Two pages side by side; swipe left and right between them. The starfield
  // and the status bar stay put because they are not inside the pager.
  lv_obj_t *pager = box(s, 0, 0, SCREEN_W, SCREEN_H);
  lv_obj_add_flag(pager, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(pager, LV_DIR_HOR);
  lv_obj_set_scroll_snap_x(pager, LV_SCROLL_SNAP_CENTER);
  lv_obj_set_scrollbar_mode(pager, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_flex_flow(pager, LV_FLEX_FLOW_ROW);
  lv_obj_add_event_cb(pager, onHomeScroll, LV_EVENT_SCROLL_END, NULL);

  lv_obj_t *p1 = homePage(pager);
  tile(p1, 0, "Ask AI", &icon_ask, C_ASK, openAsk, (void *)1);
  tile(p1, 1, "Clock", &icon_clock, C_CLOCK, openClockAt, (void *)0);
  tile(p1, 2, "Wi-Fi check", &icon_wifi, C_WIFI, openCheck, NULL);
  tile(p1, 3, "Steps", &icon_steps, 0xB45CF0, openSteps, NULL);
  lv_obj_t *set = tile(p1, 4, "Settings", &icon_settings, C_SET, openSettings, NULL);
  tile(p1, 5, "Remote", &icon_remote, 0xFF7AB0, openRemote, NULL);

  lv_obj_t *p2 = homePage(pager);
  tile(p2, 0, "Reader", &icon_reader, 0x2DD4BF, openReader, NULL);
  tile(p2, 1, "Music", &icon_music, 0xFF8A3D, openMusic, NULL);
  tile(p2, 2, "Files", &icon_files, 0x6B8AFF, openFiles, NULL);

  homeNew = box(s, 0, 0, 18, 18);  // a dot on Settings when an update is ready
  lv_obj_set_style_radius(homeNew, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(homeNew, lv_color_hex(C_TEXT), 0);
  lv_obj_set_style_bg_opa(homeNew, LV_OPA_COVER, 0);
  lv_obj_align_to(homeNew, set, LV_ALIGN_TOP_RIGHT, 2, -2);

  // Page dots, centred at the bottom.
  for (int i = 0; i < 2; i++) {
    homeDots[i] = box(s, 0, 0, 10, 10);
    lv_obj_set_style_radius(homeDots[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(homeDots[i], lv_color_hex(C_TEXT), 0);
    lv_obj_align(homeDots[i], LV_ALIGN_BOTTOM_MID, i == 0 ? -10 : 10, -12);
  }
  paintDots(0);

  homeTime = label(s, "", F28, C_TEXT);
  lv_obj_align(homeTime, LV_ALIGN_TOP_LEFT, 20, 18);
  homeStatus = label(s, "", F20, C_DIM);
  lv_obj_align(homeStatus, LV_ALIGN_TOP_RIGHT, -20, 23);
  homeWifi = label(s, ICON_WIFI, &font_icons_small, C_TEXT);
  lv_obj_align(homeWifi, LV_ALIGN_TOP_RIGHT, -82, 18);
  tickHome();
}

// ---------- Entry points ----------

static void onTick(lv_timer_t *t) {
  (void)t;
  tickAlarms();
  if (screenTick) screenTick();
}

void uiBegin() {
  openHome(nullptr);
  lv_timer_create(onTick, 100, NULL);
}

// The BOOT button: ask a question from anywhere.
void uiAskButton() {
  if (ringing) {
    onRingStop(nullptr);
    return;
  }
  AskState s = hwAskState();
  if (s == ASK_LISTENING) {
    hwAskFinish();
    return;
  }
  if (screenTick != tickAsk) openAsk(nullptr);
  if (askBusy() || s == ASK_CONFIRM) return;
  if (!askProblem()) hwAskListen();
  tickAsk();
}

bool uiKeepAwake() {
  AskState s = hwAskState();
  bool counting = clockArc || watchOn;
  return ringing || s == ASK_LISTENING || askBusy() || hwCheckRunning() || hwScanRunning() || hwUpdateState() == UPDATE_INSTALLING || (counting && (screenTick == tickTimerTab || screenTick == tickStopwatch));
}
