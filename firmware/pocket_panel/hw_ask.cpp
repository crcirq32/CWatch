// The Ask app: records a question, turns it into text, and streams the answer.
// Both steps use open models hosted by Groq, with one free key.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESP_I2S.h>
#include <Preferences.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <math.h>
#include <string>
#include <vector>
#include "board.h"
#include "http_reply.h"
#include "hw.h"
#include "setup_link.h"
#include "web.h"

static const char *INSTRUCTIONS =
    "You are the assistant on a small wristwatch. The person may be curious or an expert, and asks in-depth questions, "
    "especially about mathematics, science, physics, history and terminology. Be accurate and genuinely explain: give the "
    "answer first, then the reasoning, mechanism, derivation or context that makes it clear, with key numbers, dates and "
    "definitions. Aim for 80 to 250 words, and go longer only when asked for more. If you are unsure or historians or "
    "scientists disagree, say so. Never invent facts or sources. The question was usually spoken, so allow for misheard "
    "words. Write plain text for a screen about 30 characters wide: short paragraphs, no Markdown, no tables, no LaTeX. "
    "Write maths with Unicode, such as x\u00B2, \u221A2, \u03C0, \u2264, \u222B.";

// Offered to the model only once a Claude Code task is set up to receive requests.
static const char *REQUEST_TOOL =
    "{\"type\":\"function\",\"function\":{\"name\":\"request_feature\",\"description\":\"Prepare a change to this watch's own "
    "software, such as a new app, screen, setting or fix. Use it only when the person asks to add, change, remove or fix "
    "something about the watch itself. The watch then shows the request and asks the person to approve it. Never use it for "
    "ordinary questions. If the wish is too vague to build, ask one short question first instead.\",\"parameters\":{\"type\":"
    "\"object\",\"properties\":{\"request\":{\"type\":\"string\",\"description\":\"The request in plain, complete sentences: "
    "what to build or change, where it appears, and how it behaves. Keep the person's meaning and add nothing they did not "
    "ask for. At most 120 words.\"}},\"required\":[\"request\"]}}}";

// ---------- Keys ----------

#define GROQ "https://api.groq.com/openai/v1"
#define DEFAULT_MODEL "qwen/qwen3.8-27b"

struct AiConfig {
  std::string key, model;
  std::string fireUrl, fireToken;  // the Claude Code task that builds features
};
static AiConfig ai;

static void loadAi() {
  Preferences p;
  p.begin("ai", false);
  if (p.getString("service", "") != "groq") {
    // Earlier versions kept Claude and Deepgram keys. They are no longer used.
    p.remove("key");
    p.remove("stt");
    p.remove("model");
    p.putString("service", "groq");
  }
  ai.key = p.getString("key", "").c_str();
  ai.model = p.getString("model", DEFAULT_MODEL).c_str();
  ai.fireUrl = p.getString("fireurl", "").c_str();
  ai.fireToken = p.getString("firetok", "").c_str();
  p.end();
}

bool hwAskHasKey() { return !ai.key.empty(); }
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

static SemaphoreHandle_t audioMx = nullptr;  // only one thing uses the speaker at a time

static bool soundBegin() {
  static bool ready = false;
  static SemaphoreHandle_t once = xSemaphoreCreateMutex();
  xSemaphoreTake(once, portMAX_DELAY);
  if (!audioMx) audioMx = xSemaphoreCreateMutex();
  if (!ready) {
    i2s.setPins(PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_OUT, PIN_I2S_IN, PIN_I2S_MCLK);
    ready = i2s.begin(I2S_MODE_STD, RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO) && codecBegin();
    if (ready) codecVolume(settings.volume);
    if (!ready) i2s.end();
  }
  xSemaphoreGive(once);
  return ready;
}

static void chimeTask(void *) {
  if (soundBegin()) {
    xSemaphoreTake(audioMx, portMAX_DELAY);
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
    xSemaphoreGive(audioMx);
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

static int post(uint32_t mine, const std::string &address, const std::string &headers, const std::vector<Part> &body,
                std::function<void(int, const char *, size_t)> onBody) {
  return webRequest("POST", address, headers, body, onBody, [mine]() { return mine != job; });
}

static std::string explain(int status, const std::string &body, const char *who) {
  std::string name = who;
  if (status == 0) return "Couldn't reach " + name + ". Check the Wi-Fi and try again.";
  if (status == 401 || status == 403) return name + " refused the key. Enter it again with Set up watch.";
  if (status == 429) return name + " says you've reached the free limit. Wait a minute and try again. There is a daily limit too.";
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
  const std::string edge = "----cwatch7d1f";
  std::string before = "--" + edge + "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\nwhisper-large-v3\r\n--" + edge +
                       "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"q.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
  std::string after = "\r\n--" + edge + "--\r\n", body;
  int status = post(mine, GROQ "/audio/transcriptions",
                    "Authorization: Bearer " + ai.key + "\r\nContent-Type: multipart/form-data; boundary=" + edge + "\r\n",
                    {{(const uint8_t *)before.data(), before.size()}, {wav, size}, {(const uint8_t *)after.data(), after.size()}},
                    [&](int, const char *d, size_t n) {
                      if (body.size() < 8000) body.append(d, n);
                    });
  if (status == -1) return false;
  JsonDocument d;
  if (status != 200 || deserializeJson(d, body)) {
    failWith(mine, explain(status == 200 ? 500 : status, body, "Groq"));
    return false;
  }
  *text = d["text"] | "";
  size_t a = text->find_first_not_of(" \n"), b = text->find_last_not_of(" \n");
  *text = a == std::string::npos ? "" : text->substr(a, b - a + 1);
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
    // The free plan allows 8,000 tokens a minute, counting this allowance.
    d["max_completion_tokens"] = 4000;
    if (ai.model.compare(0, 4, "qwen") == 0) {
      d["reasoning_effort"] = "low";
      d["reasoning_format"] = "hidden";
    } else {
      d["reasoning_effort"] = "medium";
      d["include_reasoning"] = false;
    }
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
    JsonArray m = d["messages"].to<JsonArray>();
    auto add = [&](const char *role, const std::string &text) {
      JsonObject o = m.add<JsonObject>();
      o["role"] = role;
      o["content"] = text;
    };
    add("system", system);
    Lock l;
    for (auto &h : history) {
      add("user", h.q);
      add("assistant", h.a);
    }
    add("user", q);
    serializeJson(d, request);
  }

  ChatStream stream;
  std::string errorBody;
  uint32_t shown = 0;
  stream.parse = [](const std::string &json, ChatEvent *e) {
    JsonDocument d;
    if (deserializeJson(d, json)) return false;
    JsonVariant c = d["choices"][0];
    e->text = c["delta"]["content"] | "";
    e->toolJson = c["delta"]["tool_calls"][0]["function"]["arguments"] | "";
    e->stop = c["finish_reason"] | "";
    e->error = d["error"]["message"] | "";
    return true;
  };
  int status = post(mine, GROQ "/chat/completions", "Authorization: Bearer " + ai.key + "\r\nContent-Type: application/json\r\n",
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
    failWith(mine, explain(status, errorBody, "Groq"));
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
    if (!stream.error.empty()) text = "Groq had trouble: " + stream.error;
    else if (stream.stop == "length") text = "That one needed too much thinking for the free plan. Try a narrower question.";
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
bool aiConfigure(const char *key, const char *model, const char *fireUrl, const char *fireToken) {
  // The task token must only ever go to Anthropic.
  if (fireUrl[0] && strncmp(fireUrl, "https://api.anthropic.com/", 26) != 0) return false;
  Preferences p;
  p.begin("ai", false);
  if (key[0]) p.putString("key", key);
  if (model[0]) p.putString("model", model);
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

// ---------- Read aloud (text to speech) ----------
// Groq's /audio/speech turns text into a WAV. We ask for 16 kHz so it matches
// the speaker's I2S and needs no resampling, then play it through the codec.
// Long text is spoken a sentence-sized piece at a time so it starts quickly and
// stops promptly.

#define SPEAK_CHUNK 280

static std::atomic<int> speakJob{0};
static std::atomic<SpeakState> sState{SPEAK_IDLE};
static std::atomic<int> sPct{0};
static char sProblem[96];
static std::string sText;

SpeakState hwSpeakState() { return sState; }
int hwSpeakProgress() { return sPct; }
const char *hwSpeakProblem() { return sProblem; }

static std::string jsonString(const std::string &s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else if ((unsigned char)c < 0x20) { }  // drop other control bytes
    else o += c;
  }
  return o + "\"";
}

// Split text into pieces of at most SPEAK_CHUNK bytes, breaking at sentence ends
// or spaces so words stay whole.
static std::vector<std::string> intoChunks(const std::string &t) {
  std::vector<std::string> out;
  size_t i = 0, n = t.size();
  while (i < n) {
    size_t end = i + SPEAK_CHUNK;
    if (end >= n) { out.push_back(t.substr(i)); break; }
    size_t cut = end;
    for (size_t j = end; j > i + 40; j--) {
      char c = t[j];
      if (c == '.' || c == '!' || c == '?' || c == '\n') { cut = j + 1; break; }
      if (cut == end && c == ' ') cut = j;
    }
    out.push_back(t.substr(i, cut - i));
    i = cut;
  }
  return out;
}

static bool fetchSpeech(uint32_t mine, const std::string &chunk, uint8_t **out, size_t *outLen) {
  std::string body = "{\"model\":\"playai-tts\",\"voice\":\"Fritz-PlayAI\",\"input\":" + jsonString(chunk) +
                     ",\"response_format\":\"wav\",\"sample_rate\":16000}";
  uint8_t *buf = nullptr;
  size_t cap = 0, len = 0;
  bool oom = false;
  int status = post(mine, GROQ "/audio/speech", "Authorization: Bearer " + ai.key + "\r\nContent-Type: application/json\r\n",
                    {{(const uint8_t *)body.data(), body.size()}}, [&](int code, const char *d, size_t n) {
                      if (code != 200 || oom) return;
                      if (len + n > cap) {
                        size_t want = (len + n) * 2 + 8192;
                        uint8_t *bigger = (uint8_t *)heap_caps_realloc(buf, want, MALLOC_CAP_SPIRAM);
                        if (!bigger) { oom = true; return; }
                        buf = bigger;
                        cap = want;
                      }
                      memcpy(buf + len, d, n);
                      len += n;
                    });
  if (status == -1 || oom) { free(buf); return false; }
  if (status != 200 || !buf || len < 64) {
    std::string b((char *)(buf ? buf : (uint8_t *)""), buf ? min(len, (size_t)200) : 0);
    snprintf(sProblem, sizeof(sProblem), "%s", explain(status == 200 ? 500 : status, b, "Groq").c_str());
    free(buf);
    return false;
  }
  *out = buf;
  *outLen = len;
  return true;
}

// Find the fmt and data chunks in a WAV and play the samples, resampling to the
// 16 kHz stereo the I2S runs at. Mono is sent to both channels.
static void playWav(uint32_t mine, const uint8_t *buf, size_t len) {
  if (len < 44 || memcmp(buf, "RIFF", 4) != 0) return;
  uint32_t rate = 16000;
  uint16_t channels = 1, bits = 16;
  size_t dataAt = 0, dataLen = 0;
  size_t at = 12;
  while (at + 8 <= len) {
    uint32_t sz = buf[at + 4] | buf[at + 5] << 8 | buf[at + 6] << 16 | (uint32_t)buf[at + 7] << 24;
    if (memcmp(buf + at, "fmt ", 4) == 0 && at + 24 <= len) {
      channels = buf[at + 10] | buf[at + 11] << 8;
      rate = buf[at + 12] | buf[at + 13] << 8 | buf[at + 14] << 16 | (uint32_t)buf[at + 15] << 24;
      bits = buf[at + 22] | buf[at + 23] << 8;
    } else if (memcmp(buf + at, "data", 4) == 0) {
      dataAt = at + 8;
      dataLen = min((size_t)sz, len - dataAt);
      break;
    }
    at += 8 + sz + (sz & 1);
  }
  if (!dataAt || bits != 16 || channels < 1 || channels > 2 || rate < 4000) return;
  const int16_t *pcm = (const int16_t *)(buf + dataAt);
  size_t frames = dataLen / 2 / channels;
  double step = (double)rate / RATE, pos = 0;
  static int16_t block[256 * 2];
  digitalWrite(PIN_AMP, HIGH);
  while (mine == speakJob) {
    int filled = 0;
    for (; filled < 256; filled++) {
      size_t idx = (size_t)pos;
      if (idx >= frames) break;
      int16_t s = channels == 2 ? pcm[idx * 2] : pcm[idx];
      block[filled * 2] = block[filled * 2 + 1] = s;
      pos += step;
    }
    if (filled == 0) break;
    i2s.write((uint8_t *)block, filled * 4);
  }
  digitalWrite(PIN_AMP, LOW);
}

static void speakTask(void *) {
  uint32_t mine = speakJob;
  if (!soundBegin()) {
    snprintf(sProblem, sizeof(sProblem), "The speaker didn't start.");
    if (mine == speakJob) sState = SPEAK_ERROR;
    vTaskDelete(NULL);
    return;
  }
  std::vector<std::string> chunks = intoChunks(sText);
  int total = chunks.size();
  for (int i = 0; i < total && mine == speakJob; i++) {
    sState = SPEAK_FETCHING;
    uint8_t *wav = nullptr;
    size_t wl = 0;
    if (!fetchSpeech(mine, chunks[i], &wav, &wl)) {
      if (mine == speakJob) sState = SPEAK_ERROR;
      vTaskDelete(NULL);
      return;
    }
    if (mine != speakJob) { free(wav); break; }
    sState = SPEAK_PLAYING;
    xSemaphoreTake(audioMx, portMAX_DELAY);
    playWav(mine, wav, wl);
    xSemaphoreGive(audioMx);
    free(wav);
    sPct = (i + 1) * 100 / total;
  }
  if (mine == speakJob) sState = SPEAK_IDLE;
  vTaskDelete(NULL);
}

void hwSpeak(const char *text) {
  if (!text || !text[0]) return;
  if (!hwAskHasKey()) {
    snprintf(sProblem, sizeof(sProblem), "Set up the watch with a key first.");
    sState = SPEAK_ERROR;
    return;
  }
  if (hwAskState() == ASK_LISTENING || hwAskState() == ASK_HEARING) {
    snprintf(sProblem, sizeof(sProblem), "Finish the question first.");
    sState = SPEAK_ERROR;
    return;
  }
  speakJob++;  // abandon any run in progress
  sText = text;
  sPct = 0;
  sProblem[0] = 0;
  sState = SPEAK_FETCHING;
  if (xTaskCreatePinnedToCore(speakTask, "speak", 8192, NULL, 1, NULL, 0) != pdPASS) {
    snprintf(sProblem, sizeof(sProblem), "Not enough memory to read aloud.");
    sState = SPEAK_ERROR;
  }
}

void hwSpeakStop() {
  speakJob++;
  sState = SPEAK_IDLE;
}

void hwSetVolume(int v) {
  settings.volume = v < 0 ? 0 : v > 100 ? 100 : v;
  codecVolume(settings.volume);  // the codec is on I2C from boot, so this is safe anytime
}
