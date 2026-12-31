// Everything specific to the ESP32-S3-Touch-AMOLED-1.8 board.
#pragma once
#include <Arduino.h>
#include <time.h>

#define PIN_LCD_D0 4
#define PIN_LCD_D1 5
#define PIN_LCD_D2 6
#define PIN_LCD_D3 7
#define PIN_LCD_SCLK 11
#define PIN_LCD_CS 12
#define PIN_SCL 14
#define PIN_SDA 15
#define PIN_TOUCH_INT 21
#define PIN_BOOT 0

// Sound: ES8311 codec
#define PIN_I2S_MCLK 16
#define PIN_I2S_BCLK 9
#define PIN_I2S_WS 45
#define PIN_I2S_OUT 8  // to the speaker
#define PIN_I2S_IN 10  // from the microphone
#define PIN_AMP 46     // speaker amplifier on/off

// SD card, one data line
#define PIN_SD_CLK 2
#define PIN_SD_CMD 1
#define PIN_SD_DATA 3

enum BoardRev { BOARD_V1, BOARD_V2, BOARD_UNKNOWN };
extern BoardRev boardRev;

void boardBegin();  // I2C, display and touch reset, board detection
bool touchRead(int16_t *x, int16_t *y);
void cardPinHigh();  // the SD card needs its fourth data pin held high

// Motion sensor (QMI8658, for the step counter)
bool imuBegin();  // false if the sensor isn't there
bool imuReadAccel(float *x, float *y, float *z);  // in g

bool rtcRead(time_t *utc);  // false if the clock chip lost its time
void rtcWrite(time_t utc);

bool codecBegin();  // call after the I2S clocks are running
void codecVolume(int percent);  // speaker volume, 0 to 100
