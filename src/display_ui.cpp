#include "display_ui.h"
#include "Arduino_GFX_Library.h"
#include "weather_sprites.h"
#include "stock_service.h"
#include "weather_service.h"
#include "config.h"

// Access display global defined in main.cpp
extern Arduino_GFX *gfx;

void drawHeader(uint16_t w, uint16_t h, Theme theme) {
  gfx->setTextSize(1);
  gfx->setTextColor(theme.secondary, theme.background);
  gfx->setCursor(10, 10);
  gfx->print(theme.name);

  gfx->setCursor(w - 70, 10);
  if (wifiConnected) {
    gfx->setTextColor(theme.primary, theme.background);
    gfx->print("WIFI ON ");
  } else {
    gfx->setTextColor(0x7BEF, theme.background);
    gfx->print("WIFI OFF");
  }
}

void drawProgressBar(int seconds, uint16_t w, uint16_t h, Theme theme) {
  uint16_t barY = h - 25;
  uint16_t barW = w - 40;
  uint16_t barH = 6;
  uint16_t barX = 20;

  if (seconds == 0 || forceRedraw) {
    gfx->drawRoundRect(barX - 2, barY - 2, barW + 4, barH + 4, 3, theme.secondary);
    gfx->fillRect(barX, barY, barW, barH, theme.background);
  }

  uint16_t progressW = (barW * seconds) / 59;
  gfx->fillRect(barX, barY, progressW, barH, theme.primary);
  gfx->fillRect(barX + progressW, barY, barW - progressW, barH, theme.background);
}

void drawRetroWeatherIcon(int16_t x, int16_t y, int weatherCode, Theme theme) {
  const uint8_t *sprite = nullptr;
  
  if (weatherCode == 0) {
    sprite = weather_sprite_sunny;
  } else if (weatherCode >= 1 && weatherCode <= 3) {
    sprite = weather_sprite_cloudy;
  } else if (weatherCode >= 51 && weatherCode <= 67) {
    sprite = weather_sprite_rainy;
  } else if (weatherCode >= 80 && weatherCode <= 82) {
    sprite = weather_sprite_rainy;
  } else if (weatherCode >= 95 && weatherCode <= 99) {
    sprite = weather_sprite_stormy;
  } else if (weatherCode == 45 || weatherCode == 48 || (weatherCode >= 71 && weatherCode <= 77) || weatherCode == 85 || weatherCode == 86) {
    sprite = weather_sprite_snowy;
  } else {
    sprite = weather_sprite_sunny;
  }
  
  if (!sprite) return;
  
  int scale = 2;
  for (int row = 0; row < WEATHER_SPRITE_SIZE; row++) {
    for (int col = 0; col < WEATHER_SPRITE_SIZE; col++) {
      uint8_t pixelColorIdx = sprite[row * WEATHER_SPRITE_SIZE + col];
      if (pixelColorIdx == W_TRANS) continue;
      
      uint16_t color = theme.background;
      switch (pixelColorIdx) {
        case W_WHITE: color = 0xFFFF; break;
        case W_YEL:   color = 0xFEE0; break;
        case W_CYAN:  color = 0x07FF; break;
        case W_ORN:   color = 0xFD20; break;
        case W_GREY:  color = 0x7BEF; break;
      }
      
      gfx->fillRect(x + col * scale, y + row * scale, scale, scale, color);
    }
  }
}

void drawDigitalClock(ClockDateTime dt, uint16_t w, uint16_t h, Theme theme) {
  drawHeader(w, h, theme);

  // Draw Weather Widget if connected and data is valid
  if (wifiConnected && currentWeatherCode >= 0 && currentTemperature > -90.0) {
    int16_t weatherX = (w > h) ? 210 : 166;
    int16_t weatherY = 35;
    
    // Draw Retro Icon
    drawRetroWeatherIcon(weatherX, weatherY, currentWeatherCode, theme);
    
    // Draw Temperature (C) next to it
    char tempStr[16];
    snprintf(tempStr, sizeof(tempStr), "%dC", (int)round(currentTemperature));
    gfx->setTextSize(2);
    gfx->setTextColor(theme.primary, theme.background);
    gfx->setCursor(weatherX + 36, weatherY + 8);
    gfx->print(tempStr);
  }

  char timeStr[9];
  snprintf(timeStr, sizeof(timeStr), "%02d:%02d", dt.hour, dt.minute);

  char secStr[3];
  snprintf(secStr, sizeof(secStr), "%02d", dt.second);

  char dateStr[32];
  const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const char* daysOfWeek[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  int wday = getDayOfWeek(dt.year, dt.month, dt.day);
  snprintf(dateStr, sizeof(dateStr), "%s, %02d %s", daysOfWeek[wday], dt.day, months[(dt.month - 1) % 12]);

  char stockStr[32];
  if (currentStockPrice > 0) {
    snprintf(stockStr, sizeof(stockStr), "%s: %s%.2f", STOCK_SYMBOL, STOCK_CURRENCY_SYMBOL, currentStockPrice);
  } else {
    snprintf(stockStr, sizeof(stockStr), "%s: %s---.--", STOCK_SYMBOL, STOCK_CURRENCY_SYMBOL);
  }

  // Centered Adaptive layout depending on aspect ratio
  if (w > h) {
    // LANDSCAPE LAYOUT (284 x 240)
    gfx->setTextSize(6);
    gfx->setTextColor(theme.primary, theme.background);
    gfx->setCursor(31, 80);
    gfx->print(timeStr);

    gfx->setTextSize(3);
    gfx->setTextColor(theme.secondary, theme.background);
    gfx->setCursor(216, 105);
    gfx->print(secStr);

    int dateX = (284 - (strlen(dateStr) * 12)) / 2;
    gfx->setTextSize(2);
    gfx->setTextColor(theme.secondary, theme.background);
    gfx->setCursor(dateX, 140);
    gfx->print(dateStr);

    int stockX = (284 - (strlen(stockStr) * 12)) / 2;
    gfx->setCursor(stockX, 175);
    gfx->print(stockStr);
  } else {
    // PORTRAIT LAYOUT (240 x 284)
    gfx->setTextSize(5);
    gfx->setTextColor(theme.primary, theme.background);
    gfx->setCursor(24, 90);
    gfx->print(timeStr);

    gfx->setTextSize(3);
    gfx->setTextColor(theme.secondary, theme.background);
    gfx->setCursor(179, 105);
    gfx->print(secStr);

    int dateX = (240 - (strlen(dateStr) * 12)) / 2;
    gfx->setTextSize(2);
    gfx->setTextColor(theme.secondary, theme.background);
    gfx->setCursor(dateX, 150);
    gfx->print(dateStr);

    int stockX = (240 - (strlen(stockStr) * 12)) / 2;
    gfx->setCursor(stockX, 190);
    gfx->print(stockStr);
  }

  drawProgressBar(dt.second, w, h, theme);
}
