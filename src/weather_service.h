#ifndef WEATHER_SERVICE_H
#define WEATHER_SERVICE_H

#include <Arduino.h>

// Global weather variables
extern float currentTemperature;
extern int currentWeatherCode;
extern float userLatitude;
extern float userLongitude;
extern bool locationResolved;
extern uint32_t lastWeatherUpdate;

// Geolocation & Weather functions
bool resolveLocation();
void updateWeatherData();

#endif // WEATHER_SERVICE_H
