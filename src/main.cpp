#include <Arduino.h>
#include "Arduino_GFX_Library.h"
#include "Arduino_DriveBus_Library.h"
#include "pin_config.h"
#include <Wire.h>
#include "SensorPCF85063.hpp"
#include "SensorQMI8658.hpp"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <time.h>
#include "HWCDC.h"
#include "config.h"

// Modular includes
#include "stock_service.h"
#include "weather_service.h"
#include "boot_animations.h"
#include "display_ui.h"
#include "voice_service.h"

HWCDC USBSerial;
#define Serial USBSerial

// ==========================================
// CONFIGURATION & WI-FI SETTINGS
// ==========================================
const char* ssid = WIFI_SSID;
const char* password = WIFI_PASSWORD;
const long gmtOffset_sec = GMT_OFFSET_SEC;
const int daylightOffset_sec = 0;

// ==========================================
// COLOR THEMES
// ==========================================
Theme themes[] = {
  {0x07FF, 0x03EF, 0x0000, "TRON CYAN"},     // Cyan, Dark Cyan, Black
  {0xFDE0, 0xB2E0, 0x0000, "CYBERPUNK"},     // Orange, Dark Orange, Black
  {0x07E0, 0x03E0, 0x0000, "MATRIX GREEN"},   // Green, Dark Green, Black
  {0xF81F, 0x780F, 0x0000, "NEON MAGENTA"}   // Magenta, Purple, Black
};
const uint8_t numThemes = sizeof(themes) / sizeof(themes[0]);
uint8_t currentThemeIdx = 0;

// ==========================================
// PERIPHERALS & SENSORS
// ==========================================
// ST7789 LCD Display
Arduino_DataBus *bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI);
Arduino_GFX *gfx = new Arduino_ST7789(bus, LCD_RST, 0 /* rotation */, true /* IPS */, LCD_WIDTH, LCD_HEIGHT, 0, 0, 0, 36);

// I2C Bus for Sensors
std::shared_ptr<Arduino_IIC_DriveBus> IIC_Bus = std::make_shared<Arduino_HWIIC>(IIC_SDA, IIC_SCL, &Wire);

// CST816D Touch screen Controller
void Arduino_IIC_Touch_Interrupt(void);
std::unique_ptr<Arduino_IIC> CST816T(new Arduino_CST816x(IIC_Bus, CST816T_DEVICE_ADDRESS, TP_RST, TP_INT, Arduino_IIC_Touch_Interrupt));

void Arduino_IIC_Touch_Interrupt(void) {
  CST816T->IIC_Interrupt_Flag = true;
}

// PCF85063 Real-Time Clock
SensorPCF85063 rtc;
bool rtcFound = false;
uint32_t systemTimeOffset = 0; // Fallback epoch offset

// QMI8658 IMU (6-Axis sensor)
SensorQMI8658 qmi;
bool imuFound = false;
IMUdata acc;

// ==========================================
// SYSTEM LOGIC STATE
// ==========================================
uint32_t lastDisplayUpdate = 0;
uint8_t currentRotation = 0;    // 0: Portrait, 1: Landscape, 2: Inv Portrait, 3: Inv Landscape
uint8_t targetRotation = 0;
uint32_t rotationStableStart = 0;
const uint32_t ROTATION_DEBOUNCE_MS = 250;

uint32_t lastTapTime = 0;
bool forceRedraw = true;
bool wifiConnected = false;

// ==========================================
// TIME RETRIEVAL HELPERS
// ==========================================
ClockDateTime getCurrentTime() {
  ClockDateTime dt;
  if (rtcFound) {
    RTC_DateTime rtcTime = rtc.getDateTime();
    dt.year = rtcTime.year;
    dt.month = rtcTime.month;
    dt.day = rtcTime.day;
    dt.hour = rtcTime.hour;
    dt.minute = rtcTime.minute;
    dt.second = rtcTime.second;
  } else {
    // Fallback: Compute time from system millis() + offset
    uint32_t totalSec = (millis() / 1000) + systemTimeOffset;
    dt.second = totalSec % 60;
    dt.minute = (totalSec / 60) % 60;
    dt.hour = (totalSec / 3600) % 24;
    dt.day = 8;
    dt.month = 8;
    dt.year = 2026;
  }
  return dt;
}

void setSystemDateTime(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute, uint8_t second) {
  if (rtcFound) {
    rtc.setDateTime(year, month, day, hour, minute, second);
  } else {
    struct tm t;
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = minute;
    t.tm_sec = second;
    t.tm_isdst = -1;
    time_t epoch = mktime(&t);
    if (epoch != -1) {
      systemTimeOffset = epoch - (millis() / 1000);
    }
  }
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
}

// ==========================================
// ARDUINO SETUP
// ==========================================
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("ESP32-S3 Desktop Clock Starting...");

  // 1. Initialize display reset pins and backlight
  pinMode(38, OUTPUT);
  digitalWrite(38, HIGH); // Drive reset HIGH
  
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, LOW); // Keep backlight DISABLED during initialization

  if (!gfx->begin()) {
    Serial.println("ST7789 Display failed to initialize!");
  } else {
    Serial.println("Display initialized successfully.");
  }
  gfx->fillScreen(themes[currentThemeIdx].background);

  // 2. Initialize I2C Bus & RTC
  Wire.begin(IIC_SDA, IIC_SCL);
  if (!rtc.begin(Wire, PCF85063_SLAVE_ADDRESS, IIC_SDA, IIC_SCL)) {
    Serial.println("Failed to find PCF85063 RTC! Running on fallback timer.");
    rtcFound = false;
  } else {
    Serial.println("PCF85063 RTC initialized successfully.");
    rtcFound = true;
  }

  // 3. Initialize Touch Controller
  if (CST816T->begin() == false) {
    Serial.println("CST816T Touch screen not found.");
  } else {
    Serial.println("CST816T Touch initialized successfully.");
  }

  // 4. Initialize IMU
  if (qmi.begin(Wire, QMI8658_L_SLAVE_ADDRESS, IIC_SDA, IIC_SCL) == false) {
    Serial.println("QMI8658 IMU not found.");
    imuFound = false;
  } else {
    Serial.println("QMI8658 IMU initialized successfully.");
    imuFound = true;
    qmi.configAccelerometer(SensorQMI8658::ACC_RANGE_4G, SensorQMI8658::ACC_ODR_1000Hz, SensorQMI8658::LPF_MODE_0, true, false);
    qmi.enableAccelerometer();
  }

  // 5. Connect to Wi-Fi
  if (strcmp(ssid, "YOUR_WIFI_SSID") != 0 && strcmp(password, "YOUR_WIFI_PASSWORD") != 0) {
    connectWiFi();
  } else {
    Serial.println("WiFi not configured. Please enter settings in src/config.h");
  }

  // Play boot animation
  runArcadeBootAnimation();

  Serial.println("Initialization complete!");
}

// ==========================================
// ARDUINO LOOP
// ==========================================
void loop() {
  uint32_t now = millis();

  // 0. Handle Serial Commands (e.g. SCREENSHOT)
  if (Serial.available() > 0) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.equalsIgnoreCase("SCREENSHOT")) {
      ClockDateTime dt = getCurrentTime();
      captureAndDumpScreenshot(dt, gfx->width(), gfx->height(), themes[currentThemeIdx]);
      forceRedraw = true;
    } else if (cmd.equalsIgnoreCase("THEME")) {
      currentThemeIdx = (currentThemeIdx + 1) % numThemes;
      forceRedraw = true;
      Serial.printf("Switched to theme: %s\n", themes[currentThemeIdx].name);
    }
  }

  if (CST816T->IIC_Interrupt_Flag) {
    CST816T->IIC_Interrupt_Flag = false;
    // Read coordinates and gesture state to fully clear the touch controller's interrupt status
    int32_t touchX = CST816T->IIC_Read_Device_Value(CST816T->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_X);
    int32_t touchY = CST816T->IIC_Read_Device_Value(CST816T->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_Y);
    String gesture = CST816T->IIC_Read_Device_State(CST816T->Arduino_IIC_Touch::Status_Information::TOUCH_GESTURE_ID);
    
    if (gesture == "Single Click") {
      // Tap debounce
      if (now - lastTapTime > 400) {
        lastTapTime = now;
        currentThemeIdx = (currentThemeIdx + 1) % numThemes;
        forceRedraw = true;
        gfx->fillScreen(themes[currentThemeIdx].background);
        Serial.printf("Single Tap! Switched to theme: %s\n", themes[currentThemeIdx].name);
      }
    } else if (gesture == "Long Press") {
      Serial.println("Long Press gesture detected! Activating voice command recording...");
      
      // Draw listening overlay
      drawVoiceRecordingState(false, gfx->width(), gfx->height(), themes[currentThemeIdx]);
      delay(100); // Allow display refresh
      
      // Perform recording & transcription
      String spokenSymbol = recordAndTranscribe();
      
      if (spokenSymbol.length() > 0) {
        Serial.printf("Voice command transcribed: \"%s\"\n", spokenSymbol.c_str());
        
        // Show Analyzing overlay
        drawVoiceRecordingState(true, gfx->width(), gfx->height(), themes[currentThemeIdx]);
        delay(100);
        
        spokenSymbol.toUpperCase();
        // Finnhub (or bare-ticker fallback) already returned a symbol.
        bool looksLikeTicker = spokenSymbol.length() >= 1 && spokenSymbol.length() <= 5;
        for (size_t i = 0; i < spokenSymbol.length() && looksLikeTicker; i++) {
          char c = spokenSymbol[i];
          if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) looksLikeTicker = false;
        }
        if (looksLikeTicker) {
          stockSymbol = spokenSymbol;
          currentStockPrice = -1.0; // Reset price to trigger fresh update
          updateStockPrice();
          lastStockUpdate = millis();
        } else {
          Serial.printf("Spoken stock or phrase is not supported: %s\n", spokenSymbol.c_str());
        }
      } else {
        Serial.println("Voice command recognition failed or empty.");
      }
      
      // Debounce tap after release
      lastTapTime = millis();
      forceRedraw = true;
      gfx->fillScreen(themes[currentThemeIdx].background);
      
      // Perform a dummy read to clear any touch events buffered during the blocked recording/network period
      CST816T->IIC_Read_Device_Value(CST816T->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_X);
      CST816T->IIC_Read_Device_Value(CST816T->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_Y);
      CST816T->IIC_Read_Device_State(CST816T->Arduino_IIC_Touch::Status_Information::TOUCH_GESTURE_ID);
      CST816T->IIC_Interrupt_Flag = false;
    }
  }

  // 2. Read Accelerometer for Screen Auto-Rotation
  if (imuFound && qmi.getDataReady()) {
    if (qmi.getAccelerometer(acc.x, acc.y, acc.z)) {
      uint8_t newRotation = currentRotation;

      if (acc.y < -0.6) {
        newRotation = 1;  // Landscape (Rotated Right)
      } else if (acc.y > 0.6) {
        newRotation = 3;  // Landscape (Rotated Left)
      } else if (acc.x < -0.6) {
        newRotation = 2;  // Portrait (Upside Down)
      } else if (acc.x > 0.6) {
        newRotation = 0;  // Portrait (Upright)
      }

      // Debounce rotation change
      if (newRotation != currentRotation) {
        if (newRotation != targetRotation) {
          targetRotation = newRotation;
          rotationStableStart = now;
        } else if (now - rotationStableStart >= ROTATION_DEBOUNCE_MS) {
          currentRotation = targetRotation;
          gfx->setRotation(currentRotation);
          forceRedraw = true;
          gfx->fillScreen(themes[currentThemeIdx].background);
          Serial.printf("Auto-rotated screen to orientation: %d\n", currentRotation);
        }
      }
    }
  }

  // 3. Keep WiFi connected & Sync NTP / Fetch stock & weather
  if (strcmp(ssid, "YOUR_WIFI_SSID") != 0) {
    if (WiFi.status() != WL_CONNECTED) {
      wifiConnected = false;
      static uint32_t lastWifiAttempt = 0;
      if (now - lastWifiAttempt > 15000) { // Check connection status every 15s
        lastWifiAttempt = now;
        connectWiFi();
      }
    } else {
      if (!wifiConnected) {
        wifiConnected = true;
        Serial.println("WiFi Connected!");
        
        // Fetch stock price immediately on first connect
        if (lastStockUpdate == 0) {
          updateStockPrice();
          lastStockUpdate = now;
          forceRedraw = true;
        }

        configTime(gmtOffset_sec, daylightOffset_sec, "pool.ntp.org", "time.nist.gov");
        
        // Wait briefly for NTP time sync on first connect
        struct tm timeinfo;
        int ntpRetry = 0;
        while (!getLocalTime(&timeinfo) && ntpRetry < 10) {
          delay(500);
          ntpRetry++;
        }
        if (getLocalTime(&timeinfo)) {
          setSystemDateTime(timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday, 
                            timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
          Serial.println("System time synchronized with NTP!");
        }
      }
      
      // Determine stock update interval based on market status
      uint32_t currentInterval = STOCK_UPDATE_INTERVAL;
      ClockDateTime datetime = getCurrentTime();
      bool isCurrentlyOpen = isNasdaqMarketOpen(datetime);
      
      static bool wasMarketOpen = false;
      static bool firstRun = true;
      if (isCurrentlyOpen != wasMarketOpen || firstRun) {
        wasMarketOpen = isCurrentlyOpen;
        firstRun = false;
        Serial.printf("Market status checked. NASDAQ is now %s. Polling interval set to %s.\n",
                      isCurrentlyOpen ? "OPEN" : "CLOSED",
                      isCurrentlyOpen ? "5 minutes" : "2 hours");
      }
      
      if (isCurrentlyOpen) {
        currentInterval = 5 * 60 * 1000;      // 5 minutes
      } else {
        currentInterval = 2 * 60 * 60 * 1000; // 2 hours
      }
      
      // Determine if we should poll Yahoo Finance
      bool shouldUpdate = false;
      if (lastStockUpdate == 0) {
        shouldUpdate = true;
      } else if (currentStockPrice < 0) {
        if (now - lastStockUpdate >= 30000) {
          shouldUpdate = true;
          Serial.println("Stock price invalid. Retrying query...");
        }
      } else {
        if (now - lastStockUpdate >= currentInterval) {
          shouldUpdate = true;
        }
      }
      
      if (shouldUpdate) {
        lastStockUpdate = now;
        updateStockPrice();
        forceRedraw = true;
      }

      // Update Weather Data (every 30 minutes, with 30s retries if location not resolved)
      bool shouldWeatherUpdate = false;
      if (!locationResolved) {
        static uint32_t lastLocationAttempt = 0;
        if (now - lastLocationAttempt >= 30000 || lastLocationAttempt == 0) {
          lastLocationAttempt = now;
          if (resolveLocation()) {
            shouldWeatherUpdate = true;
          }
        }
      } else {
        if (lastWeatherUpdate == 0 || now - lastWeatherUpdate >= 30 * 60 * 1000) {
          shouldWeatherUpdate = true;
        }
      }
      
      if (shouldWeatherUpdate) {
        lastWeatherUpdate = now;
        updateWeatherData();
        forceRedraw = true;
      }
    }
  }

  // 4. Draw Clock Face once per second
  if (now - lastDisplayUpdate >= 1000 || forceRedraw) {
    lastDisplayUpdate = now;
    
    ClockDateTime datetime = getCurrentTime();
    uint16_t w = gfx->width();
    uint16_t h = gfx->height();
    Theme activeTheme = themes[currentThemeIdx];

    drawDigitalClock(datetime, w, h, activeTheme);
    forceRedraw = false;
  }
}
