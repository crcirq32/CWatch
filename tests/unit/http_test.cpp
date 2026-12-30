// g++ -std=c++17 tests/unit/http_test.cpp -o /tmp/t && /tmp/t
#include "../../firmware/pocket_panel/http_reply.h"
#include <cassert>
#include <cstdio>

static std::string run(const std::string &raw, size_t step, HttpReply &r) {
  std::string body;
  r.onBody = [&](const char *d, size_t n) { body.append(d, n); };
  for (size_t i = 0; i < raw.size(); i += step) r.feed(raw.data() + i, std::min(step, raw.size() - i));
  return body;
}

int main() {
  const std::string chunked =
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Type: text/event-stream\r\n\r\n"
      "7\r\ndata: a\r\n19\r\n\ndata: b\n\ndata: [DONE]\r\n\n\r\n0\r\n\r\n";
  for (size_t step = 1; step < 90; step++) {
    HttpReply a, b, c, d;
    assert(run(chunked, step, a) == "data: a\ndata: b\n\ndata: [DONE]\r\n\n" && a.status == 200 && a.finished);
    assert(run("HTTP/1.1 401 No\r\ncontent-length: 5\r\n\r\nhelloEXTRA", step, b) == "hello" && b.status == 401 && b.finished);
    assert(run("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\n\r\nuntil close", step, c) == "until close" && !c.finished && c.status == 200);
    assert(run("HTTP/1.1 204 None\r\nContent-Length: 0\r\n\r\n", step, d).empty() && d.finished);
  }
  for (size_t step = 1; step < 60; step++) {
    ClaudeStream c;  // the "JSON" here is type|text|tool|stop|error
    c.parse = [](const std::string &j, ClaudeEvent *e) {
      std::string *f[] = {&e->type, &e->text, &e->toolJson, &e->stop, &e->error};
      int i = 0;
      for (char ch : j) ch == '|' ? (void)i++ : (void)(*f[i] += ch);
      return true;
    };
    std::string raw = "event: x\ndata:d|Hel|||\n\ndata:d|lo|||\ndata:d||{\"a||\ndata:d||\":1}||\ndata:m|||tool_use|\n";
    for (size_t i = 0; i < raw.size(); i += step) c.feed(raw.data() + i, std::min(step, raw.size() - i));
    assert(c.text == "Hello" && c.toolJson == "{\"a\":1}" && c.stop == "tool_use");
  }
  Url u;
  assert(parseUrl("http://192.168.1.20:11434/v1/chat", &u) && !u.secure && u.host == "192.168.1.20" && u.port == 11434 && u.path == "/v1/chat");
  assert(parseUrl("https://api.openai.com/v1", &u) && u.secure && u.port == 443);
  assert(!parseUrl("ftp://x", &u) && !parseUrl("192.168.1.2", &u));
  assert(plainText("## Title\n**Bold** and `code`\n- one\n* two\n2 * 3 = 6, x**") == "Title\nBold and code\n\u2022 one\n\u2022 two\n2 * 3 = 6, x");
  assert(plainText("C# is a language") == "C# is a language");
  puts("ok");
}
