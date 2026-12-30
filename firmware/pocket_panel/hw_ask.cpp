// The Ask app: records a question, turns it into text, and streams the answer.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESP_I2S.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <atomic>
#include <math.h>
#include <string>
#include <vector>
#include "board.h"
#include "http_reply.h"
#include "hw.h"
#include "setup_link.h"

extern const uint8_t caStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t caEnd[] asm("_binary_x509_crt_bundle_end");

static const char *INSTRUCTIONS =
    "You are the assistant on a small wristwatch. The person may be curious or an expert, and asks in-depth questions, "
    "especially about mathematics, science, physics, history and terminology. Be accurate and genuinely explain: give the "
    "answer first, then the reasoning, mechanism, derivation or context that makes it clear, with key numbers, dates and "
    "definitions. Aim for 80 to 250 words, and go longer only when asked for more. If you are unsure or historians or "
    "scientists disagree, say so. Never invent facts or sources. The question was usually spoken, so allow for misheard "
    "words. Write plain text for a screen about 30 characters wide: short paragraphs, no Markdown, no tables, no LaTeX. "
    "Write maths with Unicode, such as x\u00B2, \u221A2, \u03C0, \u2264, \u222B.";

// Offered to Claude only once a Claude Code task is set up to receive requests.
static const char *REQUEST_TOOL =
    "{\"name\":\"request_feature\",\"description\":\"Prepare a change to this watch's own software, such as a new app, "
    "screen, setting or fix. Use it whenever the person asks to add, change, remove or fix something about the watch itself. "
    "The watch then shows the request and asks the person to approve it, and an approved request goes to Claude Code, which "
    "edits the watch's source code. Do not use it for ordinary questions. If the wish is too vague to build, ask one short "
    "question first instead of calling it.\",\"input_schema\":{\"type\":\"object\",\"properties\":{\"request\":{\"type\":"
    "\"string\",\"description\":\"The request in plain, complete sentences: what to build or change, where it appears, and "
    "how it behaves. Keep the person's meaning and add nothing they did not ask for. At most 120 words.\"}},\"required\":"
    "[\"request\"]}}";

// ---------- Keys ----------

struct AiConfig {
  std::string key, model;           // Claude API
  std::string sttKey;               // Deepgram, turns speech into text
  std::string fireUrl, fireToken;   // the Claude Code task that builds features
};
static AiConfig ai;

static void loadAi() {
  Preferences p;
  p.begin("ai", true);
  ai.key = p.getString("key", "").c_str();
  ai.model = p.getString("model", "claude-opus-5-6").c_str();
  ai.sttKey = p.getString("stt", "").c_str();
  ai.fireUrl = p.getString("fireurl", "").c_str();
  ai.fireToken = p.getString("firetok", "").c_str();
  p.end();
}

bool hwAskHasKey() { return !ai.key.empty(); }
bool aiHasSpeech() { return !ai.sttKey.empty(); }
bool aiHasBuilder() { return !ai.fireUrl.empty() && !ai.fireToken.empty(); }
const char *aiModel() { return ai.model.c_str(); }

// ---------- State shared with the interface ----------

static SemaphoreHandle_t lock;
static TaskHandle_t worker;
static AskState state = ASK_IDLE;
static std::atomic<uint32_t> job{0};  // raised to abandon whatever is running
static std::atomic<bool> finishNow{false};
static std::atomic<int> level{0};
static bool jobSpoken, jobSends;
static uint32_t version = 1;
static std::string question, answer;
struct Turn {
  std::string q, a;
};
static std::vector<Turn> history;

struct Lock {
  Lock() { xSemaphoreTake(lock, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(lock); }
};

AskState hwAskState() { return state; }
int hwAskLevel() { return level; }

bool hwAskRead(uint32_t *seen, char *q, int qSize, char *a, int aSize) {
  Lock l;
  if (*seen == version) return false;
  *seen = version;
  snprintf(q, qSize, "%s", question.c_str());
  snprintf(a, aSize, "%s", answer.c_str());
  return true;
}

// Apply a change only if this job has not been cancelled meanwhile.
static bool update(uint32_t mine, AskState s, const std::string *q = nullptr, const std::string *a = nullptr) {
  Lock l;
  if (mine != job) return false;
  state = s;
  if (q) question = *q;
  if (a) answer = *a;
  if (q || a) version++;
  return true;
}

static void failWith(uint32_t mine, const std::string &why) {
  Serial.printf("Ask: %s\n", why.c_str());
  update(mine, ASK_ERROR, nullptr, &why);
}

static void start(bool spoken, AskState first, const char *text) {
  {
    Lock l;
    job++;
    finishNow = false;
    level = 0;
    jobSpoken = spoken;
    jobSends = false;
    state = first;
    question = text;
    answer.clear();
    version++;
  }
  xTaskNotifyGive(worker);
}

void hwAskListen() { start(true, ASK_LISTENING, ""); }
void hwAskText(const char *text) { start(false, ASK_THINKING, text); }
void hwAskFinish() { finishNow = true; }

// Keeps the request on screen while it is being sent.
void hwAskSendRequest() {
  {
    Lock l;
    if (state != ASK_CONFIRM) return;
    job++;
    jobSpoken = false;
    jobSends = true;
    state = ASK_THINKING;
  }
  xTaskNotifyGive(worker);
}

void hwAskCancel() {
  Lock l;
  if (state == ASK_CONFIRM) {
    job++;
    state = ASK_DONE;
    answer = "Not sent.";
    version++;
    return;
  }
  if (state == ASK_IDLE || state == ASK_DONE || state == ASK_ERROR) return;
  job++;
  state = answer.empty() ? ASK_IDLE : ASK_DONE;
  if (answer.empty()) question.clear();
  version++;
}

void hwAskNewChat() {
  Lock l;
  job++;
  state = ASK_IDLE;
  question.clear();
  answer.clear();
  history.clear();
  version++;
}

// ---------- Sound ----------

#define RATE 16000
#define MAX_SECONDS 25
static I2SClass i2s;
static std::atomic<bool> chiming{false};

static bool soundBegin() {
  static bool ready = false;
  static SemaphoreHandle_t once = xSemaphoreCreateMutex();
  xSemaphoreTake(once, portMAX_DELAY);
  if (!ready) {
    i2s.setPins(PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_OUT, PIN_I2S_IN, PIN_I2S_MCLK);
    ready = i2s.begin(I2S_MODE_STD, RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO) && codecBegin();
    if (!ready) i2s.end();
  }
  xSemaphoreGive(once);
  return ready;
}

static void chimeTask(void *) {
  if (soundBegin()) {
    digitalWrite(PIN_AMP, HIGH);
    static int16_t out[320 * 2];
    float phase = 0;
    for (uint32_t block = 0; chiming; block++) {
      uint32_t step = block % 50;  // one second: two notes, then a rest
      float hz = step < 8 ? 880 : step < 16 ? 1175 : 0;
      for (int i = 0; i < 320; i++) {
        phase += 2 * PI * hz / RATE;
        if (phase > 2 * PI) phase -= 2 * PI;
        out[i * 2] = out[i * 2 + 1] = hz ? (int16_t)(sinf(phase) * 12000) : 0;
      }
      i2s.write((uint8_t *)out, sizeof(out));
    }
    digitalWrite(PIN_AMP, LOW);
  }
  chiming = false;
  vTaskDelete(NULL);
}

void hwChime(bool on) {
  if (on && !chiming.exchange(true)) xTaskCreatePinnedToCore(chimeTask, "chime", 4096, NULL, 3, NULL, 0);
  if (!on) chiming = false;
}

static void wavHeader(uint8_t *h, uint32_t bytes) {
  auto put = [&](int at, uint32_t v, int n) {
    for (int i = 0; i < n; i++) h[at + i] = v >> (8 * i);
  };
  memcpy(h, "RIFF....WAVEfmt ", 16);
  put(4, bytes + 36, 4);
  put(16, 16, 4);
  put(20, 1, 2);
  put(22, 1, 2);
  put(24, RATE, 4);
  put(28, RATE * 2, 4);
  put(32, 2, 2);
  put(34, 16, 2);
  memcpy(h + 36, "data", 4);
  put(40, bytes, 4);
}

// Records until the person stops talking. Returns a WAV file in *wav, or false
// after reporting the problem. *wav stays null when nobody spoke.
static bool record(uint32_t mine, uint8_t **wav, size_t *size) {
  *wav = nullptr;
  if (!soundBegin()) {
    failWith(mine, "The microphone didn't start. Tap the keyboard to type instead.");
    return false;
  }
  const size_t maxSamples = RATE * MAX_SECONDS;
  uint8_t *file = (uint8_t *)ps_malloc(44 + maxSamples * 2);
  if (!file) {
    failWith(mine, "Not enough memory to record. Restart the watch and try again.");
    return false;
  }
  int16_t *pcm = (int16_t *)(file + 44);
  static int16_t in[320 * 2];  // 20 ms, stereo
  size_t count = 0;
  float floorLevel = 0;
  int loud = 0, quiet = 0, peak = 0;
  bool heard = false;
  for (int block = 0; mine == job && !finishNow && count + 320 <= maxSamples; block++) {
    if (i2s.readBytes((char *)in, sizeof(in)) != sizeof(in)) {
      free(file);
      failWith(mine, "The microphone stopped responding. Tap the keyboard to type instead.");
      return false;
    }
    if (block < 10) continue;  // old sound still in the buffer
    float mean = 0, power = 0;
    for (int i = 0; i < 320; i++) mean += in[i * 2];
    mean /= 320;
    for (int i = 0; i < 320; i++) {
      int16_t v = in[i * 2];
      pcm[count++] = v;
      power += (v - mean) * (v - mean);
      if (abs(v) > peak) peak = abs(v);
    }
    float rms = sqrtf(power / 320);
    level = constrain((int)(rms / 30), 0, 100);
    // Follow the background: quickly down, slowly up.
    if (floorLevel == 0) floorLevel = rms;
    floorLevel += (rms - floorLevel) * (rms < floorLevel ? 0.3f : 0.004f);
    if (rms > max(floorLevel * 2.5f, 120.0f)) {
      quiet = 0;
      if (++loud >= 6) heard = true;
    } else {
      loud = 0;
      quiet++;
    }
    if (heard && quiet > 75) break;               // 1.5 s of silence after speech
    if (!heard && block > 10 + 50 * 8) break;     // nobody spoke for 8 s
  }
  level = 0;
  if (mine != job || (!heard && !finishNow) || count < RATE / 3) {
    free(file);
    return true;
  }
  // Bring quiet recordings up to a useful volume.
  float gain = peak > 0 ? min(8.0f, 26000.0f / peak) : 1;
  if (gain > 1)
    for (size_t i = 0; i < count; i++) pcm[i] = (int16_t)(pcm[i] * gain);
  wavHeader(file, count * 2);
  *wav = file;
  *size = 44 + count * 2;
  return true;
}

// ---------- Talking to the service ----------

struct Part {
  const uint8_t *data;
  size_t size;
};

// Sends a POST and passes the reply to onBody. Returns the HTTP status, 0 if
// the service could not be reached, or -1 if cancelled.
static int post(uint32_t mine, const std::string &address, const std::string &headers, const std::vector<Part> &body,
                std::function<void(int, const char *, size_t)> onBody) {
  Url url;
  if (!parseUrl(address, &url)) return 0;
  NetworkClientSecure tls;
  NetworkClient plain;
  NetworkClient *net = &plain;
  if (url.secure) {
    tls.setCACertBundle(caStart, caEnd - caStart);
    tls.setHandshakeTimeout(15);
    net = &tls;
  }
  if (!net->connect(url.host.c_str(), url.port, 12000)) return mine == job ? 0 : -1;
  size_t total = 0;
  for (auto &p : body) total += p.size;
  std::string head = "POST " + url.path + " HTTP/1.1\r\nHost: " + url.host + "\r\n" + headers +
                     "Content-Length: " + std::to_string(total) + "\r\nConnection: close\r\n";
  head += "\r\n";
  if (net->write((const uint8_t *)head.data(), head.size()) != head.size()) return 0;
  for (auto &p : body)
    for (size_t at = 0; at < p.size;) {
      if (mine != job) return -1;
      size_t n = net->write(p.data + at, min((size_t)4096, p.size - at));
      if (!n) return 0;
      at += n;
    }
  HttpReply reply;
  reply.onBody = [&](const char *d, size_t n) { onBody(reply.status, d, n); };
  static char buf[1024];
  uint32_t last = millis();
  while (!reply.finished) {
    if (mine != job) return -1;
    int n = net->available();
    if (n > 0) {
      n = net->read((uint8_t *)buf, min(n, (int)sizeof(buf)));
      if (n > 0) {
        reply.feed(buf, n);
        last = millis();
      }
    } else if (!net->connected()) {
      break;
    } else if (millis() - last > 120000) {  // hard questions can take a while
      return 0;
    } else {
      delay(10);
    }
  }
  return reply.headersDone ? reply.status : 0;
}

static std::string explain(int status, const std::string &body, const char *who) {
  std::string name = who;
  if (status == 0) return "Couldn't reach " + name + ". Check the Wi-Fi and try again.";
  if (status == 401 || status == 403) return name + " refused the key. Enter it again with Set up watch.";
  if (status == 429) return name + " says you've reached a limit. Wait a minute, or check your plan and credit there.";
  if (status >= 500) return name + " is busy or having trouble. Try again in a minute.";
  JsonDocument d;
  std::string detail;
  if (!deserializeJson(d, body)) {
    const char *m = d["error"]["message"];
    if (!m) m = d["err_msg"];
    if (m) detail = m;
  }
  if (detail.size() > 220) detail.resize(220);
  return name + " said no (" + std::to_string(status) + "). " + detail;
}

static bool transcribe(uint32_t mine, const uint8_t *wav, size_t size, std::string *text) {
  std::string body;
  int status = post(mine, "https://api.deepgram.com/v1/listen?model=nova-3&smart_format=true",
                    "Authorization: Token " + ai.sttKey + "\r\nContent-Type: audio/wav\r\n", {{wav, size}},
                    [&](int, const char *d, size_t n) {
                      if (body.size() < 60000) body.append(d, n);
                    });
  if (status == -1) return false;
  JsonDocument d, only;
  only["results"]["channels"][0]["alternatives"][0]["transcript"] = true;
  if (status != 200 || deserializeJson(d, body, DeserializationOption::Filter(only))) {
    failWith(mine, explain(status == 200 ? 500 : status, body, "Deepgram"));
    return false;
  }
  *text = d["results"]["channels"][0]["alternatives"][0]["transcript"] | "";
  if (text->size() > 390) text->resize(390);
  if (text->empty()) {
    failWith(mine, "I didn't catch that. Tap the microphone and try again.");
    return false;
  }
  return true;
}

static void remember(const std::string &q, const std::string &a) {
  Lock l;
  history.push_back({q, a});
  if (history.size() > 4) history.erase(history.begin());  // enough for follow-up questions
}

static void think(uint32_t mine, const std::string &q) {
  std::string request;
  {
    JsonDocument d;
    d["model"] = ai.model;
    d["stream"] = true;
    d["max_tokens"] = 8000;
    d["output_config"]["effort"] = "medium";
    std::string system = INSTRUCTIONS;
    if (aiHasBuilder()) {
      JsonDocument tool;
      deserializeJson(tool, REQUEST_TOOL);
      d["tools"][0] = tool;
    } else {
      system += " If asked to change the watch's own software, explain that building features by voice has to be switched on "
                "first, under Set up watch on the CWatch flasher page.";
    }
    struct tm t;
    if (hwTime(&t)) {
      char day[48];
      strftime(day, sizeof(day), " Today is %A, %d %B %Y.", &t);
      system += day;
    }
    d["system"] = system;
    JsonArray m = d["messages"].to<JsonArray>();
    auto add = [&](const char *role, const std::string &text) {
      JsonObject o = m.add<JsonObject>();
      o["role"] = role;
      o["content"] = text;
    };
    Lock l;
    for (auto &h : history) {
      add("user", h.q);
      add("assistant", h.a);
    }
    add("user", q);
    serializeJson(d, request);
  }

  ClaudeStream stream;
  std::string errorBody;
  uint32_t shown = 0;
  stream.parse = [](const std::string &json, ClaudeEvent *e) {
    JsonDocument d;
    if (deserializeJson(d, json)) return false;
    e->type = d["type"] | "";
    e->text = d["delta"]["text"] | "";
    e->toolJson = d["delta"]["partial_json"] | "";
    e->stop = d["delta"]["stop_reason"] | "";
    e->error = d["error"]["message"] | "";
    return true;
  };
  int status = post(mine, "https://api.anthropic.com/v1/messages",
                    "x-api-key: " + ai.key + "\r\nanthropic-version: 2026-10-21\r\nContent-Type: application/json\r\n",
                    {{(const uint8_t *)request.data(), request.size()}}, [&](int code, const char *d, size_t n) {
                      if (code != 200) {
                        if (errorBody.size() < 4000) errorBody.append(d, n);
                        return;
                      }
                      stream.feed(d, n);
                      if (!stream.text.empty() && millis() - shown > 250) {
                        shown = millis();
                        std::string text = plainText(stream.text);
                        update(mine, ASK_ANSWERING, nullptr, &text);
                      }
                    });
  if (status == -1) return;
  if (status != 200) {
    failWith(mine, explain(status, errorBody, "Claude"));
    return;
  }
  if (!stream.toolJson.empty()) {
    JsonDocument d;
    const char *wish = deserializeJson(d, stream.toolJson) ? nullptr : d["request"].as<const char *>();
    if (wish && wish[0]) {
      std::string text = wish;
      if (text.size() > 2000) text.resize(2000);
      update(mine, ASK_CONFIRM, nullptr, &text);
      return;
    }
  }
  std::string text = plainText(stream.text);
  if (text.empty()) {
    if (stream.stop == "refusal") text = "Claude can't help with that one. Try asking about something else.";
    else if (!stream.error.empty()) text = "Claude had trouble: " + stream.error;
    else text = "No answer came back. Try again, or ask in a simpler way.";
    failWith(mine, text);
    return;
  }
  if (stream.stop.empty()) text += "\n\n(The connection dropped before the end.)";
  if (update(mine, ASK_DONE, nullptr, &text)) remember(q, text);
}

// Starts the person's own Claude Code task with the request they approved.
static void sendRequest(uint32_t mine, const std::string &q, const std::string &wish) {
  std::string request, body;
  JsonDocument d;
  d["text"] = "Feature request, spoken on the watch and approved there: " + wish;
  serializeJson(d, request);
  int status = post(mine, ai.fireUrl, "Authorization: Bearer " + ai.fireToken + "\r\nanthropic-version: 2026-10-21\r\nContent-Type: application/json\r\n",
                    {{(const uint8_t *)request.data(), request.size()}}, [&](int, const char *p, size_t n) {
                      if (body.size() < 4000) body.append(p, n);
                    });
  if (status == -1) return;
  if (status != 200) {
    // Not retried: every call that gets through starts another piece of work.
    failWith(mine, explain(status, body, "Claude Code"));
    return;
  }
  std::string text = "Sent. Claude is working on it:\n\n" + wish + "\n\nWatch it, and approve the change, at claude.ai/code.";
  if (update(mine, ASK_DONE, nullptr, &text)) remember(q, "I sent this feature request to Claude Code: " + wish);
}

static void askTask(void *) {
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    uint32_t mine;
    bool spoken;
    bool sends;
    std::string q, wish;
    {
      Lock l;
      mine = job;
      sends = jobSends;
      wish = answer;
      spoken = jobSpoken;
      q = question;
      if (state != ASK_LISTENING && state != ASK_THINKING) continue;
    }
    if (sends) {
      sendRequest(mine, q, wish);
      continue;
    }
    if (spoken && !aiHasSpeech()) {
      failWith(mine, "To talk instead of type, add a Deepgram key with Set up watch. For now, tap the keyboard.");
      continue;
    }
    if (spoken) {
      uint8_t *wav = nullptr;
      size_t size = 0;
      if (!record(mine, &wav, &size)) continue;
      if (!wav) {
        update(mine, ASK_IDLE);
        continue;
      }
      update(mine, ASK_HEARING);
      bool ok = transcribe(mine, wav, size, &q);
      free(wav);
      if (!ok || !update(mine, ASK_THINKING, &q)) continue;
    }
    think(mine, q);
  }
}

void askBegin() {
  lock = xSemaphoreCreateMutex();
  loadAi();
  xTaskCreatePinnedToCore(askTask, "ask", 16384, NULL, 2, &worker, 0);
}

// Called when new settings arrive over USB. An empty value keeps the old one.
bool aiConfigure(const char *key, const char *model, const char *stt, const char *fireUrl, const char *fireToken) {
  // The task token must only ever go to Anthropic.
  if (fireUrl[0] && strncmp(fireUrl, "https://api.anthropic.com/", 26) != 0) return false;
  Preferences p;
  p.begin("ai", false);
  if (key[0]) p.putString("key", key);
  if (model[0]) p.putString("model", model);
  if (stt[0]) p.putString("stt", stt);
  if (fireUrl[0]) p.putString("fireurl", fireUrl);
  if (fireToken[0]) p.putString("firetok", fireToken);
  p.end();
  hwAskNewChat();
  Lock l;
  loadAi();
  return true;
}

void aiForget() {
  Preferences p;
  p.begin("ai", false);
  p.clear();
  p.end();
  hwAskNewChat();
  Lock l;
  loadAi();
}
