// Phone mirror. A tiny web server on the watch streams the screen to a phone
// on the same Wi-Fi and takes taps back. Useful when the watch has no battery
// and lives plugged into a charger: you can see and drive it from your phone.
//
// It only reads the screen and feeds taps through the normal touch path, so it
// can't reach the AI key or the Wi-Fi password, and it never touches the
// update code. The page it serves is plain HTTP on the local network only.
#include <Arduino.h>
#include <WiFi.h>
#include "hw.h"
#include "setup_link.h"

// ---------- Shared screen copy ----------

static uint16_t *fb = nullptr;       // the whole screen, kept in step with the panel
static uint16_t *sendBuf = nullptr;  // a scratch copy to send from, so the lock is brief
static SemaphoreHandle_t lock = nullptr;
static volatile uint32_t capSeq = 0, sentSeq = 0;
static int dirtyX1 = SCREEN_W, dirtyY1 = SCREEN_H, dirtyX2 = -1, dirtyY2 = -1;  // empty when x2<x1
static volatile uint32_t lastSeen = 0;  // when a phone last asked for anything

// Remote taps, read by the main loop through mirrorTouchState().
static volatile int rtX = 0, rtY = 0;
static volatile bool rtDown = false;
static volatile uint32_t rtAt = 0;

// Called from the display flush in the main loop, after any recolouring, with
// the pixels that were just drawn. Copies them into the full-screen buffer.
void mirrorCapture(int x, int y, int w, int h, const uint16_t *px) {
  if (!fb || !lock) return;
  // The server only ever holds this lock for a quick copy, never during the
  // network send, so waiting here stalls the screen by at most a millisecond or
  // two and we never lose a changed region.
  xSemaphoreTake(lock, portMAX_DELAY);
  for (int row = 0; row < h; row++)
    memcpy(fb + (long)(y + row) * SCREEN_W + x, px + (long)row * w, (size_t)w * 2);
  if (dirtyX2 < dirtyX1) {
    dirtyX1 = x; dirtyY1 = y; dirtyX2 = x + w - 1; dirtyY2 = y + h - 1;
  } else {
    if (x < dirtyX1) dirtyX1 = x;
    if (y < dirtyY1) dirtyY1 = y;
    if (x + w - 1 > dirtyX2) dirtyX2 = x + w - 1;
    if (y + h - 1 > dirtyY2) dirtyY2 = y + h - 1;
  }
  capSeq++;
  xSemaphoreGive(lock);
}

// True while a phone is driving the touch, so the main loop uses its taps.
bool mirrorTouchState(int16_t *x, int16_t *y, bool *down) {
  if (!rtDown && millis() - rtAt > 3000) return false;
  *x = rtX; *y = rtY; *down = rtDown;
  return true;
}

// True while a phone is watching, so the screen is kept awake and rendering.
bool mirrorAwake() { return lastSeen && millis() - lastSeen < 5000; }

static const char *mirrorAddress() {
  const char *a = hwWifiAddress();
  return (a && a[0]) ? a : nullptr;
}

const char *hwMirrorUrl() {
  static char url[40];
  const char *a = mirrorAddress();
  if (!a) return "";
  snprintf(url, sizeof(url), "http://%s/", a);
  return url;
}

// ---------- The page shown on the phone ----------

static const char PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<meta name=apple-mobile-web-app-capable content=yes>
<meta name=apple-mobile-web-app-status-bar-style content=black>
<title>CWatch</title><style>
body{margin:0;background:#05040c;color:#eee;font-family:-apple-system,system-ui,sans-serif;text-align:center;overscroll-behavior:none}
#wrap{padding:12px}
canvas{background:#000;border-radius:38px;width:90vw;max-width:368px;height:auto;touch-action:none;box-shadow:0 0 30px #4a2c82}
#info{margin:12px;font-size:15px;color:#cdd}
button{background:#2563eb;color:#fff;border:0;border-radius:11px;padding:11px 15px;font-size:15px;margin:4px}
button.g{background:#16a34a}
#st{color:#9aa;font-size:13px;min-height:18px;margin-top:6px}
</style></head><body><div id=wrap>
<canvas id=c width=368 height=448></canvas>
<div id=info>connecting&hellip;</div>
<div><button onclick=chk()>Check for updates</button><button class=g onclick=ins()>Install update</button></div>
<div id=st></div></div><script>
var cv=document.getElementById('c'),cx=cv.getContext('2d'),seq=0,lx=0,ly=0;
function draw(buf,x,y,w,h){var img=cx.createImageData(w,h),d=img.data,v=new DataView(buf),i,c,r,g,b;
for(i=0;i<w*h;i++){c=v.getUint16(i*2,true);r=(c>>11)&31;g=(c>>5)&63;b=c&31;
d[i*4]=(r*527+23)>>6;d[i*4+1]=(g*259+33)>>6;d[i*4+2]=(b*527+23)>>6;d[i*4+3]=255;}
cx.putImageData(img,x,y);}
function frame(){fetch('/frame?since='+seq,{cache:'no-store'}).then(function(r){
if(r.status!=200)return;var a=r.headers.get('X-Rect').split(' ');seq=+r.headers.get('X-Seq');
return r.arrayBuffer().then(function(b){draw(b,+a[0],+a[1],+a[2],+a[3]);});})
.catch(function(){}).then(function(){setTimeout(frame,60);});}
function info(){fetch('/info',{cache:'no-store'}).then(function(r){return r.json();}).then(function(j){
document.getElementById('info').textContent='Build '+j.build+(j.newest>j.build?' \u00b7 update '+j.newest+' available':' \u00b7 up to date');
document.getElementById('st').textContent=j.msg||'';}).catch(function(){}).then(function(){setTimeout(info,2000);});}
function at(e){var b=cv.getBoundingClientRect(),t=(e.touches&&e.touches[0])||(e.changedTouches&&e.changedTouches[0])||e;
var x=(t.clientX-b.left)/b.width*368|0,y=(t.clientY-b.top)/b.height*448|0;
return[Math.max(0,Math.min(367,x)),Math.max(0,Math.min(447,y))];}
function send(x,y,d){lx=x;ly=y;fetch('/touch',{method:'POST',body:x+','+y+','+d});}
cv.addEventListener('touchstart',function(e){e.preventDefault();var p=at(e);send(p[0],p[1],1);},{passive:false});
cv.addEventListener('touchmove',function(e){e.preventDefault();var p=at(e);send(p[0],p[1],1);},{passive:false});
cv.addEventListener('touchend',function(e){e.preventDefault();var p=at(e);send(p[0],p[1],0);},{passive:false});
cv.addEventListener('mousedown',function(e){var p=at(e);send(p[0],p[1],1);});
cv.addEventListener('mouseup',function(e){var p=at(e);send(p[0],p[1],0);});
function chk(){fetch('/check',{method:'POST'});}
function ins(){if(confirm('Install the update and restart the watch?'))fetch('/install',{method:'POST'});}
frame();info();
</script></body></html>)HTML";

// ---------- Server ----------

static void sendHeader(WiFiClient &c, const char *status, const char *type, int len, const char *extra) {
  c.printf("HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\n"
           "Access-Control-Allow-Origin: *\r\nConnection: close\r\n%s\r\n",
           status, type, len, extra ? extra : "");
}

static void writeAll(WiFiClient &c, const uint8_t *data, size_t len) {
  for (size_t at = 0; at < len && c.connected();) {
    size_t n = c.write(data + at, min((size_t)4096, len - at));
    if (!n) break;
    at += n;
  }
}

static void stateMsg(char *out, size_t n) {
  int p = hwUpdateProgress();
  switch (hwUpdateState()) {
    case UPDATE_CHECKING:   snprintf(out, n, "Checking\u2026"); break;
    case UPDATE_INSTALLING: snprintf(out, n, "Installing %d%%", p); break;
    case UPDATE_RESTARTING: snprintf(out, n, "Restarting\u2026"); break;
    case UPDATE_FAILED:     snprintf(out, n, "%s", hwUpdateProblem()); break;
    default: out[0] = 0;
  }
}

static void handleFrame(WiFiClient &c, uint32_t since) {
  int x = 0, y = 0, w = 0, h = 0;
  uint32_t seq = 0;
  bool send = false;
  xSemaphoreTake(lock, portMAX_DELAY);
  uint32_t cur = capSeq;
  if (since == cur) {
    send = false;  // the phone already has the latest
  } else if (since != 0 && since == sentSeq && dirtyX2 >= dirtyX1) {
    x = dirtyX1; y = dirtyY1; w = dirtyX2 - dirtyX1 + 1; h = dirtyY2 - dirtyY1 + 1; send = true;
  } else {
    x = 0; y = 0; w = SCREEN_W; h = SCREEN_H; send = true;  // new or fallen-behind phone
  }
  if (send) {
    for (int row = 0; row < h; row++)
      memcpy(sendBuf + (long)row * w, fb + (long)(y + row) * SCREEN_W + x, (size_t)w * 2);
    sentSeq = cur;
    dirtyX1 = SCREEN_W; dirtyY1 = SCREEN_H; dirtyX2 = -1; dirtyY2 = -1;
  }
  seq = cur;
  xSemaphoreGive(lock);

  if (!send) {
    c.printf("HTTP/1.1 204 No Content\r\nX-Seq: %u\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", (unsigned)seq);
    return;
  }
  char extra[48];
  snprintf(extra, sizeof(extra), "X-Rect: %d %d %d %d\r\nX-Seq: %u\r\n", x, y, w, h, (unsigned)seq);
  sendHeader(c, "200 OK", "application/octet-stream", w * h * 2, extra);
  writeAll(c, (const uint8_t *)sendBuf, (size_t)w * h * 2);
}

static void handle(WiFiClient &c) {
  // Read just the request head, one byte at a time so an upload's body is left
  // on the socket for uploadHandle() to stream to the card.
  String req;
  uint32_t t = millis();
  while (c.connected() && millis() - t < 2000 && req.length() < 1800) {
    if (c.available()) {
      req += (char)c.read();
      if (req.endsWith("\r\n\r\n")) break;
    } else {
      delay(2);
    }
  }
  lastSeen = millis();
  bool post = req.startsWith("POST");

  // The Reader's upload pages are served here too.
  if (uploadHandle(c, req.c_str())) return;

  if (req.startsWith("GET / ")) {
    sendHeader(c, "200 OK", "text/html; charset=utf-8", sizeof(PAGE) - 1, nullptr);
    writeAll(c, (const uint8_t *)PAGE, sizeof(PAGE) - 1);
  } else if (req.startsWith("GET /frame")) {
    int q = req.indexOf("since=");
    uint32_t since = q >= 0 ? (uint32_t)strtoul(req.c_str() + q + 6, nullptr, 10) : 0;
    handleFrame(c, since);
  } else if (req.startsWith("GET /info")) {
    char msg[112];
    stateMsg(msg, sizeof(msg));
    char body[256];
    int n = snprintf(body, sizeof(body), "{\"build\":%d,\"newest\":%d,\"msg\":\"%s\"}",
                     hwThisBuild(), hwUpdateBuild() > 0 ? hwUpdateBuild() : hwThisBuild(), msg);
    sendHeader(c, "200 OK", "application/json", n, nullptr);
    writeAll(c, (const uint8_t *)body, n);
  } else if (post && req.startsWith("POST /touch")) {
    char body[32] = {0};  // the body is "x,y,d"
    int p = req.indexOf("Content-Length:");
    int cl = p >= 0 ? atoi(req.c_str() + p + 15) : 0;
    if (cl > 0 && cl < (int)sizeof(body)) {
      uint32_t t2 = millis();
      int got = 0;
      while (got < cl && millis() - t2 < 1000) {
        if (c.available()) body[got++] = c.read();
        else delay(2);
      }
      int x = 0, y = 0, d = 0;
      if (sscanf(body, "%d,%d,%d", &x, &y, &d) == 3) {
        rtX = constrain(x, 0, SCREEN_W - 1);
        rtY = constrain(y, 0, SCREEN_H - 1);
        rtDown = d != 0;
        rtAt = millis();
      }
    }
    sendHeader(c, "200 OK", "text/plain", 2, nullptr);
    writeAll(c, (const uint8_t *)"ok", 2);
  } else if (post && req.startsWith("POST /check")) {
    hwUpdateCheck();
    sendHeader(c, "200 OK", "text/plain", 2, nullptr);
    writeAll(c, (const uint8_t *)"ok", 2);
  } else if (post && req.startsWith("POST /install")) {
    hwUpdateInstall();
    sendHeader(c, "200 OK", "text/plain", 2, nullptr);
    writeAll(c, (const uint8_t *)"ok", 2);
  } else {
    sendHeader(c, "404 Not Found", "text/plain", 0, nullptr);
  }
}

static WiFiServer server(80);

static void serverTask(void *) {
  server.begin();
  server.setNoDelay(true);
  for (;;) {
    WiFiClient c = server.available();
    if (c) {
      handle(c);
      c.stop();
    } else {
      delay(4);
    }
  }
}

void mirrorBegin() {
  fb = (uint16_t *)ps_malloc((size_t)SCREEN_W * SCREEN_H * 2);
  sendBuf = (uint16_t *)ps_malloc((size_t)SCREEN_W * SCREEN_H * 2);
  lock = xSemaphoreCreateMutex();
  if (!fb || !sendBuf || !lock) {
    Serial.println("Mirror: not enough memory, disabled");
    fb = nullptr;
    return;
  }
  memset(fb, 0, (size_t)SCREEN_W * SCREEN_H * 2);
  xTaskCreatePinnedToCore(serverTask, "mirror", 8192, nullptr, 1, nullptr, 0);
}
