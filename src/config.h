#ifndef CONFIG_H
#define CONFIG_H

// ==========================================
// WI-FI SETTINGS
// ==========================================
// Real credentials live in config.local.h (gitignored).
// If that file exists, it defines WIFI_SSID and WIFI_PASSWORD.
// Otherwise, placeholders are used as a reminder to create it.
#if __has_include("config.local.h")
  #include "config.local.h"
#else
  #warning "config.local.h not found — using placeholder Wi-Fi credentials. Copy config.local.example.h to config.local.h and fill in your values."
  #define WIFI_SSID "YOUR_WIFI_SSID"
  #define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
  #define GOOGLE_API_KEY "YOUR_GOOGLE_SPEECH_API_KEY"
  #define FINNHUB_API_KEY "YOUR_FINNHUB_API_KEY"
#endif

#ifndef GOOGLE_API_KEY
  #define GOOGLE_API_KEY "YOUR_GOOGLE_SPEECH_API_KEY"
#endif

#ifndef FINNHUB_API_KEY
  #define FINNHUB_API_KEY "YOUR_FINNHUB_API_KEY"
#endif

// ==========================================
// VOICE DEBUG
// ==========================================
// When 1, dumps the exact PCM sent to Google as base64 over serial
// (markers VOICE_CAPTURE_BEGIN / END). Capture with:
//   ./tools/capture_voice.py
#ifndef VOICE_CAPTURE_DUMP
  #define VOICE_CAPTURE_DUMP 1
#endif

// ==========================================
// REGIONAL SETTINGS
// ==========================================
#define GMT_OFFSET_SEC (5.5 * 3600)  // UTC +5:30 (India Standard Time)

// ==========================================
// STOCK TICKER SETTINGS
// ==========================================
#define STOCK_SYMBOL "GOOG"          // Stock ticker symbol (e.g. GOOG, AAPL, TSLA)
#define STOCK_CURRENCY_SYMBOL "$"    // Currency symbol to display (e.g. $, Rs, EUR)

#endif // CONFIG_H
