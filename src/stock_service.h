#ifndef STOCK_SERVICE_H
#define STOCK_SERVICE_H

#include <Arduino.h>

// De-coupled Date & Time structure
struct ClockDateTime {
  uint16_t year;
  uint8_t month;
  uint8_t day;
  uint8_t hour;
  uint8_t minute;
  uint8_t second;
};

// Global stock variables
extern float currentStockPrice;
extern uint32_t lastStockUpdate;
extern const uint32_t STOCK_UPDATE_INTERVAL;
extern String stockSymbol;

// Date & Time Utility
int getDayOfWeek(uint16_t year, uint8_t month, uint8_t day);

// Stock & Market Check Functions
float fetchGoogleStockPrice();
void updateStockPrice();
bool isNasdaqMarketOpen(ClockDateTime dt);

#endif // STOCK_SERVICE_H
