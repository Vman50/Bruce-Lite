// Minimal globals shim for TV-B-Gone integration
#ifndef __GLOBALS__
#define __GLOBALS__

#include <Arduino.h>
#include <vector>
#include <functional>
#include <String.h>

// Basic BruceConfig used by the imported IR code
struct BruceConfig {
    int irTx = 26; // default IR TX pin (matches existing project kIrLed)
    int irRx = 0;
    uint16_t priColor = 0xFFFF;
    uint16_t bgColor = 0x0000;
};

// Option struct used by some Bruce UI helpers
struct Option {
    String label;
    std::function<void()> operation;
    bool selected = false;
    Option(String lbl = "", std::function<void()> op = nullptr) : label(lbl), operation(op) {}
};

extern BruceConfig bruceConfig;
extern std::vector<Option> options;
extern bool returnToMenu;

// Simple button flags used by the imported code
extern volatile bool SelPress;
extern volatile bool EscPress;

// Helper prototypes expected by TV-B-Gone module (minimal implementations provided separately)
void addOptionToMainMenu();
void loopOptions(std::vector<Option> &opts);
void progressHandler(int current, int total);
void displayTextLine(const String &s);
void displayRedStripe(const String &s);
void gsetIrTxPin(bool autoPick);

// Minimal check helper: returns true if button was set; clears the flag
inline bool check(volatile bool &btn) {
    if (!btn) return false;
    btn = false;
    return true;
}

#define LED_OFF LOW

#endif
