// What the interface needs from the watch. The .cpp files next to this one
// implement it on the real board; tests/sim implements it on a computer.
#pragma once
#include <stdint.h>
#include <time.h>

#define SCREEN_W 368
#define SCREEN_H 448

// ---- Saved settings
struct Settings {
  int brightness = 80;    // 10 to 100
  int saturation = 100;   // 0 to 200, 100 is unchanged
  bool mono = false;      // black and white
  bool bluetooth = false;
  bool alarmOn = false;
  int alarmHour = 7;      // 0 to 23
  int alarmMinute = 0;
  int volume = 90;        // speaker volume, 0 to 100
};
extern Settings settings;
void hwSaveSettings();
void hwApplyDisplay();  // brightness, saturation and black and white
void hwSetVolume(int v);  // speaker volume, 0 to 100

// ---- Time, battery, sound
bool hwTime(struct tm *out);  // false until the time is known
int hwBattery();              // percent, or -1 with no battery
bool hwCharging();
void hwChime(bool on);        // repeating beeps for the alarm and timer
const char *hwBoardName();

// ---- Wi-Fi
enum WifiState { WIFI_NONE, WIFI_JOINING, WIFI_JOINED, WIFI_FAILED };
struct WifiNet {
  char ssid[33];
  int rssi;
  bool locked;
};
WifiState hwWifiState();
const char *hwWifiName();
const char *hwWifiAddress();
int hwRssi();
void hwWifiScan();
int hwWifiScanCount();  // -1 while scanning
bool hwWifiScanItem(int i, WifiNet *out);
void hwWifiJoin(const char *ssid, const char *password);
void hwWifiForget();

// ---- Wi-Fi check
enum CheckLevel { CHECK_WAIT, CHECK_GOOD, CHECK_WARN, CHECK_BAD };
struct CheckRow {
  char name[16];
  char detail[72];
  CheckLevel level;
};
#define CHECK_ROWS 8
void hwCheckStart();
bool hwCheckRunning();
bool hwCheckRow(int i, CheckRow *out);  // a safe copy

// ---- Port scanner (Settings > Developer)
struct OpenPort {
  int port;
  char name[16];
  char note[56];  // empty when there is nothing to worry about
};
const char *hwRouterAddress();
// Starts a scan. Returns a problem to show, or null. Only devices on the joined
// network are allowed.
const char *hwScanStart(const char *address);
bool hwScanRunning();
int hwScanProgress();   // percent
int hwScanTotal();      // how many ports a scan tries
bool hwScanAnswered();  // the device replied, even if only to say "closed"
int hwScanCount();
bool hwScanItem(int i, OpenPort *out);

// ---- Steps (the Steps app)
bool hwStepsAvailable();  // false if there is no motion sensor
int hwSteps();            // today's step count
int hwStepGoal();

// ---- SD card (Settings > Developer > Packet capture)
enum CardState { CARD_UNKNOWN, CARD_CHECKING, CARD_READY, CARD_MISSING, CARD_UNREADABLE, CARD_FORMATTING, CARD_FAILED };
CardState hwCardState();
int hwCardSizeMb();
int hwCardFreeMb();
void hwCardCheck();
void hwCardFormat();  // erases the card. Call only after the person confirms.

// ---- Packet capture
enum CaptureKind {
  CAPTURE_WATCH,    // complete packets to and from this watch
  CAPTURE_NETWORK,  // the joined access point's radio traffic, addresses only
};
const char *hwCaptureStart(CaptureKind kind);  // a problem to show, or null
void hwCaptureStop();
bool hwCaptureRunning();
int hwCapturePackets();
int hwCaptureMissed();
int hwCaptureKb();
int hwCaptureSeconds();
const char *hwCaptureFile();
const char *hwCaptureProblem();  // why it stopped by itself, or null

// ---- Ask
enum AskState { ASK_IDLE, ASK_LISTENING, ASK_HEARING, ASK_THINKING, ASK_ANSWERING, ASK_DONE, ASK_ERROR, ASK_CONFIRM };
// ASK_CONFIRM: the answer text is a feature request waiting for a yes or no.
AskState hwAskState();
bool hwAskHasKey();
void hwAskListen();               // record, then transcribe and answer
void hwAskFinish();               // stop recording now and send it
void hwAskText(const char *question);
void hwAskSendRequest();          // yes to ASK_CONFIRM
void hwAskCancel();
void hwAskNewChat();
int hwAskLevel();                 // microphone level, 0 to 100
// Copies the text when it has changed since *version; returns false if it hasn't.
bool hwAskRead(uint32_t *version, char *question, int questionSize, char *answer, int answerSize);

// ---- Updates over Wi-Fi
enum UpdateState { UPDATE_NONE, UPDATE_CHECKING, UPDATE_CURRENT, UPDATE_READY, UPDATE_INSTALLING, UPDATE_RESTARTING, UPDATE_FAILED };
UpdateState hwUpdateState();
int hwUpdateProgress();  // percent
int hwUpdateBuild();     // the newest build on the site
int hwThisBuild();
const char *hwUpdateProblem();
void hwUpdateCheck();
void hwUpdateInstall();

// ---- Phone mirror (Settings > Developer)
const char *hwMirrorUrl();  // http://<ip>/ , or "" until Wi-Fi is joined

// ---- Reader (the Reader app): reads .txt files from the SD card
int hwReaderEnter();                        // hold the card and scan; file count, or -1 if no card
void hwReaderLeave();                        // free the open book and let the card go
int hwReaderCount();
bool hwReaderName(int i, char *out, int n);
long hwReaderBytes(int i);
bool hwReaderLoad(int i);                     // read file i into memory
void hwReaderUnload();                        // free it, back to the list
const char *hwReaderText();                   // the open book, or ""
const char *hwReaderTitle();                  // its file name, or ""
const char *hwReaderProblem();                // why there is nothing to read, or ""

// ---- Upload server: a Wi-Fi hotspot at 192.168.8.8 for sending .txt files over
void hwUploadStart();
void hwUploadStop();
bool hwUploadActive();
const char *hwUploadSsid();   // the hotspot name to join
const char *hwUploadPass();   // its Wi-Fi password
const char *hwUploadUrl();    // http://192.168.8.8/
int hwUploadCount();          // files received since it was switched on

// ---- Files (the Files app): browse the whole SD card
int hwFilesEnter();                 // hold the card, list the root; count, or -1 if no card
void hwFilesLeave();
int hwFilesScan();
int hwFilesCount();
bool hwFilesItem(int i, char *name, int n, bool *isDir, long *size);
const char *hwFilesPath();          // current folder under the card root ("" = root)
bool hwFilesDown(const char *name); // enter a subfolder
bool hwFilesUp();                   // go up a level; false at the root
bool hwFilesOpenText(const char *name);  // load a file into memory to view
const char *hwFilesText();
long hwFilesTextLen();
const char *hwFilesTitle();
void hwFilesCloseText();
const char *hwFilesProblem();

// ---- Read aloud (text to speech, through the speaker)
enum SpeakState { SPEAK_IDLE, SPEAK_FETCHING, SPEAK_PLAYING, SPEAK_ERROR };
void hwSpeak(const char *text);
void hwSpeakStop();
SpeakState hwSpeakState();
int hwSpeakProgress();        // percent through the text
const char *hwSpeakProblem();

// ---- Bluetooth media remote
enum RemoteKey { KEY_NEXT = 1, KEY_PREVIOUS = 2, KEY_PLAY = 4, KEY_LOUDER = 8, KEY_QUIETER = 16 };
void hwBluetooth(bool on);
bool hwBluetoothLinked();
void hwRemoteKey(RemoteKey key);
