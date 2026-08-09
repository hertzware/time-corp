#ifndef BOOT_ANIMATIONS_H
#define BOOT_ANIMATIONS_H

#include <Arduino.h>
#include "Arduino_GFX_Library.h"

// Access global variables in main.cpp
extern Arduino_GFX *gfx;
extern uint8_t currentRotation;
extern bool forceRedraw;

// Boot animation routines
void runOutrunBootAnimation();
void runArcadeBootAnimation();

#endif // BOOT_ANIMATIONS_H
