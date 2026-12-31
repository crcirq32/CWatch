// The Reader app: lists .txt files on the SD card and reads them, and runs a
// small Wi-Fi hotspot at 192.168.8.8 for sending .txt files to the watch.
//
// Reading the text aloud is done in hw_ask.cpp, which owns the speaker.
// The upload pages are served by the watch's web server in hw_mirror.cpp, which
// hands the upload routes here through uploadHandle().
#include <Arduino.h>
#include <WiFi.h>
#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <sys/stat.h>
#include "hw.h"
#include "setup_link.h"

#define MAX_BOOKS 64
#define NAME_MAX 40
#define READ_CAP (1024 * 1024)  // read at most 1 MB of a file for the screen
#define SAVE_CAP (4 * 1024 * 1024)
#define AP_SSID "CWatch-Reader"
#define AP_PASS "readbooks"  // WPA2 password so phones will join the hotspot

static char names[MAX_BOOKS][NAME_MAX];
static long sizes[MAX_BOOKS];
static int bookN = 0;
static bool held = false;
static char *text = nullptr;
static size_t textLen = 0;
static char title[NAME_MAX];
static char problem[72];

static std::string booksDir() { return std::string(hwSdPath()) + "/Books"; }

static bool isTxt(const char *n) {
  const char *dot = strrchr(n, '.');
  return dot && strcasecmp(dot, ".txt") == 0 && n[0] != '.';
}

// Keep only safe characters and force a .txt ending.
static void cleanName(const char *in, char *out, int n) {
  int j = 0;
  for (const char *p = in; *p && j < n - 5; p++) {
    char c = *p;
    bool ok = isalnum((unsigned char)c) || c == ' ' || c == '.' || c == '_' || c == '-';
    if (ok) out[j++] = c;
  }
  out[j] = 0;
  if (!isTxt(out)) {
    char *dot = strrchr(out, '.');
    if (dot) *dot = 0;
    strncat(out, ".txt", n - strlen(out) - 1);
  }
  if (out[0] == 0 || out[0] == '.') snprintf(out, n, "note.txt");
}

static void scan() {
  bookN = 0;
  DIR *d = opendir(booksDir().c_str());
  if (!d) return;
  struct dirent *e;
  while ((e = readdir(d)) && bookN < MAX_BOOKS) {
    if (!isTxt(e->d_name)) continue;
    snprintf(names[bookN], NAME_MAX, "%s", e->d_name);
    struct stat st;
    std::string full = booksDir() + "/" + e->d_name;
    sizes[bookN] = stat(full.c_str(), &st) == 0 ? (long)st.st_size : 0;
    bookN++;
  }
  closedir(d);
  // simple alphabetical sort
  for (int i = 0; i < bookN; i++)
    for (int j = i + 1; j < bookN; j++)
      if (strcasecmp(names[j], names[i]) < 0) {
        char t[NAME_MAX];
        strcpy(t, names[i]); strcpy(names[i], names[j]); strcpy(names[j], t);
        long s = sizes[i]; sizes[i] = sizes[j]; sizes[j] = s;
      }
}

int hwReaderEnter() {
  problem[0] = 0;
  if (!held) {
    if (!hwSdHold()) {
      snprintf(problem, sizeof(problem), "No SD card. Put one in and open Reader again.");
      return -1;
    }
    held = true;
    mkdir(booksDir().c_str(), 0777);  // make the folder if it isn't there yet
  }
  scan();
  if (bookN == 0) snprintf(problem, sizeof(problem), "No .txt files yet. Tap Upload to add some.");
  return bookN;
}

void hwReaderLeave() {
  hwReaderUnload();
  if (held) {
    hwSdRelease();
    held = false;
  }
}

int hwReaderCount() { return bookN; }

bool hwReaderName(int i, char *out, int n) {
  if (i < 0 || i >= bookN) return false;
  snprintf(out, n, "%s", names[i]);
  return true;
}

long hwReaderBytes(int i) { return (i >= 0 && i < bookN) ? sizes[i] : 0; }

bool hwReaderLoad(int i) {
  hwReaderUnload();
  if (i < 0 || i >= bookN) return false;
  std::string full = booksDir() + "/" + names[i];
  FILE *f = fopen(full.c_str(), "rb");
  if (!f) {
    snprintf(problem, sizeof(problem), "Couldn't open that file.");
    return false;
  }
  long want = sizes[i] > READ_CAP ? READ_CAP : sizes[i];
  text = (char *)ps_malloc(want + 1);
  if (!text) {
    fclose(f);
    snprintf(problem, sizeof(problem), "That file is too big to open.");
    return false;
  }
  textLen = fread(text, 1, want, f);
  fclose(f);
  // Drop carriage returns so wrapping is clean on the screen.
  size_t w = 0;
  for (size_t r = 0; r < textLen; r++)
    if (text[r] != '\r') text[w++] = text[r];
  textLen = w;
  text[textLen] = 0;
  snprintf(title, sizeof(title), "%s", names[i]);
  return true;
}

void hwReaderUnload() {
  if (text) free(text);
  text = nullptr;
  textLen = 0;
  title[0] = 0;
}

const char *hwReaderText() { return text ? text : ""; }
const char *hwReaderTitle() { return title; }
const char *hwReaderProblem() { return problem; }

// ---------- Upload hotspot ----------

static bool apOn = false, apHeld = false;
static int received = 0;

void hwUploadStart() {
  if (apOn) return;
  if (!hwSdHold()) {
    snprintf(problem, sizeof(problem), "No SD card to save onto.");
    return;
  }
  apHeld = true;
  mkdir(booksDir().c_str(), 0777);
  WiFi.mode(WIFI_AP_STA);  // keep the joined network, add a hotspot
  WiFi.softAPConfig(IPAddress(192, 168, 8, 8), IPAddress(192, 168, 8, 8), IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID, AP_PASS);  // secured (WPA2)
  received = 0;
  apOn = true;
}

void hwUploadStop() {
  if (!apOn) return;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  if (apHeld) {
    hwSdRelease();
    apHeld = false;
  }
  apOn = false;
}

bool hwUploadActive() { return apOn; }
const char *hwUploadSsid() { return AP_SSID; }
const char *hwUploadPass() { return AP_PASS; }
const char *hwUploadUrl() { return "http://192.168.8.8/"; }
int hwUploadCount() { return received; }

// ---------- Upload web pages (served by the watch's web server) ----------

static const char UPLOAD_PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>CWatch Reader</title><style>
body{margin:0;background:#05040c;color:#eee;font-family:-apple-system,system-ui,sans-serif;padding:18px}
h1{font-size:20px}label{display:inline-block;background:#2563eb;color:#fff;border-radius:11px;padding:12px 16px;margin:8px 0}
input[type=file]{display:none}
#list{margin-top:14px}.row{display:flex;justify-content:space-between;padding:10px;border-bottom:1px solid #222}
.del{color:#f87171;cursor:pointer}#st{color:#9aa;min-height:20px;margin:8px 0}
</style></head><body>
<h1>CWatch Reader</h1>
<p>Pick a .txt file to send to the watch. It will show up in the Reader app.</p>
<label for=f>Choose a .txt file</label><input id=f type=file accept=".txt,text/plain">
<div id=st></div><div id=list></div><script>
var st=document.getElementById('st');
function list(){fetch('/books').then(function(r){return r.json();}).then(function(j){
var h='';j.files.forEach(function(b){h+='<div class=row><span>'+b.name+'</span><span>'+(b.size/1024|0)+' KB <span class=del onclick="del(\''+b.name+'\')">delete</span></span></div>';});
document.getElementById('list').innerHTML=h||'<p>No files yet.</p>';});}
function del(n){fetch('/delbook?name='+encodeURIComponent(n),{method:'POST'}).then(list);}
document.getElementById('f').addEventListener('change',function(e){var file=e.target.files[0];if(!file)return;
st.textContent='Sending '+file.name+'\u2026';
fetch('/save?name='+encodeURIComponent(file.name),{method:'POST',body:file}).then(function(r){
st.textContent=r.ok?'Saved '+file.name:'Could not save';list();}).catch(function(){st.textContent='Upload failed';});});
list();
</script></body></html>)HTML";

static void reply(WiFiClient &c, const char *status, const char *type, const char *body, int len) {
  c.printf("HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\n"
           "Access-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n",
           status, type, len);
  if (body && len) {
    for (int at = 0; at < len && c.connected();) {
      int n = c.write((const uint8_t *)body + at, min(4096, len - at));
      if (n <= 0) break;
      at += n;
    }
  }
}

static int header(const char *head, const char *name) {
  const char *p = strstr(head, name);  // browsers send "Content-Length:" as-is
  return p ? atoi(p + strlen(name)) : 0;
}

// Pull name=... out of the query string and tidy it up.
static void queryName(const char *head, char *out, int n) {
  out[0] = 0;
  const char *p = strstr(head, "name=");
  if (!p) return;
  p += 5;
  char raw[96];
  int j = 0;
  for (; *p && *p != ' ' && *p != '&' && *p != '\r' && j < (int)sizeof(raw) - 1; p++) {
    if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
      auto hex = [](char ch) { return ch <= '9' ? ch - '0' : (ch | 32) - 'a' + 10; };
      raw[j++] = hex(p[1]) * 16 + hex(p[2]);
      p += 2;
    } else {
      raw[j++] = *p == '+' ? ' ' : *p;
    }
  }
  raw[j] = 0;
  cleanName(raw, out, n);
}

static void saveUpload(WiFiClient &c, const char *head) {
  char name[NAME_MAX];
  queryName(head, name, sizeof(name));
  long len = header(head, "Content-Length:");
  if (len <= 0 || len > SAVE_CAP) {
    reply(c, "400 Bad Request", "application/json", "{\"ok\":false}", 12);
    return;
  }
  std::string full = booksDir() + "/" + name;
  FILE *f = fopen(full.c_str(), "wb");
  if (!f) {
    reply(c, "500 Error", "application/json", "{\"ok\":false}", 12);
    return;
  }
  static uint8_t buf[2048];
  long left = len;
  uint32_t idle = millis();
  bool ok = true;
  while (left > 0 && c.connected()) {
    int n = c.read(buf, min((long)sizeof(buf), left));
    if (n > 0) {
      if ((long)fwrite(buf, 1, n, f) != n) { ok = false; break; }
      left -= n;
      idle = millis();
    } else if (millis() - idle > 8000) {
      ok = false;
      break;
    } else {
      delay(2);
    }
  }
  fclose(f);
  if (ok && left == 0) {
    received++;
    reply(c, "200 OK", "application/json", "{\"ok\":true}", 11);
  } else {
    remove(full.c_str());
    reply(c, "500 Error", "application/json", "{\"ok\":false}", 12);
  }
}

static void sendBookList(WiFiClient &c) {
  std::string json = "{\"files\":[";
  DIR *d = opendir(booksDir().c_str());
  if (d) {
    struct dirent *e;
    bool first = true;
    while ((e = readdir(d))) {
      if (!isTxt(e->d_name)) continue;
      struct stat st;
      std::string full = booksDir() + "/" + e->d_name;
      long sz = stat(full.c_str(), &st) == 0 ? (long)st.st_size : 0;
      if (!first) json += ",";
      first = false;
      json += "{\"name\":\"";
      for (const char *p = e->d_name; *p; p++) {  // escape for JSON
        if (*p == '"' || *p == '\\') json += '\\';
        json += *p;
      }
      json += "\",\"size\":" + std::to_string(sz) + "}";
    }
    closedir(d);
  }
  json += "]}";
  reply(c, "200 OK", "application/json", json.c_str(), json.size());
}

bool uploadHandle(WiFiClient &c, const char *head) {
  bool get = strncmp(head, "GET ", 4) == 0;
  bool post = strncmp(head, "POST ", 5) == 0;
  // The bare address shows the upload page only while the hotspot is on, so the
  // mirror page still answers "/" the rest of the time.
  if (get && hwUploadActive() && strncmp(head, "GET / ", 6) == 0) {
    reply(c, "200 OK", "text/html; charset=utf-8", UPLOAD_PAGE, sizeof(UPLOAD_PAGE) - 1);
    return true;
  }
  if (get && strncmp(head, "GET /upload", 11) == 0) {
    reply(c, "200 OK", "text/html; charset=utf-8", UPLOAD_PAGE, sizeof(UPLOAD_PAGE) - 1);
    return true;
  }
  if (get && strncmp(head, "GET /books", 10) == 0) {
    sendBookList(c);
    return true;
  }
  if (post && strncmp(head, "POST /save", 10) == 0) {
    saveUpload(c, head);
    return true;
  }
  if (post && strncmp(head, "POST /delbook", 13) == 0) {
    char name[NAME_MAX];
    queryName(head, name, sizeof(name));
    std::string full = booksDir() + "/" + name;
    remove(full.c_str());
    reply(c, "200 OK", "application/json", "{\"ok\":true}", 11);
    return true;
  }
  return false;
}

// ---------- Files app: browse the whole SD card ----------

#define MAX_FILES 128
static char curDir[128] = "";  // folder under the card root, no leading slash ("" = root)
static char fNames[MAX_FILES][NAME_MAX];
static bool fIsDir[MAX_FILES];
static long fSizes[MAX_FILES];
static int fCount = 0;
static bool fHeld = false;
static char *fText = nullptr;
static size_t fTextLen = 0;
static char fTitle[NAME_MAX];

static std::string curPath() {
  std::string p = hwSdPath();
  if (curDir[0]) { p += "/"; p += curDir; }
  return p;
}

int hwFilesScan() {
  fCount = 0;
  DIR *d = opendir(curPath().c_str());
  if (!d) { snprintf(problem, sizeof(problem), "Couldn't read that folder."); return -1; }
  struct dirent *e;
  while ((e = readdir(d)) && fCount < MAX_FILES) {
    if (e->d_name[0] == '.') continue;  // skip hidden and . ..
    snprintf(fNames[fCount], NAME_MAX, "%s", e->d_name);
    struct stat st;
    std::string full = curPath() + "/" + e->d_name;
    bool ok = stat(full.c_str(), &st) == 0;
    fIsDir[fCount] = ok && S_ISDIR(st.st_mode);
    fSizes[fCount] = (ok && !fIsDir[fCount]) ? (long)st.st_size : 0;
    fCount++;
  }
  closedir(d);
  for (int i = 0; i < fCount; i++)  // folders first, then by name
    for (int j = i + 1; j < fCount; j++) {
      bool swap = (fIsDir[j] && !fIsDir[i]) ||
                  (fIsDir[j] == fIsDir[i] && strcasecmp(fNames[j], fNames[i]) < 0);
      if (swap) {
        char tn[NAME_MAX]; strcpy(tn, fNames[i]); strcpy(fNames[i], fNames[j]); strcpy(fNames[j], tn);
        bool td = fIsDir[i]; fIsDir[i] = fIsDir[j]; fIsDir[j] = td;
        long ts = fSizes[i]; fSizes[i] = fSizes[j]; fSizes[j] = ts;
      }
    }
  return fCount;
}

int hwFilesEnter() {
  problem[0] = 0;
  if (!fHeld) {
    if (!hwSdHold()) { snprintf(problem, sizeof(problem), "No SD card. Put one in and open Files again."); return -1; }
    fHeld = true;
  }
  curDir[0] = 0;
  return hwFilesScan();
}

void hwFilesCloseText() {
  if (fText) free(fText);
  fText = nullptr;
  fTextLen = 0;
  fTitle[0] = 0;
}

void hwFilesLeave() {
  hwFilesCloseText();
  if (fHeld) { hwSdRelease(); fHeld = false; }
}

int hwFilesCount() { return fCount; }
const char *hwFilesPath() { return curDir; }
const char *hwFilesProblem() { return problem; }

bool hwFilesItem(int i, char *name, int n, bool *isDir, long *size) {
  if (i < 0 || i >= fCount) return false;
  snprintf(name, n, "%s", fNames[i]);
  if (isDir) *isDir = fIsDir[i];
  if (size) *size = fSizes[i];
  return true;
}

bool hwFilesDown(const char *name) {
  size_t l = strlen(curDir);
  snprintf(curDir + l, sizeof(curDir) - l, "%s%s", l ? "/" : "", name);
  return hwFilesScan() >= 0;
}

bool hwFilesUp() {
  if (!curDir[0]) return false;
  char *slash = strrchr(curDir, '/');
  if (slash) *slash = 0;
  else curDir[0] = 0;
  hwFilesScan();
  return true;
}

bool hwFilesOpenText(const char *name) {
  hwFilesCloseText();
  std::string full = curPath() + "/" + name;
  FILE *f = fopen(full.c_str(), "rb");
  if (!f) { snprintf(problem, sizeof(problem), "Couldn't open that file."); return false; }
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  long want = sz > READ_CAP ? READ_CAP : sz;
  fText = (char *)ps_malloc(want + 1);
  if (!fText) { fclose(f); snprintf(problem, sizeof(problem), "That file is too big to open."); return false; }
  fTextLen = fread(fText, 1, want, f);
  fclose(f);
  size_t w = 0;  // drop carriage returns and other control bytes except newline/tab
  for (size_t r = 0; r < fTextLen; r++) {
    char c = fText[r];
    if (c == '\r') continue;
    if ((unsigned char)c < 0x20 && c != '\n' && c != '\t') c = ' ';
    fText[w++] = c;
  }
  fTextLen = w;
  fText[fTextLen] = 0;
  snprintf(fTitle, sizeof(fTitle), "%s", name);
  return true;
}

const char *hwFilesText() { return fText ? fText : ""; }
long hwFilesTextLen() { return (long)fTextLen; }
const char *hwFilesTitle() { return fTitle; }
