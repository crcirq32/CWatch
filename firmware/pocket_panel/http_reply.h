// Reads an HTTP/1.1 reply as it arrives. No Arduino code, so it can be tested
// on a computer (tests/unit).
#pragma once
#include <functional>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>

class HttpReply {
 public:
  int status = 0;
  bool headersDone = false, finished = false;
  std::function<void(const char *, size_t)> onBody;

  void feed(const char *d, size_t n) {
    while (n && !finished) {
      if (headersDone && !(chunked && !inChunk)) {
        // Body bytes, up to the end of the chunk or of the declared length.
        size_t take = left < 0 || (size_t)left > n ? n : (size_t)left;
        if (take && onBody) onBody(d, take);
        d += take;
        n -= take;
        if (left >= 0) left -= take;
        if (left == 0) {
          if (chunked) inChunk = false;
          else finished = true;
        }
        continue;
      }
      char c = *d++;
      n--;
      if (c != '\n') {
        if (c != '\r' && line.size() < 1024) line += c;
        continue;
      }
      if (headersDone) chunkLine();
      else headerLine();
      line.clear();
    }
  }

 private:
  bool chunked = false, inChunk = false, lastChunk = false;
  long left = -1;  // -1: until the connection closes
  std::string line;

  void headerLine() {
    if (!status) {
      size_t sp = line.find(' ');
      if (sp != std::string::npos) status = atoi(line.c_str() + sp + 1);
      return;
    }
    if (line.empty()) {
      if (status == 100) {  // "continue": the real reply follows
        status = 0;
        return;
      }
      headersDone = true;
      if (!chunked && left == 0) finished = true;
      return;
    }
    if (!strncasecmp(line.c_str(), "content-length:", 15)) left = atol(line.c_str() + 15);
    if (!strncasecmp(line.c_str(), "transfer-encoding:", 18) && strstr(line.c_str(), "chunked")) chunked = true;
  }

  void chunkLine() {
    if (lastChunk) {
      if (line.empty()) finished = true;
      return;
    }
    if (line.empty()) return;  // the line break that ends a chunk
    left = strtol(line.c_str(), nullptr, 16);
    if (left == 0) lastChunk = true;
    else inChunk = true;
  }
};

// Splits a body into lines, for server-sent events.
class LineSplitter {
 public:
  std::function<void(const std::string &)> onLine;
  void feed(const char *d, size_t n) {
    for (size_t i = 0; i < n; i++) {
      if (d[i] == '\n') {
        onLine(line);
        line.clear();
      } else if (d[i] != '\r') {
        line += d[i];
      }
    }
  }

 private:
  std::string line;
};

// Collects Claude's streamed reply. The JSON parser is passed in, so the logic
// can be tested without it.
struct ClaudeEvent {
  std::string type, text, toolJson, stop, error;
};
class ClaudeStream {
 public:
  std::function<bool(const std::string &, ClaudeEvent *)> parse;
  std::string text, toolJson, stop, error;
  ClaudeStream() {
    lines.onLine = [this](const std::string &line) {
      if (line.compare(0, 5, "data:") != 0) return;
      ClaudeEvent e;
      if (!parse(line.substr(5), &e)) return;
      if (e.type == "error") error = e.error;
      if (!e.stop.empty()) stop = e.stop;
      toolJson += e.toolJson;
      if (text.size() < 5700) text += e.text;
      else if (!e.text.empty() && !full) full = true, text += "\u2026";
    };
  }
  ClaudeStream(const ClaudeStream &) = delete;
  void feed(const char *d, size_t n) { lines.feed(d, n); }

 private:
  LineSplitter lines;
  bool full = false;
};

struct Url {
  bool secure = false;
  std::string host, path;
  int port = 0;
};

inline bool parseUrl(const std::string &s, Url *u) {
  size_t at;
  if (s.compare(0, 8, "https://") == 0) u->secure = true, at = 8;
  else if (s.compare(0, 7, "http://") == 0) u->secure = false, at = 7;
  else return false;
  size_t slash = s.find('/', at);
  std::string where = s.substr(at, slash == std::string::npos ? std::string::npos : slash - at);
  u->path = slash == std::string::npos ? "/" : s.substr(slash);
  size_t colon = where.find(':');
  u->host = where.substr(0, colon);
  u->port = colon == std::string::npos ? (u->secure ? 443 : 80) : atoi(where.c_str() + colon + 1);
  return !u->host.empty() && u->port > 0;
}

// Models add Markdown marks even when asked not to. The watch shows plain text.
inline std::string plainText(const std::string &in) {
  std::string out;
  out.reserve(in.size());
  bool lineStart = true;
  for (size_t i = 0; i < in.size(); i++) {
    char c = in[i];
    if (lineStart && c == '#') {
      while (i < in.size() && in[i] == '#') i++;
      if (i >= in.size() || in[i] != ' ') i--;
      continue;
    }
    if (lineStart && (c == '*' || c == '-') && i + 1 < in.size() && in[i + 1] == ' ') {
      out += "\u2022";
      lineStart = false;
      continue;
    }
    if (c == '*' && i + 1 < in.size() && in[i + 1] == '*') {
      i++;
      continue;
    }
    if (c == '`') continue;
    out += c;
    lineStart = c == '\n' || (lineStart && c == ' ');
  }
  return out;
}
