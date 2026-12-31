// Pieces the sketch starts and the USB setup changes.
#pragma once
#include <stdint.h>
#include <time.h>

void askBegin();
bool aiConfigure(const char *key, const char *model, const char *fireUrl, const char *fireToken);
void aiForget();
bool aiHasBuilder();
const char *aiModel();

void updateLoop();

void stepsBegin();
void stepsLoop();

void mirrorBegin();
void mirrorCapture(int x, int y, int w, int h, const uint16_t *px);
bool mirrorTouchState(int16_t *x, int16_t *y, bool *down);
bool mirrorAwake();

// SD card kept mounted while something is using it (hw_card.cpp).
bool hwSdHold();
void hwSdRelease();
const char *hwSdPath();

// Upload routes, handled by hw_reader.cpp and called from the web server.
#include <WiFiClient.h>
bool uploadHandle(WiFiClient &c, const char *reqHead);

void wifiBegin();
void wifiLoop();
void timeSet(time_t utc);
void timeZoneSet(const char *posix);
