// A small port scanner for the person's own network. It tries an ordinary
// connection to common ports, then closes it. It sends no data, and it refuses
// any address outside the network the watch has joined.
#include <Arduino.h>
#include <WiFi.h>
#include <atomic>
#include <errno.h>
#include <fcntl.h>
#include <lwip/sockets.h>
#include "hw.h"

struct Known {
  uint16_t port;
  const char *name, *note;
};
static const Known PORTS[] = {
    {21, "FTP", "Old and unencrypted. Turn it off if unused."},
    {22, "SSH", ""},
    {23, "Telnet", "Unencrypted remote control. Turn it off."},
    {25, "Mail", ""},
    {53, "DNS", ""},
    {80, "Web", ""},
    {81, "Web, other", ""},
    {110, "Mail, POP3", "Unencrypted mail"},
    {111, "RPC", "Rarely needed at home"},
    {135, "Windows RPC", ""},
    {139, "File sharing", "Old Windows sharing. Turn it off if unused."},
    {143, "Mail, IMAP", "Unencrypted mail"},
    {443, "Secure web", ""},
    {445, "File sharing", "Check that it needs a password"},
    {515, "Printing", ""},
    {548, "Mac sharing", ""},
    {554, "Camera video", "Check that it needs a password"},
    {631, "Printing", ""},
    {1080, "Proxy", "Unexpected on most devices"},
    {1433, "SQL Server", "Databases shouldn't be open to all"},
    {1723, "PPTP VPN", "Outdated and breakable"},
    {1883, "MQTT", "Smart home messages, often no password"},
    {1900, "UPnP", ""},
    {2049, "NFS", "Check who may read these files"},
    {2375, "Docker", "Gives full control. Close it."},
    {3000, "Web, other", ""},
    {3306, "MySQL", "Databases shouldn't be open to all"},
    {3389, "Remote desktop", "Use a strong password"},
    {5000, "Web or AirPlay", ""},
    {5432, "PostgreSQL", "Databases shouldn't be open to all"},
    {5555, "Android debug", "Gives full control. Turn it off."},
    {5900, "Screen sharing", "Use a strong password"},
    {6379, "Redis", "Often has no password"},
    {7000, "AirPlay", ""},
    {8000, "Web, other", ""},
    {8008, "Chromecast", ""},
    {8009, "Chromecast", ""},
    {8080, "Web, other", ""},
    {8123, "Home Assistant", ""},
    {8443, "Secure web", ""},
    {8883, "Secure MQTT", ""},
    {9100, "Printing", ""},
    {9200, "Elasticsearch", "Often has no password"},
    {11434, "Ollama AI", "Has no password"},
    {27017, "MongoDB", "Often has no password"},
    {62078, "iPhone sync", ""},
};
static const int TOTAL = sizeof(PORTS) / sizeof(PORTS[0]);
static const int AT_ONCE = 6;  // the watch has few sockets, and others are in use
static const uint32_t WAIT_MS = 900;

static std::atomic<bool> running{false}, answered{false};
static std::atomic<int> tried{0}, openCount{0};
static uint8_t openIndex[TOTAL];  // written before openCount is raised
static uint32_t target;

int hwScanTotal() { return TOTAL; }
bool hwScanRunning() { return running; }
bool hwScanAnswered() { return answered; }
int hwScanProgress() { return tried * 100 / TOTAL; }
int hwScanCount() { return openCount; }

bool hwScanItem(int i, OpenPort *out) {
  if (i < 0 || i >= openCount) return false;
  const Known &k = PORTS[openIndex[i]];
  out->port = k.port;
  snprintf(out->name, sizeof(out->name), "%s", k.name);
  snprintf(out->note, sizeof(out->note), "%s", k.note);
  return true;
}

const char *hwRouterAddress() {
  static char text[16];
  if (hwWifiState() == WIFI_JOINED) snprintf(text, sizeof(text), "%s", WiFi.gatewayIP().toString().c_str());
  else text[0] = 0;
  return text;
}

// Tries PORTS[from] up to AT_ONCE ports together.
static void tryGroup(int from) {
  int sock[AT_ONCE];
  bool done[AT_ONCE];
  int n = min(AT_ONCE, TOTAL - from);
  auto finish = [&](int i, int error) {
    done[i] = true;
    if (error == 0) {
      answered = true;
      openIndex[openCount] = from + i;
      openCount++;
    } else if (error == ECONNREFUSED || error == ECONNRESET) {
      answered = true;  // closed, but somebody is there
    }
  };
  for (int i = 0; i < n; i++) {
    done[i] = false;
    sock[i] = socket(AF_INET, SOCK_STREAM, 0);
    if (sock[i] < 0) {
      done[i] = true;
      continue;
    }
    fcntl(sock[i], F_SETFL, fcntl(sock[i], F_GETFL, 0) | O_NONBLOCK);
    struct sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(PORTS[from + i].port);
    to.sin_addr.s_addr = target;
    if (connect(sock[i], (struct sockaddr *)&to, sizeof(to)) == 0) finish(i, 0);
    else if (errno != EINPROGRESS) finish(i, errno);
  }
  uint32_t start = millis();
  while (millis() - start < WAIT_MS) {
    fd_set ready;
    FD_ZERO(&ready);
    int top = -1;
    for (int i = 0; i < n; i++)
      if (!done[i]) {
        FD_SET(sock[i], &ready);
        top = max(top, sock[i]);
      }
    if (top < 0) break;
    struct timeval wait = {0, 100000};
    if (select(top + 1, NULL, &ready, NULL, &wait) <= 0) continue;
    for (int i = 0; i < n; i++)
      if (!done[i] && FD_ISSET(sock[i], &ready)) {
        int error = 0;
        socklen_t size = sizeof(error);
        getsockopt(sock[i], SOL_SOCKET, SO_ERROR, &error, &size);
        finish(i, error);
      }
  }
  for (int i = 0; i < n; i++)
    if (sock[i] >= 0) close(sock[i]);
}

static void scanTask(void *) {
  for (int i = 0; i < TOTAL && hwWifiState() == WIFI_JOINED; i += AT_ONCE) {
    tryGroup(i);
    tried = min(i + AT_ONCE, TOTAL);
  }
  running = false;
  vTaskDelete(NULL);
}

const char *hwScanStart(const char *address) {
  if (hwWifiState() != WIFI_JOINED) return "Join a Wi-Fi network first.";
  IPAddress ip;
  if (!ip.fromString(address)) return "That isn't an address. It should look like 192.168.1.1";
  uint32_t mine = (uint32_t)WiFi.localIP(), mask = (uint32_t)WiFi.subnetMask(), to = (uint32_t)ip;
  if ((to & mask) != (mine & mask) || (to & ~mask) == 0 || (to & ~mask) == ~mask)
    return "Only devices on your own Wi-Fi network can be scanned.";
  if (running.exchange(true)) return nullptr;
  target = to;
  tried = 0;
  openCount = 0;
  answered = false;
  if (xTaskCreatePinnedToCore(scanTask, "scan", 6144, NULL, 1, NULL, 0) != pdPASS) {
    running = false;
    return "Not enough memory. Restart the watch and try again.";
  }
  return nullptr;
}
