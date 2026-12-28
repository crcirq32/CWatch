// Everything specific to the ESP32-S3-Touch-AMOLED-1.8 board.
#pragma once
#include <Arduino.h>
#include <Wire.h>

#define SCREEN_W 368
#define SCREEN_H 448

#define PIN_LCD_D0 4
#define PIN_LCD_D1 5
#define PIN_LCD_D2 6
#define PIN_LCD_D3 7
#define PIN_LCD_SCLK 11
#define PIN_LCD_CS 12
#define PIN_SCL 14
#define PIN_SDA 15
#define PIN_TOUCH_INT 21

#define ADDR_CST820 0x15    // touch, V2 boards
#define ADDR_FT3168 0x38    // touch, V1 boards
#define ADDR_EXPANDER 0x20  // TCA9554, drives the display and touch resets
#define ADDR_PMU 0x34       // AXP2101 battery and power chip

enum BoardRev { BOARD_V1, BOARD_V2, BOARD_UNKNOWN };
static BoardRev boardRev = BOARD_UNKNOWN;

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

static bool i2cRead(uint8_t addr, uint8_t reg, uint8_t *out, uint8_t len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, len) != len) return false;
  for (uint8_t i = 0; i < len; i++) out[i] = Wire.read();
  return true;
}

// Expander outputs 0 to 2 reset the display and touch chips. Pulse them low.
static void boardReset() {
  i2cWrite(ADDR_EXPANDER, 0x01, 0x00);  // output values: low
  i2cWrite(ADDR_EXPANDER, 0x03, 0xF8);  // pins 0-2 output, the rest stay inputs
  delay(20);
  i2cWrite(ADDR_EXPANDER, 0x01, 0x07);  // release reset
  delay(50);
}

// V1 and V2 use different touch chips, so the one that answers names the board.
static void detectBoard() {
  for (int i = 0; i < 50; i++) {
    if (i2cPresent(ADDR_CST820)) {
      boardRev = BOARD_V2;
      return;
    }
    if (i2cPresent(ADDR_FT3168)) {
      boardRev = BOARD_V1;
      return;
    }
    delay(10);
  }
}

static const char *boardName() {
  switch (boardRev) {
    case BOARD_V1: return "V1 / SH8601";
    case BOARD_V2: return "V2 / CO5300";
    default: return "Unknown";
  }
}

// Both touch chips report the first finger in registers 0x02 to 0x06.
static bool touchRead(int16_t *x, int16_t *y) {
  uint8_t r[5];
  uint8_t addr = boardRev == BOARD_V1 ? ADDR_FT3168 : ADDR_CST820;
  if (!i2cRead(addr, 0x02, r, sizeof(r))) return false;
  uint8_t fingers = r[0] & 0x0F;
  if (fingers == 0 || fingers > 2) return false;
  *x = constrain(((r[1] & 0x0F) << 8) | r[2], 0, SCREEN_W - 1);
  *y = constrain(((r[3] & 0x0F) << 8) | r[4], 0, SCREEN_H - 1);
  return true;
}

// Battery percentage, or -1 when no battery is connected.
static int batteryPercent() {
  uint8_t status, percent;
  if (!i2cRead(ADDR_PMU, 0x00, &status, 1) || !(status & 0x08)) return -1;
  if (!i2cRead(ADDR_PMU, 0xA4, &percent, 1) || percent > 100) return -1;
  return percent;
}

static bool batteryCharging() {
  uint8_t status;
  return i2cRead(ADDR_PMU, 0x01, &status, 1) && (status >> 5) == 1;
}
