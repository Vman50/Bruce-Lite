// Minimal glue to satisfy Bruce TV-B-Gone expectations
#include "../../include/globals.h"
#include <M5StickCPlus.h>
#include <Arduino.h>

// Define the globals declared in globals.h
BruceConfig bruceConfig;
std::vector<Option> options;
bool returnToMenu = false;

volatile bool SelPress = false;
volatile bool EscPress = false;

void addOptionToMainMenu() {
    // No-op for minimal integration; UI will be handled in loopOptions
}

void loopOptions(std::vector<Option> &opts) {
    // Minimal implementation: display the list on Serial / LCD and wait for a Select press
    Serial.println("Choose option:");
    for (size_t i = 0; i < opts.size(); ++i) {
        String lbl = opts[i].label;
        Serial.printf("%u: %s\n", (unsigned)i, lbl.c_str());
    }

    // If there is a single option that sets a region, invoke it immediately
    if (opts.size() == 2) {
        // Assume one is NA, one is EU as TV-B-Gone expects
        // Default to NA (index 0) unless user presses Sel to toggle
        // For simplicity, call option 0 immediately
        if (opts[0].operation) opts[0].operation();
        return;
    }

    unsigned long start = millis();
    // Wait a short time for a user to press select; otherwise continue
    while (millis() - start < 2000) {
        if (SelPress) {
            SelPress = false;
            // pick first option
            if (!opts.empty() && opts[0].operation) opts[0].operation();
            return;
        }
        delay(10);
    }

    // Default behavior: pick first
    if (!opts.empty() && opts[0].operation) opts[0].operation();
}

// Overload used by some modules: returns the selected index (minimal implementation)
int loopOptions(std::vector<Option> &opts, int startIndex) {
    // Call the simple single-argument UI (which selects option 0 by default)
    loopOptions(opts);
    return startIndex;
}

void progressHandler(int current, int total) {
    // Minimal: show percent on Serial and on display if available
    int pct = 0;
    if (total > 0) pct = (current * 100) / total;
    Serial.printf("TV-B-Gone progress: %d/%d (%d%%)\n", current, total, pct);
    if (M5.Lcd.width() > 0) {
        M5.Lcd.fillRect(0, 0, M5.Lcd.width(), 16, TFT_BLACK);
        M5.Lcd.setCursor(0, 0);
        M5.Lcd.setTextColor(TFT_WHITE, TFT_BLACK);
        M5.Lcd.printf("TVBG: %d/%d %d%%", current, total, pct);
    }
}

void displayTextLine(const String &s) {
    Serial.println(s);
    if (M5.Lcd.width() > 0) {
        M5.Lcd.fillRect(0, 16, M5.Lcd.width(), 20, TFT_BLACK);
        M5.Lcd.setCursor(0, 16);
        M5.Lcd.setTextColor(TFT_WHITE, TFT_BLACK);
        M5.Lcd.print(s);
    }
}

void displayRedStripe(const String &s) {
    Serial.println(s);
    if (M5.Lcd.width() > 0) {
        M5.Lcd.fillScreen(TFT_RED);
        M5.Lcd.setCursor(0, 0);
        M5.Lcd.setTextColor(TFT_WHITE, TFT_RED);
        M5.Lcd.print(s);
    }
}

void gsetIrTxPin(bool autoPick) {
    // Keep default bruceConfig.irTx; allow override in future UI
    if (bruceConfig.irTx == 0) bruceConfig.irTx = 26; // default
}
