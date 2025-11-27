// Minimal display header to satisfy imported IR module dependencies
#ifndef CORE_DISPLAY_H
#define CORE_DISPLAY_H

#include <Arduino.h>

// Basic prototypes used by the imported IR code. Implementations live in `ir_glue.cpp`.
void displayTextLine(const String &s);
void displayRedStripe(const String &s);
void drawStatusBar(const String &title);
void progressHandler(int current, int total);

#endif // CORE_DISPLAY_H
