#include "boot_animations.h"
#include "pin_config.h"

void runOutrunBootAnimation() {
  gfx->setRotation(1);
  uint16_t w = gfx->width();   // 284
  uint16_t h = gfx->height();  // 240

  Arduino_Canvas *canvas = new Arduino_Canvas(w, h, gfx, 0, 0, 0);
  if (!canvas->begin()) {
    Serial.println("Failed to initialize canvas for Outrun animation.");
    delete canvas;
    canvas = nullptr;
  }

  // Layout
  const int16_t horizonY = 100;       // Horizon line position
  const int16_t vpX = w / 2;          // Vanishing point center
  const int16_t groundH = h - horizonY;

  // Colors (RGB565)
  const uint16_t black    = 0x0000;
  const uint16_t magenta  = 0xF81F;   // Neon Magenta
  const uint16_t cyan     = 0x07FF;   // Neon Cyan
  const uint16_t yellow   = 0xFFE0;
  const uint16_t sunTop   = 0xFFE0;   // Bright yellow
  const uint16_t sunMid   = 0xFD20;   // Orange
  const uint16_t sunBot   = 0xF800;   // Red
  const uint16_t hotPink  = 0xF813;   // Hot pink horizon glow

  // Sun geometry
  const int16_t sunCY = horizonY - 2;
  const int16_t sunR = 38;

  // Grid parameters
  const int numVLines = 9;    // Lines each side of center
  const int numHLines = 8;    // Horizontal scrolling lines
  float scrollOffset = 0.0f;

  uint32_t animStart = millis();

  while (millis() - animStart < 3000) {
    Arduino_GFX *target = canvas ? (Arduino_GFX *)canvas : gfx;

    // ── CLEAR: Black sky + black ground ──
    target->fillScreen(black);

    // ── SUN: Draw as horizontal bands for a gradient effect ──
    for (int16_t sy = sunCY - sunR; sy <= sunCY; sy++) {
      int16_t dy = sy - sunCY;
      float hw = sqrtf((float)(sunR * sunR - dy * dy));
      int16_t halfW = (int16_t)hw;
      if (halfW <= 0) continue;

      float sunT = (float)(sy - (sunCY - sunR)) / (float)sunR;
      uint16_t col;
      if (sunT < 0.4f)      col = sunTop;
      else if (sunT < 0.7f) col = sunMid;
      else                   col = sunBot;

      target->drawFastHLine(vpX - halfW, sy, halfW * 2, col);
    }

    // Sun slit lines
    int slitCount = 0;
    for (int16_t sy = sunCY - sunR + 12; sy <= sunCY; sy += 6) {
      int16_t slitH = 1 + slitCount / 2;
      if (slitH > 4) slitH = 4;
      target->fillRect(vpX - sunR - 2, sy, (sunR + 2) * 2, slitH, black);
      slitCount++;
    }

    // ── HORIZON GLOW ──
    target->drawFastHLine(0, horizonY, w, hotPink);
    target->drawFastHLine(0, horizonY + 1, w, magenta);

    // ── VERTICAL PERSPECTIVE LINES ──
    for (int i = -numVLines; i <= numVLines; i++) {
      int16_t xBottom = vpX + i * 18;
      target->drawLine(vpX, horizonY, xBottom, h, magenta);
    }

    // ── HORIZONTAL SCROLLING GRID LINES ──
    for (int n = 0; n < numHLines; n++) {
      float t = ((float)n + scrollOffset) / (float)numHLines;
      if (t > 1.0f) t -= 1.0f;
      if (t < 0.0f) continue;

      float perspT = t * t * t;
      int16_t y = horizonY + 2 + (int16_t)((float)(groundH - 2) * perspT);

      if (y <= horizonY + 1 || y >= h) continue;

      target->drawFastHLine(0, y, w, cyan);
    }

    // ── TITLE ──
    target->setTextSize(2);
    target->setTextColor(yellow, black);
    target->setCursor((w - 9 * 12) / 2, 12);
    target->print("TIME CORP");

    // ── BLINKING STATUS ──
    uint32_t elapsed = millis() - animStart;
    if ((elapsed / 500) % 2 == 0) {
      target->setTextSize(1);
      target->setTextColor(cyan, black);
      target->setCursor((w - 24 * 6) / 2, h - 14);
      target->print("initiating boot sequence");
    }

    if (canvas) {
      canvas->flush();
    }

    static bool blOn = false;
    if (!blOn) {
      digitalWrite(LCD_BL, HIGH);
      blOn = true;
    }

    scrollOffset += 0.08f;
    if (scrollOffset >= 1.0f) scrollOffset -= 1.0f;

    delay(30);
  }

  if (canvas) {
    delete canvas;
  }
}

void runArcadeBootAnimation() {
  gfx->setRotation(1);
  uint16_t w = gfx->width();
  uint16_t h = gfx->height();

  Arduino_Canvas *canvas = new Arduino_Canvas(w, h, gfx, 0, 0, 0);
  if (!canvas->begin()) {
    Serial.println("Failed to initialize canvas for boot animation. Falling back.");
    delete canvas;
    canvas = nullptr;
  }

  uint32_t animStart = millis();
  uint16_t darkBlue = 0x0000;
  uint16_t orange = 0xFD20;
  uint16_t yellow = 0xFFE0;
  uint16_t neonBlue = 0x011F;
  uint16_t red = 0xF800;
  
  while (millis() - animStart < 6000) {
    uint32_t elapsed = millis() - animStart;
    float progress = (float)elapsed / 6000.0f;
    
    Arduino_GFX *target = canvas ? (Arduino_GFX *)canvas : gfx;
    target->fillScreen(darkBlue);
    
    target->setTextSize(2);
    target->setTextColor(yellow, darkBlue);
    target->setCursor((w - 9 * 12) / 2, 50);
    target->print("TIME CORP");
    
    target->setTextSize(2);
    target->setTextColor(yellow, darkBlue);
    target->setCursor((w - 10 * 12) / 2, 100);
    target->print("LOADING...");
    
    int16_t barW = 198;
    int16_t barX = (w - barW) / 2;
    int16_t barY = 140;
    int16_t barH = 24;
    
    target->drawRect(barX, barY, barW, barH, orange);
    target->drawRect(barX + 1, barY + 1, barW - 2, barH - 2, orange);
    
    target->fillRect(barX, barY, 6, 6, red);
    target->fillRect(barX + barW - 6, barY, 6, 6, red);
    target->fillRect(barX, barY + barH - 6, 6, 6, red);
    target->fillRect(barX + barW - 6, barY + barH - 6, 6, 6, red);
    
    int maxSegments = 10;
    int activeSegments = progress * maxSegments;
    int segmentW = 16;
    int segmentH = 16;
    int gap = 3;
    int startX = barX + 5;
    int startY = barY + 4;
    
    uint16_t segmentColors[10] = {
      0xFEE0, 0xFEE0, 0xFD20, 0xFD20, 0xFA00,
      0xFA00, 0xF800, 0xF800, 0x8000, 0x8000
    };
    
    for (int i = 0; i < activeSegments; i++) {
      int16_t segX = startX + i * (segmentW + gap);
      target->fillRect(segX, startY, segmentW, segmentH, segmentColors[i]);
    }
    
    if (activeSegments < maxSegments) {
      int16_t emptyX = startX + activeSegments * (segmentW + gap);
      int16_t emptyW = (maxSegments - activeSegments) * (segmentW + gap) - gap;
      target->drawRect(emptyX, startY, emptyW, segmentH, neonBlue);
    }
    
    bool blinkState = (elapsed / 400) % 2 == 0;
    if (blinkState) {
      target->setTextSize(1);
      target->setTextColor(0x7BEF, darkBlue);
      target->setCursor((w - 24 * 6) / 2, 195);
      target->print("initiating boot sequence");
    }
    
    if (canvas) {
      canvas->flush();
    }

    // Enable backlight after first clean render to prevent stale screen flicker
    static bool backlightEnabled = false;
    if (!backlightEnabled) {
      digitalWrite(LCD_BL, HIGH);
      backlightEnabled = true;
    }
    
    delay(30);
  }

  if (canvas) {
    delete canvas;
  }
  
  gfx->setRotation(currentRotation);
  forceRedraw = true;
}
