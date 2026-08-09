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
