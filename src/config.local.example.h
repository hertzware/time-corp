#ifndef CONFIG_LOCAL_H
#define CONFIG_LOCAL_H

// ==========================================
// SECRETS TEMPLATE
// ==========================================
// Copy this file to config.local.h and fill in your values.
// config.local.h is gitignored and will never be committed.
//
//   cp src/config.local.example.h src/config.local.h
//
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

#define GOOGLE_API_KEY "YOUR_GOOGLE_SPEECH_API_KEY"

// Free key from https://finnhub.io/register — used to resolve spoken names → tickers
#define FINNHUB_API_KEY "YOUR_FINNHUB_API_KEY"

#endif // CONFIG_LOCAL_H
