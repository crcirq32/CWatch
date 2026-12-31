// Draws every watch screen on a computer and saves it as an image, using the
// real interface code with made-up readings. See README.md for how to run it.
#include <lvgl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../../firmware/pocket_panel/hw.h"
#include "../../firmware/pocket_panel/ui.h"

// ---- Pretend watch
Settings settings;
static WifiState wifi = WIFI_JOINED;
static AskState ask = ASK_IDLE;
static bool haveKey = true, chime = false, linked = false, timeKnown = true;
static int checkSeen = 0, battery = 86, saves = 0;
static struct tm fake = {};
static uint32_t askVer = 1;
static std::string Q, A, joinedWith;

void hwSaveSettings() { saves++; }
void hwApplyDisplay() {}
void hwSetVolume(int) {}
bool hwTime(struct tm *t) { *t = fake; return timeKnown; }
int hwBattery() { return battery; }
bool hwCharging() { return true; }
void hwChime(bool on) { chime = on; }
const char *hwBoardName() { return "V2 / CO5300"; }
WifiState hwWifiState() { return wifi; }
const char *hwWifiName() { return "Home network"; }
const char *hwWifiAddress() { return "192.168.1.42"; }
int hwRssi() { return -58; }
void hwWifiScan() {}
int hwWifiScanCount() { return 4; }
bool hwWifiScanItem(int i, WifiNet *o) {
  static const WifiNet n[] = {{"Home network", -52, true}, {"A very long network name 5G", -66, true}, {"Cafe guest", -72, false}, {"Printer", -84, true}};
  if (i > 3) return false;
  *o = n[i];
  return true;
}
void hwWifiJoin(const char *s, const char *p) { joinedWith = std::string(s) + "/" + p; wifi = WIFI_JOINING; }
void hwWifiForget() { wifi = WIFI_NONE; }
void hwCheckStart() { checkSeen = 0; }
bool hwCheckRunning() { return checkSeen < 8; }
bool hwCheckRow(int i, CheckRow *o) {
  static const CheckRow r[] = {{"Signal", "-58 dBm, strong", CHECK_GOOD}, {"Security", "WPA2. Good; WPA3 is better.", CHECK_GOOD},
    {"Channel", "6, shared with 5 other networks", CHECK_WARN}, {"Router", "4 ms, no replies lost", CHECK_GOOD},
    {"Internet", "18 ms, 10% of replies lost", CHECK_WARN}, {"Name lookup", "31 ms", CHECK_GOOD},
    {"Web access", "Open, no login page", CHECK_GOOD}, {"Copycats", "None using this name", CHECK_GOOD}};
  if (i > checkSeen || i > 7) return false;
  *o = r[i];
  if (i == checkSeen) { o->level = CHECK_WAIT; strcpy(o->detail, "Checking"); }
  return true;
}
AskState hwAskState() { return ask; }
bool hwAskHasKey() { return haveKey; }
void hwAskListen() { ask = ASK_LISTENING; Q = A = ""; askVer++; }
void hwAskFinish() { ask = ASK_HEARING; }
void hwAskText(const char *q) { Q = q; A = ""; ask = ASK_THINKING; askVer++; }
void hwAskCancel() { if (ask != ASK_DONE) ask = ASK_IDLE; }
void hwAskSendRequest() { ask = ASK_THINKING; }
void hwAskNewChat() { ask = ASK_IDLE; Q = A = ""; askVer++; }
int hwAskLevel() { return 60; }
bool hwAskRead(uint32_t *v, char *q, int qn, char *a, int an) {
  if (*v == askVer) return false;
  *v = askVer;
  snprintf(q, qn, "%s", Q.c_str());
  snprintf(a, an, "%s", A.c_str());
  return true;
}
static UpdateState upd = UPDATE_CURRENT;
UpdateState hwUpdateState() { return upd; }
int hwUpdateProgress() { return 42; }
int hwUpdateBuild() { return 12; }
int hwThisBuild() { return 11; }
const char *hwUpdateProblem() { return "The download stopped early. Your watch is unchanged. Try again."; }
void hwUpdateCheck() { upd = UPDATE_CHECKING; }
void hwUpdateInstall() { upd = UPDATE_INSTALLING; }
static int scanFound = 0;
static bool scanning = false;
static std::string scanned;
static const OpenPort open_[] = {{22, "SSH", ""}, {23, "Telnet", "Unencrypted remote control. Turn it off."}, {53, "DNS", ""}, {80, "Web", ""}, {445, "File sharing", "Check that it needs a password"}};
const char *hwRouterAddress() { return "192.168.1.1"; }
const char *hwScanStart(const char *a) {
  if (strncmp(a, "192.168.1.", 10)) return "Only devices on your own Wi-Fi network can be scanned.";
  scanned = a; scanning = true; scanFound = 0;
  return nullptr;
}
bool hwScanRunning() { return scanning; }
int hwScanProgress() { return scanning ? 60 : 100; }
int hwScanTotal() { return 46; }
bool hwScanAnswered() { return true; }
int hwScanCount() { return scanFound; }
bool hwScanItem(int i, OpenPort *o) { if (i >= scanFound) return false; *o = open_[i]; return true; }
bool hwStepsAvailable() { return true; }
int hwSteps() { return 5234; }
int hwStepGoal() { return 8000; }
void stepsBegin() {}
void stepsLoop() {}
const char *hwMirrorUrl() { return "http://192.168.1.42/"; }
// Reader (pretend books on the card)
static const char *bookNames[] = {"Welcome.txt", "The Odyssey.txt", "Notes.txt"};
static const char *bookBody =
    "Sing to me of the man, Muse, the man of twists and turns driven time and "
    "again off course.\n\nThis sample book is shown in the simulator so the "
    "reader screen can be drawn and checked.";
static int sBook = -1;
int hwReaderEnter() { return 3; }
void hwReaderLeave() {}
int hwReaderCount() { return 3; }
bool hwReaderName(int i, char *o, int n) { if (i < 0 || i > 2) return false; snprintf(o, n, "%s", bookNames[i]); return true; }
long hwReaderBytes(int i) { return (long)(i + 1) * 12 * 1024; }
bool hwReaderLoad(int i) { sBook = i; return true; }
void hwReaderUnload() { sBook = -1; }
const char *hwReaderText() { return bookBody; }
const char *hwReaderTitle() { return sBook >= 0 ? bookNames[sBook] : ""; }
const char *hwReaderProblem() { return "No .txt files yet. Tap Upload to add some."; }
void hwUploadStart() {}
void hwUploadStop() {}
bool hwUploadActive() { return true; }
const char *hwUploadSsid() { return "CWatch-Reader"; }
const char *hwUploadPass() { return "readbooks"; }
const char *hwUploadUrl() { return "http://192.168.8.8/"; }
int hwUploadCount() { return 0; }
static SpeakState sSpeak = SPEAK_IDLE;
void hwSpeak(const char *) { sSpeak = SPEAK_PLAYING; }
void hwSpeakStop() { sSpeak = SPEAK_IDLE; }
SpeakState hwSpeakState() { return sSpeak; }
int hwSpeakProgress() { return 42; }
const char *hwSpeakProblem() { return ""; }
// Files browser (pretend SD tree)
struct FEnt { const char *name; bool dir; long size; };
static std::string fdir = "";
static std::vector<FEnt> flist;
static void frescan() {
  flist.clear();
  if (fdir.empty()) flist = {{"Books", true, 0}, {"DCIM", true, 0}, {"capture.pcap", false, 3200000}, {"readme.txt", false, 1024}};
  else if (fdir == "Books") flist = {{"Welcome.txt", false, 12288}, {"The Odyssey.txt", false, 24576}, {"Notes.txt", false, 36864}};
}
int hwFilesEnter() { fdir = ""; frescan(); return flist.size(); }
int hwFilesScan() { frescan(); return flist.size(); }
void hwFilesLeave() {}
int hwFilesCount() { return flist.size(); }
bool hwFilesItem(int i, char *n, int sz, bool *d, long *s) {
  if (i < 0 || i >= (int)flist.size()) return false;
  snprintf(n, sz, "%s", flist[i].name); if (d) *d = flist[i].dir; if (s) *s = flist[i].size; return true;
}
const char *hwFilesPath() { return fdir.c_str(); }
bool hwFilesDown(const char *n) { fdir = n; frescan(); return true; }
bool hwFilesUp() { if (fdir.empty()) return false; fdir = ""; frescan(); return true; }
bool hwFilesOpenText(const char *) { return true; }
const char *hwFilesText() { return "This is a text file stored on the SD card, shown by the Files viewer in the simulator."; }
long hwFilesTextLen() { return 84; }
const char *hwFilesTitle() { return "Welcome.txt"; }
void hwFilesCloseText() {}
const char *hwFilesProblem() { return "No SD card. Put one in and open Files again."; }
static CardState cardIs = CARD_UNREADABLE;
static int formats = 0;
static bool capturing = false;
static CaptureKind capturedKind;
CardState hwCardState() { return cardIs; }
int hwCardSizeMb() { return 30436; }
int hwCardFreeMb() { return 29800; }
void hwCardCheck() {}
void hwCardFormat() { formats++; cardIs = CARD_READY; }
const char *hwCaptureStart(CaptureKind k) { capturing = true; capturedKind = k; return nullptr; }
void hwCaptureStop() { capturing = false; }
bool hwCaptureRunning() { return capturing; }
int hwCapturePackets() { return 4821; }
int hwCaptureMissed() { return 0; }
int hwCaptureKb() { return 3277; }
int hwCaptureSeconds() { return 74; }
const char *hwCaptureFile() { return "watch-20261230-224807.pcap"; }
const char *hwCaptureProblem() { return nullptr; }
void hwBluetooth(bool on) { linked = on; }
bool hwBluetoothLinked() { return linked; }
void hwRemoteKey(RemoteKey) {}

// ---- Pretend panel and finger
static uint32_t ms = 0;
static uint16_t frame[SCREEN_W * SCREEN_H];
static lv_point_t finger;
static bool down = false;
static int failures = 0;

static void run(uint32_t t) {
  for (uint32_t end = ms + t; ms < end; ms += 5) lv_timer_handler();
}
static void tap(int x, int y) {
  finger = {x, y};
  down = true;
  run(60);
  down = false;
  run(250);
}
static void swipe(int x0, int x1, int y) {
  down = true;
  for (int i = 0; i <= 10; i++) { finger = {x0 + (x1 - x0) * i / 10, y}; run(15); }
  down = false;
  run(700);
}
static void shot(const char *name) {
  run(150);
  std::string path = std::string("shots/") + name + ".ppm";
  FILE *f = fopen(path.c_str(), "wb");
  fprintf(f, "P6 %d %d 255\n", SCREEN_W, SCREEN_H);
  for (uint16_t c : frame) {
    uint8_t p[3] = {(uint8_t)((c >> 11) * 255 / 31), (uint8_t)((c >> 5 & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31)};
    fwrite(p, 1, 3, f);
  }
  fclose(f);
}
static void expect(bool ok, const char *what) {
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  failures += !ok;
}
// Presses whatever shows this text, scrolling to it first.
static lv_obj_t *findText(lv_obj_t *o, const char *text) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return NULL;
  if (lv_obj_check_type(o, &lv_label_class) && !strcmp(lv_label_get_text(o), text)) return o;
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *f = findText(lv_obj_get_child(o, i), text)) return f;
  return NULL;
}
static bool press(const char *text) {
  lv_obj_t *o = findText(lv_screen_active(), text);
  if (!o) { printf("FAIL  nothing says \"%s\"\n", text); failures++; return false; }
  lv_obj_scroll_to_view_recursive(o, LV_ANIM_OFF);
  run(50);
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2);
  return true;
}
static lv_obj_t *findClass(lv_obj_t *o, const lv_obj_class_t *cls) {
  if (lv_obj_check_type(o, cls)) return o;
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *f = findClass(lv_obj_get_child(o, i), cls)) return f;
  return NULL;
}
static void type(const char *text) {
  lv_obj_t *ta = findClass(lv_screen_active(), &lv_textarea_class);
  if (!ta) { expect(false, "a textarea is open"); return; }
  lv_textarea_set_text(ta, text);
  press("Enter");
}
static void back() { tap(42, 38); }
// Taps a home tile by its label; the round button sits just above the text.
static void tapSwitch(const char *name) {  // taps a switch at the right of its label
  lv_obj_t *l = findText(lv_screen_active(), name);
  if (!l) { expect(false, name); return; }
  lv_obj_scroll_to_view_recursive(l, LV_ANIM_OFF);
  run(50);
  lv_area_t a;
  lv_obj_get_coords(l, &a);
  tap(300, (a.y1 + a.y2) / 2);
}
static void tapTile(const char *name) {
  lv_obj_t *l = findText(lv_screen_active(), name);
  if (!l) { expect(false, name); return; }
  lv_obj_scroll_to_view_recursive(l, LV_ANIM_OFF);
  run(50);
  lv_area_t a;
  lv_obj_get_coords(l, &a);
  tap((a.x1 + a.x2) / 2, a.y1 - 54);
}

int main() {
  lv_init();
  lv_tick_set_cb([]() { return ms; });
  lv_display_t *d = lv_display_create(SCREEN_W, SCREEN_H);
  static uint16_t buf[SCREEN_W * 40];
  lv_display_set_buffers(d, buf, NULL, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(d, [](lv_display_t *disp, const lv_area_t *a, uint8_t *px) {
    uint16_t *p = (uint16_t *)px;
    for (int y = a->y1; y <= a->y2; y++)
      for (int x = a->x1; x <= a->x2; x++) frame[y * SCREEN_W + x] = *p++;
    lv_display_flush_ready(disp);
  });
  lv_indev_t *in = lv_indev_create();
  lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(in, [](lv_indev_t *, lv_indev_data_t *data) {
    data->point = finger;
    data->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  });
  fake.tm_year = 126; fake.tm_mon = 11; fake.tm_mday = 30; fake.tm_wday = 3; fake.tm_yday = 363;
  fake.tm_hour = 22; fake.tm_min = 48; fake.tm_sec = 7;

  uiBegin();
  shot("01-home");
  tap(276, 236); shot("01b-steps"); back();   // Steps tile
  tap(276, 364); shot("01c-remote"); back();  // Remote tile
  swipe(300, 60, 224); shot("01d-home2");      // swipe to the second page (Reader, Music)
  tapTile("Reader"); shot("41-reader");
  press("The Odyssey.txt"); shot("42-book");
  press("Read aloud"); shot("43-reading");
  back();                                      // leave the book, back to the list
  press("Upload files"); shot("44-upload");
  back(); back();                              // stop the hotspot, then home
  swipe(300, 60, 224); tapTile("Files"); shot("45-files");
  press("Books"); shot("46-files-books");
  press("Welcome.txt"); shot("47-file-view");
  back(); back(); back();                      // file view -> Books -> root -> home

  // Ask
  tap(92, 108);
  expect(ask == ASK_LISTENING, "opening Ask starts listening");
  shot("04-ask-listening");
  tap(184, 390);
  expect(ask == ASK_HEARING, "tapping the microphone sends the question");
  shot("05-ask-hearing");
  Q = "Why is the sky blue, and why isn't it violet?";
  ask = ASK_THINKING; askVer++;
  shot("06-ask-thinking");
  A = "Air molecules scatter short wavelengths far more than long ones. Rayleigh scattering goes as 1/λ⁴, so violet light at 400 nm "
      "scatters about 9 times more than red at 700 nm.\n\nThe sky isn't violet for three reasons:\n• The Sun emits less violet than blue.\n"
      "• Ozone and the upper air absorb some of it.\n• Your eyes' blue cones respond far more strongly near 450 nm.\n\n"
      "For the maths: I ∝ (1 + cos²θ)/λ⁴, and √2 ≈ 1.414, ∫x² dx = x³/3, ΔE = ħω, ∑ ≥ ±∞ → Schrödinger.";
  ask = ASK_DONE; askVer++;
  shot("07-ask-answer");
  finger = {184, 300}; down = true;
  for (int y = 300; y > 120; y -= 15) { finger.y = y; run(15); }
  down = false; run(500);
  shot("08-ask-scrolled");
  tap(66, 394);
  shot("09-ask-keyboard");
  type("What is entropy?");
  run(100);
  expect(ask == ASK_THINKING && Q == "What is entropy?", "typed question is sent");
  ask = ASK_ERROR; A = "Groq refused the key. Check it with Set up watch."; askVer++;
  shot("10-ask-error");
  Q = "Add a tip calculator to my watch."; A = "Add a Tip calculator app to the second home page. It lets you type a bill amount, choose 15, 18 or 20 percent, and shows the tip and the total.";
  ask = ASK_CONFIRM; askVer++;
  shot("10b-confirm");
  tap(270, 394); expect(ask == ASK_IDLE, "a request can be turned down");
  ask = ASK_CONFIRM; askVer++; run(150);
  uiAskButton(); expect(ask == ASK_CONFIRM, "the BOOT button never approves a request");
  tap(100, 394); expect(ask == ASK_THINKING, "Send approves it");
  haveKey = false; ask = ASK_IDLE; hwAskNewChat(); shot("11-ask-no-key"); haveKey = true;
  wifi = WIFI_NONE; shot("12-ask-no-wifi"); wifi = WIFI_JOINED;
  back();

  // Clock
  tap(276, 108); shot("13-clock");
  timeKnown = false; shot("14-clock-unset"); timeKnown = true;
  tap(145, 397); tap(300, 308);
  expect(settings.alarmOn, "alarm switches on");
  shot("15-alarm");
  fake.tm_hour = settings.alarmHour; fake.tm_min = settings.alarmMinute; run(300);
  expect(chime, "alarm rings");
  shot("16-alarm-ringing");
  tap(184, 380); expect(!chime, "snooze silences it");
  run(9 * 60000 + 500); expect(chime, "snooze rings again after 9 minutes");
  tap(184, 284); expect(!chime, "stop silences it");
  run(1000); expect(!chime, "and it stays silent");
  tap(300, 308); tap(300, 308); run(1000);
  expect(settings.alarmOn && !chime, "alarm switched on during its own minute waits a day");
  tap(223, 397); shot("17-timer-set");
  tap(184, 312); run(61000); shot("18-timer-running");
  tap(100, 312); run(5000); shot("19-timer-paused");
  back(); run(1000);
  expect(!chime, "paused timer does not ring");
  tap(276, 108); tap(223, 397); tap(100, 312); run(240000);
  expect(chime, "timer rings after it resumes");
  shot("20-timer-done");
  tap(184, 346); expect(!chime, "timer stops");
  tap(301, 397); tap(100, 312); run(3400); tap(268, 312); run(2000); tap(268, 312); shot("21-stopwatch");
  back();

  // Wi-Fi check
  tap(92, 236); checkSeen = 3; shot("22-check-running");
  checkSeen = 8; shot("23-check-done");
  finger = {184, 400}; down = true;
  for (int y = 400; y > 60; y -= 20) { finger.y = y; run(15); }
  down = false; run(800); shot("24-check-scrolled");
  back();

  // Settings
  tap(92, 364); shot("25-settings");
  tapSwitch("Black and white"); expect(settings.mono, "black and white switches on"); tapSwitch("Black and white");
  finger = {20, 400}; down = true;
  for (int y = 400; y > 60; y -= 20) { finger.y = y; run(15); }
  down = false; run(800); shot("26-settings-scrolled");
  press("Wi-Fi"); shot("27-wifi");
  tap(120, 250); shot("28-password");
  back(); shot("29-wifi-after-back"); back();
  wifi = WIFI_FAILED; run(200); tap(92, 364);
  back(); back();
  wifi = WIFI_JOINED;
  for (int i = 0; i < 3; i++) back();
  upd = UPDATE_READY; shot("29b-home-update");
  tap(92, 364);
  press("Update"); shot("29d-update-ready");
  tap(184, 374); expect(upd == UPDATE_INSTALLING, "Install starts the update"); shot("29e-update-installing");
  upd = UPDATE_FAILED; shot("29f-update-failed"); upd = UPDATE_CURRENT;
  back();
  press("Developer"); run(9000); shot("31-developer");
  press("Phone mirror"); shot("31b-mirror"); back();
  press("Port scanner"); shot("32-scanner");
  press("Scan"); expect(scanned == "192.168.1.1", "scans the router by default");
  scanFound = 2; shot("33-scanning");
  scanFound = 5; scanning = false; shot("34-scan-done");
  press("Ask AI about this");
  expect(ask == ASK_THINKING && Q.find("23 Telnet") != std::string::npos && Q.find("secure first?") != std::string::npos, "the AI gets the results");
  shot("35-scan-ask");
  ask = ASK_IDLE; run(100); back();
  tap(92, 364); press("Developer"); press("Port scanner"); press("192.168.1.1"); shot("36-address");
  type("8.8.8.8"); press("Scan"); shot("37-scan-refused");
  expect(scanned == "192.168.1.1", "an outside address is refused");
  back();
  press("Packet capture"); shot("40-capture");
  press("SD card"); shot("41-card-unreadable");
  press("Format card"); expect(formats == 0, "formatting asks first"); shot("42-card-confirm");
  press("Keep it"); expect(formats == 0, "and can be turned down");
  press("Format card"); press("Erase and format"); expect(formats == 1, "then formats"); shot("43-card-ready");
  back();
  press("Network"); shot("44-capture-network");
  press("Start"); expect(capturing && capturedKind == CAPTURE_NETWORK, "capture starts"); shot("45-capturing");
  back(); run(1200); shot("46-developer-capturing");
  press("Packet capture"); press("Stop"); expect(!capturing, "capture stops"); shot("47-captured");
  back(); press("Port scanner");
  for (int i = 0; i < 4; i++) back();
  uiAskButton(); run(100);
  expect(ask == ASK_LISTENING, "BOOT button listens");
  uiAskButton();
  expect(ask == ASK_HEARING, "BOOT button again sends it");
  shot("30-end");
  // Open and close everything many times to catch crashes and stale pointers.
  ask = ASK_IDLE; run(100); back();
  srand(7);
  for (int i = 0; i < 4000; i++) {
    if (rand() % 6 == 0) swipe(rand() % SCREEN_W, rand() % SCREEN_W, rand() % SCREEN_H);
    else tap(rand() % SCREEN_W, rand() % SCREEN_H);
    if (rand() % 9 == 0) { ask = (AskState)(rand() % 8); askVer++; }
    if (rand() % 20 == 0) back();
    if (rand() % 25 == 0) uiAskButton();
    if (rand() % 25 == 0) upd = (UpdateState)(rand() % 7);
    if (rand() % 25 == 0) cardIs = (CardState)(rand() % 7);
    if (rand() % 30 == 0) wifi = (WifiState)(rand() % 4);
  }
  expect(true, "4,000 random touches without a crash");
  return failures != 0;
}
