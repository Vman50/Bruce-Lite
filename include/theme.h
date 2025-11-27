// Theme variables and functions for BruceLite
#ifndef THEME_H
#define THEME_H

#include <Arduino.h>

// Runtime-configurable theme colors
extern uint16_t currentTheme;
extern uint16_t currentDark;
extern uint16_t currentBg;
extern uint16_t currentText;

// Theme management functions
void loadTheme();
void saveTheme();

#endif // THEME_H
