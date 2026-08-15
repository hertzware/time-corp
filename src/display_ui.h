#ifndef DISPLAY_UI_H
#define DISPLAY_UI_H

#include <Arduino.h>
#include "stock_service.h" // For ClockDateTime

// Color theme description
struct Theme {
  uint16_t primary;
  uint16_t secondary;
  uint16_t background;
  const char* name;
};

// Access global variables and theme configurations in main.cpp
extern Theme themes[];
extern const uint8_t numThemes;
extern uint8_t currentThemeIdx;
extern bool wifiConnected;
extern bool forceRedraw;

// UI render routines
void drawHeader(uint16_t w, uint16_t h, Theme theme);
void drawProgressBar(int seconds, uint16_t w, uint16_t h, Theme theme);
void drawDigitalClock(ClockDateTime dt, uint16_t w, uint16_t h, Theme theme);
void drawRetroWeatherIcon(int16_t x, int16_t y, int weatherCode, Theme theme);
void initVoiceListeningScreen(uint16_t w, uint16_t h, Theme theme);
void drawVoiceListeningWaveform(float micEnergy, uint32_t timestamp, uint16_t w, uint16_t h, Theme theme);
void drawVoiceRecordingState(bool analyzing, uint16_t w, uint16_t h, Theme theme);
void captureAndDumpScreenshot(ClockDateTime dt, uint16_t w, uint16_t h, Theme theme);

#endif // DISPLAY_UI_H
