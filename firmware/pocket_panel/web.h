// One HTTPS request at a time, checked against the usual certificate authorities.
#pragma once
#include <functional>
#include <stdint.h>
#include <string>
#include <vector>

struct Part {
  const uint8_t *data;
  size_t size;
};

// Passes the reply to onBody(status, data, size). Returns the HTTP status, 0 if
// the server could not be reached or stopped replying, or -1 if cancelled.
int webRequest(const char *method, const std::string &address, const std::string &headers, const std::vector<Part> &body,
               std::function<void(int, const char *, size_t)> onBody, std::function<bool()> cancelled);
