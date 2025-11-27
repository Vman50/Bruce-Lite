#include <M5StickCPlus.h>
#include <LittleFS.h>
#include "slot_port.h"
#include "theme.h"

// Use the shared canvas sprite from main.cpp
extern TFT_eSprite canvas;

const char* SLOT_HS_FILE = "/slot_highscore.txt";

// Compact slot state
enum SState { S_INIT, S_RUNNING, S_STOPPING, S_FLUSH, S_HIGHSCORE };
static SState sstate = S_INIT;
static int credits_local = 100;
static int bet_local = 10;
static int high_local = 0;
static int reels[3] = {0,0,0};
static bool spinning = false;
static int stopStage = 0;
static unsigned long flushTick = 0;
static int flushCount = 0;

void load_high() {
  if (LittleFS.exists(SLOT_HS_FILE)) {
    File f = LittleFS.open(SLOT_HS_FILE, "r");
    if (f) { high_local = f.readString().toInt(); f.close(); }
  }
}

void save_high() {
  File f = LittleFS.open(SLOT_HS_FILE, "w");
  if (f) { f.print(String(high_local)); f.close(); }
}

void slot_port_update() {
  M5.update();
  // lazy init of FS-backed high score
  static bool inited = false;
  if (!inited) { load_high(); inited = true; }

  // B cycles bet
  if (M5.BtnB.wasPressed()) {
    if (bet_local == 1) bet_local = 5;
    else if (bet_local == 5) bet_local = 10;
    else if (bet_local == 10) bet_local = 20;
    else bet_local = 1;
  }

  // A starts or stops next reel
  if (M5.BtnA.wasPressed()) {
    if (sstate == S_INIT) {
      if (credits_local >= bet_local) {
        credits_local -= bet_local;
        sstate = S_RUNNING; spinning = true; stopStage = 0; 
        // randomize start
        for (int i=0;i<3;i++) reels[i] = random(0,7);
      }
    } else if (sstate == S_RUNNING) {
      if (stopStage < 3) { stopStage++; }
    } else if (sstate == S_FLUSH) {
      if (millis() > flushTick + 200) sstate = S_INIT;
    }
  }

  // Stop logic: when stopStage increased, freeze reel at random symbol
  if (sstate == S_RUNNING && stopStage > 0) {
    // progressively stop reels from left to right
    for (int i=0;i<stopStage && i<3;i++) {
      // if still spinning, stop and set final symbol
      reels[i] = random(0,7);
    }
    if (stopStage >= 3) {
      // evaluate
      sstate = S_FLUSH; spinning = false; flushTick = millis(); flushCount = 0;
      bool win3 = (reels[0]==reels[1] && reels[1]==reels[2]);
      bool win2 = (!win3 && (reels[0]==reels[1] || reels[1]==reels[2] || reels[0]==reels[2]));
      if (win3) { int payout = bet_local * 8; credits_local += payout; if (credits_local > high_local) { high_local = credits_local; save_high(); } }
      else if (win2) { int payout = bet_local * 2; credits_local += payout; if (credits_local > high_local) { high_local = credits_local; save_high(); } }
    }
  }

  // Flush animation
  if (sstate == S_FLUSH) {
    unsigned long t = millis();
    if (t >= flushTick + 200) { flushTick = t; flushCount++; if (flushCount >= 6) sstate = S_INIT; }
  }

  // Render compact UI using shared canvas
  bool flashOn = (sstate == S_FLUSH && (flushCount & 1));
  canvas.fillSprite(flashOn ? currentDark : currentBg);
  // Simple status bar
  canvas.fillRect(0,0,240,26,currentTheme);
  canvas.setTextColor(BLACK); canvas.setTextSize(2);
  canvas.drawString("SLOTS", 6, 4);

  // Credits and bet
  canvas.setTextSize(1); canvas.setTextColor(currentTheme);
  canvas.drawString("CRED: " + String(credits_local), 8, 30);
  canvas.drawRightString("BET: " + String(bet_local), 232, 30, 1);

  // Reels drawn as small boxes with numbers (very small memory)
  int reelW = 58; int reelH = 64; int startX = 18; int gap = 16; int y = 44;
  for (int i=0;i<3;i++) {
    int x = startX + i * (reelW + gap);
    uint16_t bg = spinning && i < stopStage ? currentDark : currentTheme;
    canvas.fillRoundRect(x, y, reelW, reelH, 6, bg);
    canvas.drawRoundRect(x, y, reelW, reelH, 6, WHITE);
    canvas.setTextColor(BLACK); canvas.setTextSize(4);
    canvas.drawCentreString(String(reels[i]), x + reelW/2, y + 10, 1);
  }

  // Controls hint
  canvas.setTextSize(1); canvas.setTextColor(currentText);
  if (sstate == S_INIT) canvas.drawCentreString("A: START | B: BET | Hold B: HS", 120, 125, 1);
  else if (sstate == S_RUNNING) canvas.drawCentreString("A: STOP NEXT | B: BET", 120, 125, 1);

  // High score view on long-press B
  static unsigned long bDownStart = 0; static bool bDownActive = false;
  if (M5.BtnB.isPressed()) {
    if (!bDownActive) { bDownActive = true; bDownStart = millis(); }
    else if (millis() - bDownStart > 1000 && sstate == S_INIT) {
      sstate = S_HIGHSCORE; bDownActive = false;
    }
  } else bDownActive = false;

  if (sstate == S_HIGHSCORE) {
    canvas.fillSprite(currentBg);
    canvas.fillRect(0,0,240,26,currentTheme);
    canvas.setTextColor(BLACK); canvas.setTextSize(2); canvas.drawString("HIGH",6,4);
    canvas.setTextSize(4); canvas.setTextColor(currentText);
    canvas.drawCentreString(String(high_local), 120, 60, 1);
    canvas.setTextSize(1); canvas.setTextColor(LIGHTGREY);
    canvas.drawCentreString("A: RESET | B: BACK", 120, 115, 1);
    if (M5.BtnA.wasPressed()) { high_local = 0; save_high(); }
    if (M5.BtnB.wasPressed()) { sstate = S_INIT; }
  }

  canvas.pushSprite(0,0);
}
