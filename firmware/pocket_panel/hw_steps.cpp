// Step counter. Reads the motion sensor a few times a second and counts the
// up-and-down bounce of walking. The count is kept for the day and resets at
// midnight. Sampling happens in the main loop, so it shares I2C with the screen.
#include <Arduino.h>
#include <Preferences.h>
#include <math.h>
#include "board.h"
#include "hw.h"
#include "setup_link.h"

static bool ok = false;
static int steps = 0, day = -1;
static uint32_t lastSample = 0, lastStep = 0;
static float gravity = 1.0f;
static bool rising = false;

bool hwStepsAvailable() { return ok; }
int hwSteps() { return steps; }
int hwStepGoal() { return 8000; }

static void save() {
  Preferences p;
  p.begin("steps", false);
  p.putInt("n", steps);
  p.putInt("day", day);
  p.end();
}

void stepsBegin() {
  ok = imuBegin();
  Preferences p;
  p.begin("steps", true);
  steps = p.getInt("n", 0);
  day = p.getInt("day", -1);
  p.end();
}

void stepsLoop() {
  if (!ok) return;
  uint32_t now = millis();
  struct tm t;
  if (hwTime(&t)) {
    if (day < 0) day = t.tm_yday;
    else if (t.tm_yday != day) { day = t.tm_yday; steps = 0; save(); }  // a new day
  }
  if (now - lastSample < 40) return;  // about 25 readings a second
  lastSample = now;
  float x, y, z;
  if (!imuReadAccel(&x, &y, &z)) return;
  float mag = sqrtf(x * x + y * y + z * z);
  gravity += (mag - gravity) * 0.08f;  // slow average tracks which way is down
  float swing = mag - gravity;
  // A step is a clear upward bump followed by a dip, no faster than real strides.
  if (!rising && swing > 0.11f) {
    rising = true;
  } else if (rising && swing < -0.05f) {
    rising = false;
    if (now - lastStep > 260) {
      steps++;
      lastStep = now;
      if (steps % 25 == 0) save();
    }
  }
}
