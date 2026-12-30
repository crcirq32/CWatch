#include "web.h"
#include <Arduino.h>
#include <NetworkClientSecure.h>
#include "http_reply.h"

extern const uint8_t caStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t caEnd[] asm("_binary_x509_crt_bundle_end");

int webRequest(const char *method, const std::string &address, const std::string &headers, const std::vector<Part> &body,
               std::function<void(int, const char *, size_t)> onBody, std::function<bool()> cancelled) {
  Url url;
  if (!parseUrl(address, &url) || !url.secure) return 0;
  NetworkClientSecure net;
  net.setCACertBundle(caStart, caEnd - caStart);
  net.setHandshakeTimeout(15);
  if (!net.connect(url.host.c_str(), url.port, 12000)) return cancelled() ? -1 : 0;
  size_t total = 0;
  for (auto &p : body) total += p.size;
  std::string head = std::string(method) + " " + url.path + " HTTP/1.1\r\nHost: " + url.host + "\r\nUser-Agent: CWatch\r\n" + headers +
                     "Content-Length: " + std::to_string(total) + "\r\nConnection: close\r\n\r\n";
  if (net.write((const uint8_t *)head.data(), head.size()) != head.size()) return 0;
  for (auto &p : body)
    for (size_t at = 0; at < p.size;) {
      if (cancelled()) return -1;
      size_t n = net.write(p.data + at, min((size_t)4096, p.size - at));
      if (!n) return 0;
      at += n;
    }
  HttpReply reply;
  reply.onBody = [&](const char *d, size_t n) { onBody(reply.status, d, n); };
  std::vector<char> buf(4096);
  uint32_t last = millis();
  while (!reply.finished) {
    if (cancelled()) return -1;
    int n = net.available();
    if (n > 0) {
      n = net.read((uint8_t *)buf.data(), min(n, (int)buf.size()));
      if (n > 0) {
        reply.feed(buf.data(), n);
        last = millis();
      }
    } else if (!net.connected()) {
      break;
    } else if (millis() - last > 120000) {  // hard questions can take a while
      return 0;
    } else {
      delay(5);
    }
  }
  return reply.headersDone ? reply.status : 0;
}
