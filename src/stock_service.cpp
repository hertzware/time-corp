#include "stock_service.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "config.h"

// Define global stock variables
float currentStockPrice = -1.0;
uint32_t lastStockUpdate = 0;
String stockSymbol = STOCK_SYMBOL;

// Implementation of date helper
int getDayOfWeek(uint16_t year, uint8_t month, uint8_t day) {
  struct tm t;
  t.tm_year = year - 1900;
  t.tm_mon = month - 1;
  t.tm_mday = day;
  t.tm_hour = 12;
  t.tm_min = 0;
  t.tm_sec = 0;
  t.tm_isdst = -1;
  time_t t_of_day = mktime(&t);
  if (t_of_day == -1) return 0;
  struct tm* tmp = localtime(&t_of_day);
  return tmp->tm_wday;
}

// Daylight saving helpers
int getSecondSundayOfMarch(int year) {
  int sundays = 0;
  for (int day = 1; day <= 14; day++) {
    if (getDayOfWeek(year, 3, day) == 0) { // Sunday
      sundays++;
      if (sundays == 2) return day;
    }
  }
  return 8; // Fallback
}

int getFirstSundayOfNovember(int year) {
  for (int day = 1; day <= 7; day++) {
    if (getDayOfWeek(year, 11, day) == 0) { // Sunday
      return day;
    }
  }
  return 1; // Fallback
}

bool isUSDaylightSavingTime(int year, int month, int day, int hour) {
  if (month < 3 || month > 11) return false;
  if (month > 3 && month < 11) return true;
  
  int secondSundayMar = getSecondSundayOfMarch(year);
  int firstSundayNov = getFirstSundayOfNovember(year);
  
  if (month == 3) {
    if (day > secondSundayMar) return true;
    if (day < secondSundayMar) return false;
    return hour >= 2; // Starts at 2:00 AM
  } else { // month == 11
    if (day < firstSundayNov) return true;
    if (day > firstSundayNov) return false;
    return hour < 2; // Ends at 2:00 AM
  }
}

struct tm getEasternTime(ClockDateTime dt) {
  struct tm t;
  t.tm_year = dt.year - 1900;
  t.tm_mon = dt.month - 1;
  t.tm_mday = dt.day;
  t.tm_hour = dt.hour;
  t.tm_min = dt.minute;
  t.tm_sec = dt.second;
  t.tm_isdst = -1;
  time_t epoch = mktime(&t); // Local time (IST) epoch
  
  // Subtract 5.5 hours to convert IST to UTC
  time_t utcEpoch = epoch - (long)(5.5 * 3600);
  
  struct tm* utcTm = gmtime(&utcEpoch);
  
  // Check US DST at this UTC time
  bool isDST = isUSDaylightSavingTime(utcTm->tm_year + 1900, utcTm->tm_mon + 1, utcTm->tm_mday, utcTm->tm_hour);
  
  // EDT = UTC - 4, EST = UTC - 5
  time_t easternEpoch = utcEpoch + (isDST ? -4 : -5) * 3600;
  
  struct tm* easternTm = gmtime(&easternEpoch);
  return *easternTm;
}

bool isNasdaqMarketOpen(ClockDateTime dt) {
  struct tm et = getEasternTime(dt);
  
  // Weekend check (0 = Sunday, 6 = Saturday)
  if (et.tm_wday == 0 || et.tm_wday == 6) {
    return false;
  }
  
  // Regular NASDAQ hours: 9:30 AM to 4:00 PM
  int minutesSinceMidnight = et.tm_hour * 60 + et.tm_min;
  int marketOpenMinutes = 9 * 60 + 30; // 9:30 AM = 570
  int marketCloseMinutes = 16 * 60;    // 4:00 PM = 960
  
  return (minutesSinceMidnight >= marketOpenMinutes && minutesSinceMidnight < marketCloseMinutes);
}

// Fetch price logic
float fetchGoogleStockPrice() {
  if (WiFi.status() != WL_CONNECTED) {
    return -1.0;
  }
  
  WiFiClientSecure client;
  client.setInsecure();
  
  HTTPClient http;
  http.begin(client, "https://query2.finance.yahoo.com/v8/finance/chart/" + stockSymbol);
  http.setUserAgent("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36");
  http.addHeader("Accept", "*/*");
  http.addHeader("Connection", "keep-alive");
  http.setTimeout(5000);
  
  int httpCode = http.GET();
  float price = -1.0;
  
  if (httpCode == HTTP_CODE_OK) {
    String payload = http.getString();
    StaticJsonDocument<256> filter;
    filter["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
    
#if ARDUINOJSON_VERSION_MAJOR >= 7
    JsonDocument doc;
#else
    DynamicJsonDocument doc(2048);
#endif
    
    DeserializationError error = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
    if (!error) {
      price = doc["chart"]["result"][0]["meta"]["regularMarketPrice"];
    } else {
      Serial.print("JSON parse failed: ");
      Serial.println(error.c_str());
    }
  } else {
    Serial.printf("HTTP GET failed, code: %d\n", httpCode);
  }
  
  http.end();
  return price;
}

void updateStockPrice() {
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("Updating %s stock price...\n", stockSymbol.c_str());
    float price = fetchGoogleStockPrice();
    if (price > 0) {
      currentStockPrice = price;
      Serial.printf("New %s price: %s%.2f\n", stockSymbol.c_str(), STOCK_CURRENCY_SYMBOL, currentStockPrice);
    }
  }
}
