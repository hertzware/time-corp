#include "weather_service.h"
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// Define global weather variables
float currentTemperature = -999.0;
int currentWeatherCode = -1;
float userLatitude = 0.0;
float userLongitude = 0.0;
bool locationResolved = false;
uint32_t lastWeatherUpdate = 0;

bool resolveLocation() {
  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }
  
  WiFiClient client;
  HTTPClient http;
  http.begin(client, "http://ip-api.com/json/");
  http.setTimeout(5000);
  
  int httpCode = http.GET();
  bool success = false;
  
  if (httpCode == HTTP_CODE_OK) {
    String payload = http.getString();
    StaticJsonDocument<256> filter;
    filter["lat"] = true;
    filter["lon"] = true;
    
#if ARDUINOJSON_VERSION_MAJOR >= 7
    JsonDocument doc;
#else
    DynamicJsonDocument doc(512);
#endif
    
    DeserializationError error = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
    if (!error) {
      userLatitude = doc["lat"];
      userLongitude = doc["lon"];
      locationResolved = true;
      success = true;
      Serial.printf("Resolved location: Lat %.4f, Lon %.4f\n", userLatitude, userLongitude);
    } else {
      Serial.print("Location JSON parse failed: ");
      Serial.println(error.c_str());
    }
  } else {
    Serial.printf("Location query failed, HTTP code: %d\n", httpCode);
  }
  
  http.end();
  return success;
}

void updateWeatherData() {
  if (WiFi.status() != WL_CONNECTED || !locationResolved) {
    return;
  }
  
  WiFiClientSecure client;
  client.setInsecure();
  
  HTTPClient http;
  char url[128];
  snprintf(url, sizeof(url), "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current_weather=true", userLatitude, userLongitude);
  
  http.begin(client, url);
  http.setTimeout(5000);
  
  int httpCode = http.GET();
  if (httpCode == HTTP_CODE_OK) {
    String payload = http.getString();
    StaticJsonDocument<256> filter;
    filter["current_weather"]["temperature"] = true;
    filter["current_weather"]["weathercode"] = true;
    
#if ARDUINOJSON_VERSION_MAJOR >= 7
    JsonDocument doc;
#else
    DynamicJsonDocument doc(512);
#endif
    
    DeserializationError error = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
    if (!error) {
      currentTemperature = doc["current_weather"]["temperature"];
      currentWeatherCode = doc["current_weather"]["weathercode"];
      Serial.printf("New Weather: %.1fC, WMO Code %d\n", currentTemperature, currentWeatherCode);
    } else {
      Serial.print("Weather JSON parse failed: ");
      Serial.println(error.c_str());
    }
  } else {
    Serial.printf("Weather query failed, HTTP code: %d\n", httpCode);
  }
  
  http.end();
}
