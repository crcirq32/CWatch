#include "board.h"
#include <Wire.h>
#include "hw.h"

#define ADDR_CST820 0x15    // touch, V2 boards
#define ADDR_FT3168 0x38    // touch, V1 boards
#define ADDR_EXPANDER 0x20  // TCA9554, drives the display and touch resets
#define ADDR_PMU 0x34       // AXP2101 battery and power chip
#define ADDR_RTC 0x51       // PCF85063 clock
#define ADDR_IMU 0x6B       // QMI8658 motion sensor
#define ADDR_CODEC 0x18     // ES8311 sound

BoardRev boardRev = BOARD_UNKNOWN;

static bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

static bool i2cWrite(uint8_t addr, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

// Several tasks use I2C, so a read and its reply must not be interleaved.
static SemaphoreHandle_t i2cLock;

static bool i2cRead(uint8_t addr, uint8_t reg, uint8_t *out, uint8_t len) {
  xSemaphoreTake(i2cLock, portMAX_DELAY);
  Wire.beginTransmission(addr);
  Wire.write(reg);
  bool ok = Wire.endTransmission(false) == 0 && Wire.requestFrom(addr, len) == len;
  for (uint8_t i = 0; ok && i < len; i++) out[i] = Wire.read();
  xSemaphoreGive(i2cLock);
  return ok;
}

void boardBegin() {
  i2cLock = xSemaphoreCreateMutex();
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  // Expander outputs 0 to 2 reset the display and touch chips. Pulse them low.
  i2cWrite(ADDR_EXPANDER, 0x01, 0x00);
  i2cWrite(ADDR_EXPANDER, 0x03, 0xF8);
  delay(20);
  i2cWrite(ADDR_EXPANDER, 0x01, 0x07);
  delay(50);
  // V1 and V2 use different touch chips, so the one that answers names the board.
  for (int i = 0; i < 50 && boardRev == BOARD_UNKNOWN; i++) {
    if (i2cPresent(ADDR_CST820)) boardRev = BOARD_V2;
    else if (i2cPresent(ADDR_FT3168)) boardRev = BOARD_V1;
    else delay(10);
  }
}

// QMI8658, accelerometer only: +/-4g at 125 Hz. 8192 raw units per g.
bool imuBegin() {
  uint8_t who;
  if (!i2cRead(ADDR_IMU, 0x00, &who, 1) || who != 0x05) return false;
  i2cWrite(ADDR_IMU, 0x60, 0xB0);  // reset
  delay(20);
  i2cWrite(ADDR_IMU, 0x02, 0x40);  // CTRL1: read several registers in one go
  i2cWrite(ADDR_IMU, 0x03, 0x16);  // CTRL2: accelerometer +/-4g, 125 Hz
  i2cWrite(ADDR_IMU, 0x08, 0x01);  // CTRL7: turn the accelerometer on
  delay(20);
  return true;
}

bool imuReadAccel(float *x, float *y, float *z) {
  uint8_t d[6];
  if (!i2cRead(ADDR_IMU, 0x35, d, 6)) return false;
  *x = (int16_t)(d[0] | d[1] << 8) / 8192.0f;
  *y = (int16_t)(d[2] | d[3] << 8) / 8192.0f;
  *z = (int16_t)(d[4] | d[5] << 8) / 8192.0f;
  return true;
}

void cardPinHigh() {
  i2cWrite(ADDR_EXPANDER, 0x01, 0x87);  // resets stay released, pin 7 high
  i2cWrite(ADDR_EXPANDER, 0x03, 0x78);
}

const char *hwBoardName() {
  return boardRev == BOARD_V1 ? "V1 / SH8601" : boardRev == BOARD_V2 ? "V2 / CO5300" : "unknown";
}

// Both touch chips report the first finger in registers 0x02 to 0x06.
bool touchRead(int16_t *x, int16_t *y) {
  uint8_t r[5];
  if (!i2cRead(boardRev == BOARD_V1 ? ADDR_FT3168 : ADDR_CST820, 0x02, r, sizeof(r))) return false;
  uint8_t fingers = r[0] & 0x0F;
  if (fingers == 0 || fingers > 2) return false;
  *x = constrain(((r[1] & 0x0F) << 8) | r[2], 0, SCREEN_W - 1);
  *y = constrain(((r[3] & 0x0F) << 8) | r[4], 0, SCREEN_H - 1);
  return true;
}

// The screens ask for the battery often, so only read the chip every few seconds.
static int batteryNow = -1;
static bool chargingNow = false;
static uint32_t batteryAt = 0;

static void readBattery() {
  if (batteryAt && millis() - batteryAt < 5000) return;
  batteryAt = millis() | 1;
  uint8_t status[2], percent;
  batteryNow = -1;
  chargingNow = false;
  if (!i2cRead(ADDR_PMU, 0x00, status, 2) || !(status[0] & 0x08)) return;
  if (i2cRead(ADDR_PMU, 0xA4, &percent, 1) && percent <= 100) batteryNow = percent;
  chargingNow = (status[1] >> 5) == 1;
}

int hwBattery() {
  readBattery();
  return batteryNow;
}

bool hwCharging() {
  readBattery();
  return chargingNow;
}

// ---- Clock chip. It keeps UTC, and keeps running while the watch is off.

static uint8_t fromBcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }
static uint8_t toBcd(int v) { return (v / 10) << 4 | v % 10; }

static int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  int era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return (int64_t)era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

bool rtcRead(time_t *utc) {
  uint8_t r[7];
  if (!i2cRead(ADDR_RTC, 0x04, r, 7) || (r[0] & 0x80)) return false;  // top bit: power was lost
  int year = 2000 + fromBcd(r[6]), month = fromBcd(r[5] & 0x1F), day = fromBcd(r[3] & 0x3F);
  if (year < 2026 || month < 1 || month > 12 || day < 1) return false;
  *utc = daysFromCivil(year, month, day) * 86400 + fromBcd(r[2] & 0x3F) * 3600 + fromBcd(r[1] & 0x7F) * 60 + fromBcd(r[0] & 0x7F);
  return true;
}

void rtcWrite(time_t utc) {
  struct tm t;
  gmtime_r(&utc, &t);
  uint8_t v[7] = {toBcd(t.tm_sec), toBcd(t.tm_min), toBcd(t.tm_hour), toBcd(t.tm_mday), (uint8_t)t.tm_wday, toBcd(t.tm_mon + 1), toBcd(t.tm_year - 100)};
  Wire.beginTransmission(ADDR_RTC);
  Wire.write(0x04);
  Wire.write(v, 7);
  Wire.endTransmission();
}

// ---- Sound chip, set up as in Espressif's es8311 driver for 16 kHz, 16-bit,
// with the clock at 256 times the sample rate.

bool codecBegin() {
  pinMode(PIN_AMP, OUTPUT);
  digitalWrite(PIN_AMP, LOW);
  if (!i2cWrite(ADDR_CODEC, 0x00, 0x1F)) return false;
  delay(20);
  static const uint8_t setup[][2] = {
      {0x00, 0x00}, {0x00, 0x80},                              // power on
      {0x01, 0x3F}, {0x02, 0x00}, {0x03, 0x10}, {0x04, 0x10},  // clocks
      {0x05, 0x00}, {0x06, 0x03}, {0x07, 0x00}, {0x08, 0xFF},
      {0x09, 0x0C}, {0x0A, 0x0C},                              // 16-bit in and out
      {0x0D, 0x01}, {0x0E, 0x02}, {0x12, 0x00}, {0x13, 0x10},  // analogue power
      {0x1C, 0x6A}, {0x37, 0x08},                              // no equaliser
      {0x17, 0xC8}, {0x14, 0x1A}, {0x16, 0x04},                // microphone and its gain
      {0x32, 0xC0},                                            // speaker volume
  };
  for (auto &s : setup)
    if (!i2cWrite(ADDR_CODEC, s[0], s[1])) return false;
  return true;
}

// Speaker volume, 0 to 100, written to the codec's DAC volume register.
void codecVolume(int percent) {
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  i2cWrite(ADDR_CODEC, 0x32, (uint8_t)(percent * 255 / 100));
}
