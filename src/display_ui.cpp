#include "display_ui.h"
#include "Arduino_GFX_Library.h"
#include "weather_sprites.h"
#include "stock_service.h"
#include "weather_service.h"
#include "config.h"
#include <math.h>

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

  char secStr[4];
  snprintf(secStr, sizeof(secStr), "%02d", dt.second);

  char dateStr[32];
  const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const char* daysOfWeek[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  int wday = getDayOfWeek(dt.year, dt.month, dt.day);
  snprintf(dateStr, sizeof(dateStr), "%s, %02d %s", daysOfWeek[wday], dt.day, months[(dt.month - 1) % 12]);

  char stockStr[32];
  if (currentStockPrice > 0) {
    snprintf(stockStr, sizeof(stockStr), "%s: %s%.2f", stockSymbol.c_str(), STOCK_CURRENCY_SYMBOL, currentStockPrice);
  } else {
    snprintf(stockStr, sizeof(stockStr), "%s: %s---.--", stockSymbol.c_str(), STOCK_CURRENCY_SYMBOL);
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

// Helper function to interpolate RGB565 colors
static uint16_t interpolateColor(uint16_t c1, uint16_t c2, float t) {
  if (t <= 0.0f) return c1;
  if (t >= 1.0f) return c2;
  uint8_t r1 = (c1 >> 11) & 0x1F;
  uint8_t g1 = (c1 >> 5) & 0x3F;
  uint8_t b1 = c1 & 0x1F;
  uint8_t r2 = (c2 >> 11) & 0x1F;
  uint8_t g2 = (c2 >> 5) & 0x3F;
  uint8_t b2 = c2 & 0x1F;
  uint8_t r = (uint8_t)(r1 + (r2 - r1) * t);
  uint8_t g = (uint8_t)(g1 + (g2 - g1) * t);
  uint8_t b = (uint8_t)(b1 + (b2 - b1) * t);
  return (r << 11) | (g << 5) | b;
}

static Arduino_Canvas *waveCanvas = nullptr;
static int lastCanvasW = 0;
static int lastCanvasH = 0;

void initVoiceListeningScreen(uint16_t w, uint16_t h, Theme theme) {
  gfx->fillScreen(theme.background);
  
  // Double futuristic neon borders
  gfx->drawRoundRect(8, 8, w - 16, h - 16, 6, theme.secondary);
  gfx->drawRoundRect(11, 11, w - 22, h - 22, 4, theme.primary);

  // Header title
  gfx->setTextSize(2);
  gfx->setTextColor(theme.secondary, theme.background);
  int titleX = (w - (15 * 12)) / 2;
  gfx->setCursor(titleX > 0 ? titleX : 10, 24);
  gfx->print("TIME CORP AUDIO");

  // Bottom status text
  gfx->setTextSize(2);
  gfx->setTextColor(theme.primary, theme.background);
  int statusX = (w - (11 * 12)) / 2;
  gfx->setCursor(statusX > 0 ? statusX : 20, h - 56);
  gfx->print("[LISTENING]");

  gfx->setTextSize(1);
  gfx->setTextColor(theme.secondary, theme.background);
  int subX = (w - (17 * 6)) / 2;
  gfx->setCursor(subX > 0 ? subX : 10, h - 32);
  gfx->print("Release to search");

  // Setup offscreen canvas buffer for 100% flicker-free waveform rendering
  const int total_w = 25 * 4 + 24 * 3; // 172 px
  const int canvas_w = total_w + 12;   // 184 px
  const int canvas_h = 80;            // 80 px
  const int start_x = (w - canvas_w) / 2;
  const int start_y = (h / 2 - 4) - (canvas_h / 2);

  if (waveCanvas && (lastCanvasW != w || lastCanvasH != h)) {
    delete waveCanvas;
    waveCanvas = nullptr;
  }
  if (!waveCanvas) {
    waveCanvas = new Arduino_Canvas(canvas_w, canvas_h, gfx, start_x, start_y);
    waveCanvas->begin();
    lastCanvasW = w;
    lastCanvasH = h;
  }
}

void drawVoiceListeningWaveform(float micEnergy, uint32_t timestamp, uint16_t w, uint16_t h, Theme theme) {
  const int num_bars = 25;
  const int bar_w = 4;
  const int bar_gap = 3;
  const int total_w = num_bars * bar_w + (num_bars - 1) * bar_gap; // 172 px
  const int canvas_w = total_w + 12; // 184 px
  const int canvas_h = 80;
  const int center_y = canvas_h / 2;
  const int max_bar_h = 74;

  if (!waveCanvas) {
    initVoiceListeningScreen(w, h, theme);
  }

  // Draw into offscreen canvas buffer (zero flicker!)
  waveCanvas->fillScreen(theme.background);

  // Reference gradient colors (Deep Blue -> Electric Cyan -> Mint Teal -> Cyan -> Deep Blue)
  const uint16_t COLOR_BLUE = 0x01DF; // Royal Neon Blue (#003BFF)
  const uint16_t COLOR_CYAN = 0x06FF; // Vivid Cyan (#00DFFF)
  const uint16_t COLOR_TEAL = 0x07F5; // Mint Teal (#00FFAA)

  float phase = (float)timestamp * 0.007f;
  int start_x = (canvas_w - total_w) / 2;

  for (int i = 0; i < num_bars; i++) {
    int x = start_x + i * (bar_w + bar_gap);
    
    // Normalized distance from center (-1.0 to +1.0)
    float norm_dist = (float)(i - num_bars / 2) / (float)(num_bars / 2);
    float abs_dist = fabsf(norm_dist);

    // 1. Idle breathing wave
    float idle_wave = sinf(phase + i * 0.42f) * 0.5f + 0.5f; // 0..1
    float idle_h = 6.0f + idle_wave * 14.0f * (1.0f - abs_dist * 0.4f);

    // 2. Audio-reactive component
    float audio_weight = cosf(norm_dist * 1.57079f); // 1.0 at center, 0.0 at ends
    if (audio_weight < 0) audio_weight = 0;
    float reactive_h = micEnergy * audio_weight * 52.0f;

    // Distinct spikes matching the reference artwork
    if (i == 11 || i == 12 || i == 13) {
      reactive_h *= 1.35f;
    } else if (i == 4 || i == 5 || i == 19 || i == 20) {
      reactive_h *= 1.20f;
      idle_h += 6.0f;
    }

    int bar_h = (int)(idle_h + reactive_h);
    if (bar_h < 4) bar_h = 4; // Minimum rounded pill height
    if (bar_h > max_bar_h) bar_h = max_bar_h;

    // Gradient calculation
    uint16_t bar_color;
    if (abs_dist > 0.5f) {
      float t = (1.0f - abs_dist) / 0.5f;
      bar_color = interpolateColor(COLOR_BLUE, COLOR_CYAN, t);
    } else {
      float t = (0.5f - abs_dist) / 0.5f;
      bar_color = interpolateColor(COLOR_CYAN, COLOR_TEAL, t);
    }

    // Symmetrical vertical rounded pill
    int y = center_y - (bar_h / 2);
    waveCanvas->fillRoundRect(x, y, bar_w, bar_h, bar_w / 2, bar_color);
  }

  // Push the entire canvas to LCD in a single SPI DMA burst
  waveCanvas->flush();
}

void drawVoiceRecordingState(bool analyzing, uint16_t w, uint16_t h, Theme theme) {
  if (!analyzing) {
    initVoiceListeningScreen(w, h, theme);
    drawVoiceListeningWaveform(0.0f, millis(), w, h, theme);
  } else {
    // ANALYZING STATE
    gfx->fillScreen(theme.background);
    
    gfx->drawRoundRect(8, 8, w - 16, h - 16, 6, theme.secondary);
    gfx->drawRoundRect(11, 11, w - 22, h - 22, 4, theme.primary);
    
    gfx->setTextSize(2);
    gfx->setTextColor(theme.secondary, theme.background);
    int titleX = (w - (15 * 12)) / 2;
    gfx->setCursor(titleX > 0 ? titleX : 10, 24);
    gfx->print("TIME CORP AUDIO");
    
    gfx->setTextSize(3);
    gfx->setTextColor(theme.primary, theme.background);
    int statusX = (w - (11 * 18)) / 2;
    gfx->setCursor(statusX > 0 ? statusX : 20, h / 2 - 24);
    gfx->print("[ANALYZING]");
    
    // Draw animated processing rings
    uint16_t centerY = h / 2 + 30;
    uint16_t centerX = w / 2;
    gfx->drawCircle(centerX, centerY, 20, theme.secondary);
    gfx->drawCircle(centerX, centerY, 28, theme.primary);
    gfx->drawCircle(centerX, centerY, 36, theme.secondary);
    
    gfx->setTextSize(1);
    gfx->setTextColor(theme.secondary, theme.background);
    int descX = (w - (21 * 6)) / 2;
    gfx->setCursor(descX > 0 ? descX : 10, h - 36);
    gfx->print("Transcribing voice...");
  }
}

// Base64 helper for screenshot streaming
static const char screenshot_b64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void printBase64Chunk(const uint8_t* data, size_t length) {
  for (size_t i = 0; i < length; i += 3) {
    uint32_t octet_a = data[i];
    uint32_t octet_b = (i + 1 < length) ? data[i + 1] : 0;
    uint32_t octet_c = (i + 2 < length) ? data[i + 2] : 0;

    uint32_t triple = (octet_a << 16) | (octet_b << 8) | octet_c;

    Serial.write(screenshot_b64[(triple >> 18) & 0x3F]);
    Serial.write(screenshot_b64[(triple >> 12) & 0x3F]);
    Serial.write((i + 1 < length) ? screenshot_b64[(triple >> 6) & 0x3F] : '=');
    Serial.write((i + 2 < length) ? screenshot_b64[triple & 0x3F] : '=');
  }
}

void captureAndDumpScreenshot(ClockDateTime dt, uint16_t w, uint16_t h, Theme theme) {
  Serial.println("[Screenshot] Capturing screen...");

  // Allocate an offscreen full-resolution frame canvas
  Arduino_Canvas* snapCanvas = new Arduino_Canvas(w, h, nullptr);
  if (!snapCanvas || !snapCanvas->begin()) {
    Serial.println("[Screenshot] Error: Failed to allocate canvas in memory!");
    if (snapCanvas) delete snapCanvas;
    return;
  }

  // Render current UI into canvas
  snapCanvas->fillScreen(theme.background);

  // Temporarily swap gfx pointer to render UI into snapCanvas
  Arduino_GFX* origGfx = gfx;
  gfx = snapCanvas;

  drawHeader(w, h, theme);
  drawDigitalClock(dt, w, h, theme);

  gfx = origGfx;

  uint16_t* fb = snapCanvas->getFramebuffer();
  if (!fb) {
    Serial.println("[Screenshot] Error: Could not get framebuffer pointer!");
    delete snapCanvas;
    return;
  }

  // Build standard 24-bit uncompressed Windows BMP file header
  uint32_t row_stride = (w * 3 + 3) & ~3; // 4-byte aligned
  uint32_t image_size = row_stride * h;
  uint32_t file_size = 54 + image_size;

  uint8_t header[54] = {0};
  // BMP Header
  header[0] = 'B';
  header[1] = 'M';
  header[2] = (uint8_t)(file_size & 0xFF);
  header[3] = (uint8_t)((file_size >> 8) & 0xFF);
  header[4] = (uint8_t)((file_size >> 16) & 0xFF);
  header[5] = (uint8_t)((file_size >> 24) & 0xFF);
  header[10] = 54; // offset to pixel data

  // DIB Header (BITMAPINFOHEADER)
  header[14] = 40; // header size
  header[18] = (uint8_t)(w & 0xFF);
  header[19] = (uint8_t)((w >> 8) & 0xFF);
  header[22] = (uint8_t)(h & 0xFF);
  header[23] = (uint8_t)((h >> 8) & 0xFF);
  header[26] = 1;  // planes
  header[28] = 24; // 24-bit RGB
  header[34] = (uint8_t)(image_size & 0xFF);
  header[35] = (uint8_t)((image_size >> 8) & 0xFF);
  header[36] = (uint8_t)((image_size >> 16) & 0xFF);
  header[37] = (uint8_t)((image_size >> 24) & 0xFF);

  Serial.println("===SCREENSHOT_BEGIN===");

  // Stream header as base64
  printBase64Chunk(header, 54);

  // Stream rows bottom-to-top (standard BMP format)
  uint8_t rowBuffer[row_stride];
  for (int y = h - 1; y >= 0; y--) {
    memset(rowBuffer, 0, row_stride);
    for (int x = 0; x < w; x++) {
      uint16_t rgb565 = fb[y * w + x];
      // Convert RGB565 to RGB888 (BGR order for BMP)
      uint8_t r = ((rgb565 >> 11) & 0x1F) * 255 / 31;
      uint8_t g = ((rgb565 >> 5) & 0x3F) * 255 / 63;
      uint8_t b = (rgb565 & 0x1F) * 255 / 31;

      rowBuffer[x * 3 + 0] = b;
      rowBuffer[x * 3 + 1] = g;
      rowBuffer[x * 3 + 2] = r;
    }
    printBase64Chunk(rowBuffer, row_stride);
  }

  Serial.println();
  Serial.println("===SCREENSHOT_END===");

  delete snapCanvas;
  Serial.println("[Screenshot] Capture complete!");
}
