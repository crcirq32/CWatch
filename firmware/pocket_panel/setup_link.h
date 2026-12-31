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

void wifiBegin();
void wifiLoop();
void timeSet(time_t utc);
void timeZoneSet(const char *posix);
