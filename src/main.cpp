#include <M5StickCPlus.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <FS.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <BleKeyboard.h>
#include <BLEDevice.h>
#include "slot_port.h"
#include "tvbgone.h"
#include "theme.h"

const uint16_t kIrLed = 26;
IRsend irsend(kIrLed);

const int CARD_TRANSITION_MS = 150;
const int TOAST_DURATION_MS = 2000;
const int ITEM_HEIGHT = 27;
const int LIST_TOP = 26;
const int PADDING = 8;
const int SCROLL_BAR_WIDTH = 4;
const int FOCUS_RING_THICKNESS = 2;
const int FOCUS_RING_INNER_GAP = 2;
const int TEXT_SIZE = 2; // universal text size for better readability

const int LOW_BATTERY_THRESHOLD = 15;
const unsigned long SCREEN_DIM_TIMEOUT = 30000;
const unsigned long SCREEN_OFF_TIMEOUT = 120000;
unsigned long lastActivityTime = 0;
int screenBrightness = 7;
bool screenDimmed = false;

struct Settings {
  int brightness = 7;
  bool autoDim = true;
  unsigned long dimTimeout = 30000;
  bool autoReconnectBLE = true;
  int rapidFireDelay = 200;
  String lastKeyboardMAC = "";
  String lastMediaMAC = "";
} settings;
const char* SETTINGS_FILE = "/settings.cfg";

WebServer server(80);
DNSServer dnsServer;
const byte DNS_PORT = 53;
IPAddress apIP(192, 168, 4, 1);

BleKeyboard bleKeyboard("connect for fun", "M5Stack", 100);
BleKeyboard bleMedia("connect for fun", "M5Stack", 100);

uint16_t currentTheme = 0x07E0;
uint16_t currentDark = 0x0200;
uint16_t currentBg = BLACK;
uint16_t currentText = 0x07E0;
const char* THEME_FILE = "/theme.cfg";

enum ToastType { TOAST_INFO, TOAST_SUCCESS, TOAST_ERROR, TOAST_WARNING };
String toastMessage = "";
unsigned long toastEndTime = 0;
ToastType toastType = TOAST_INFO;

bool progressVisible = false;
int progressCurrent = 0;
int progressTotal = 100;
String progressLabel = "";

const uint8_t btIcon[10] = {
  0b00010000,
  0b00011000,
  0b01010100,
  0b00110100,
  0b00011000,
  0b00110100,
  0b01010100,
  0b00011000,
  0b00010000,
  0b00000000
};

TFT_eSprite canvas = TFT_eSprite(&M5.Lcd);

enum State { MAIN_MENU, IR_MENU, FILE_BROWSER, REMOTE_CONTROL, CLOCK_APP, SLOT_GAME, PONG_GAME, THEME_MENU, WIFI_MODE, BLE_MENU, BLE_PAIRING, BLE_SPAM_MENU, BLE_KEYBOARD_MENU, BLE_MEDIA_ACTIVE, BLE_ATTACK_ACTIVE, PLACEHOLDER, UPLOADING, GAMES_MENU, SETTINGS_MENU };
State currentState = MAIN_MENU;
int lastMainMenuIndex = 0;

struct IrCmd { String name; String proto; uint64_t code; int bits; };
IrCmd irCommands[150];
String fileList[50];
int totalFiles = 0;
int totalCmds = 0;

int selectedIndex = 0;
int scrollOffset = 0;
String currentFileName = "";
State previousState = MAIN_MENU;
int savedFileIndex = 0;


const char* mainMenuItems[] = { "IR Remotes", "Clock", "Games", "WiFi", "Bluetooth", "Settings" };
int mainMenuCount = 6;
const char* settingsMenuItems[] = { "Brightness", "Auto Dim", "Dim Timeout", "Auto-Reconnect BLE", "Rapid Fire Delay", "Theme" };
int settingsMenuCount = 6;
const char* irMenuItems[] = { "Custom IR Files", "TV-B-Gone" };
int irMenuCount = 2;
const char* gamesMenuItems[] = { "Slots", "Pong" };
int gamesMenuCount = 2;
const char* bleMenuItems[] = { "Pair Keyboard", "Media Remote", "Keyboard Attacks", "Device Spam" };
int bleMenuCount = 4;
const char* keyboardMenuItems[] = { "Screenshot", "Open Google", "Rick Roll" };
int keyboardMenuCount = 3;
const char* spamMenuItems[] = { "Evil Apple Juice", "Sour Apple", "Android Fast Pair" };
int spamMenuCount = 3;

RTC_TimeTypeDef RTC_TimeStruct;
unsigned long lastUpdate = 0;
unsigned long lastIrFire = 0;
unsigned long confirmationEndTime = 0;

int lastRenderedState = -1;
int lastRenderedIndex = -1;
bool forceRedraw = true;

int credits = 100; bool isSpinning = false; unsigned long spinStart = 0;
int slots[3] = {7, 7, 7}; int stopIndex = 0; String statusMsg = "BET: 10";
bool winAnimationActive = false; unsigned long winAnimationEnd = 0;
int bet = 10;
enum SlotsState { SLOTS_INIT, SLOTS_RUNNING, SLOTS_STOPPING, SLOTS_FLUSH, SLOTS_HIGHSCORE };
SlotsState slotsState = SLOTS_INIT;
int stopStage = 0; // which column will be stopped next
unsigned long flushTick = 0; int flushCount = 0;
unsigned long btnBPressStart = 0;
bool btnBPressActive = false;

unsigned long bleBtnAPressStart = 0;
bool bleBtnAPressActive = false;
unsigned long bleBtnBPressStart = 0;
bool bleBtnBPressActive = false;

// Back button (power) double-press detection
unsigned long lastBackPressTime = 0;
int backPressCount = 0;

const int REEL_COUNT = 3;
const int SYMBOL_COUNT = 10;
const float SYMBOL_ANGLE = 360.0f / SYMBOL_COUNT;
float reelAngle[REEL_COUNT] = {0,0,0};
float reelVel[REEL_COUNT] = {0,0,0};
float reelAcc[REEL_COUNT] = {0,0,0};
enum ReelState { R_STOPPED, R_SPINNING, R_BRAKING };
ReelState reelState[REEL_COUNT] = { R_STOPPED, R_STOPPED, R_STOPPED };
int reelIndex[REEL_COUNT] = {0,0,0};

int highScore = 0;
const char* HIGHSCORE_FILE = "/highscore.txt";

// --- BLE ATTACK VARS ---
int currentAttackType = 0;
BLEAdvertising *pAdvertising;
std::string bleSpamPayloads[] = {
  "\x18\xff\x75\x00\x09\x06\x04\x03\x02\x01\x04\x03\x02\x01\x04\x03\x02\x01\x04\x03\x02\x01\x04\x03\x02\x01",
  "\x1e\xff\x4c\x00\x07\x19\x01\x0a\x20\x63\x38\x64\x33\x31\x37\x35\x63\x39\x31\x64\x34\x34\x62\x33\x31\x30\x31",
  "\x15\xff\x75\x00\x42\x0e\x01\x06\x03\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c"
};

void renderMainMenu();
void renderListMenu();
void renderClock();
void renderWiFi();
void renderBleMenu(String title, const char* items[], int itemCount);
void updateSlotGame();
void drawStatusBar(String title);
void drawBattery(int x, int y);
void stopWiFi();
void loadFileList();
void loadFileCommands(String filename);
void handleFileUpload();
void handleSerialCommands();
void renderMediaRemote();
void renderBleAttackScreen();
void renderBlePairing();
void renderThemeMenu();
void showToast(String msg, ToastType type = TOAST_INFO);
void drawToast();
void showProgress(String label, int current, int total);
void hideProgress();
void drawProgress();
void loadSettings();
void saveSettings();
void renderSettingsMenu();
void drawBatteryIcon(int x, int y, int width, int height);
void updateActivity();
void checkPowerManagement();
void attemptBLEReconnect();
void stopBle();
void drawFocusRing(int x, int y, int w, int h, uint16_t colorOuter, uint16_t colorInner, int radius = 6);
void handleSelect();
int mapUserBrightness(int userLevel) {
  // Tuned for M5StickC Plus 1.1 so each level is visibly distinct
  // 1..10 -> {3,4,5,6,7,9,11,13,14,15}
  static const int curve[10] = {3,4,5,6,7,9,11,13,14,15};
  if (userLevel < 1) userLevel = 1;
  if (userLevel > 10) userLevel = 10;
  return curve[userLevel - 1];
}
void goBack();
void moveCursor();
void moveCursorBack();
void fireIR(int index);
void fireAll();
void startWiFi();
void startMediaRemote();
void startKeyboardAttack();
void startSpamAttack();
void startTVBGone();
String cfg_get_string(const String &path, const String &key, const String &def);
int cfg_get_int(const String &path, const String &key, int def);
void openUrlForOs(const String &os, const String &url);
void readHighScore();
void writeHighScore();
void updatePong();
// Basic arc drawer to mimic Bruce's drawArc using TFT_eSprite
void drawArcBasic(TFT_eSprite &spr, int cx, int cy, int outerR, int innerR, int startDeg, int endDeg, uint16_t color) {
  if (startDeg > endDeg) { int t = startDeg; startDeg = endDeg; endDeg = t; }
  if (outerR < innerR) { int t = outerR; outerR = innerR; innerR = t; }
  for (int r = innerR; r <= outerR; ++r) {
    for (int a = startDeg; a <= endDeg; ++a) {
      float rad = a * PI / 180.0f;
      int x = cx + (int)(cos(rad) * r);
      int y = cy + (int)(sin(rad) * r);
      spr.drawPixel(x, y, color);
    }
  }
}

void updateSlotGame() {
  slot_port_update();
}

void handleFileUpload() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    String filename = upload.filename;
    if (!filename.startsWith("/")) filename = "/" + filename;
    Serial.printf("Upload Start: %s\n", filename.c_str());
    File f = LittleFS.open(filename, "w");
    if (f) f.close();
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    String filename = upload.filename;
    if (!filename.startsWith("/")) filename = "/" + filename;
    File f = LittleFS.open(filename, "a");
    if (f) {
      f.write(upload.buf, upload.currentSize);
      f.close();
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    String filename = upload.filename;
    if (!filename.startsWith("/")) filename = "/" + filename;
    Serial.printf("Upload Finished: %s (%u bytes)\n", filename.c_str(), (unsigned int)upload.totalSize);
  }
}

void readHighScore() {
  if (LittleFS.exists(HIGHSCORE_FILE)) {
    File f = LittleFS.open(HIGHSCORE_FILE, "r");
    if (f) {
      String s = f.readString();
      highScore = s.toInt();
      f.close();
    }
  }
}

void writeHighScore() {
  File f = LittleFS.open(HIGHSCORE_FILE, "w");
  if (f) {
    f.print(String(highScore));
    f.close();
  }
}

void updatePong() {
  static bool initialized = false;
  static float ballX, ballY, ballVX, ballVY;
  static int playerY, aiY;
  static int playerScore = 0, aiScore = 0;
  const int paddleW = 4; const int paddleH = 28;
  const float paddleSpeed = 120.0f; // pixels per second

  M5.update();
  unsigned long now = millis();
  static unsigned long last = 0;
  float dt = 0.0f;
  if (last) dt = (now - last) / 1000.0f;
  last = now;

  if (!initialized) {
    playerY = 60; aiY = 60; playerScore = 0; aiScore = 0;
    ballX = 120; ballY = 68; ballVX = 140; ballVY = 90; initialized = true;
  }

  // Player controls (A up, B down)
  if (M5.BtnA.isPressed()) playerY -= (int)(paddleSpeed * dt);
  if (M5.BtnB.isPressed()) playerY += (int)(paddleSpeed * dt);
  if (playerY < 0) playerY = 0; if (playerY > 135 - paddleH) playerY = 135 - paddleH;

  // Simple AI follows ball with limited speed
  if (aiY + paddleH/2 < ballY) aiY += (int)(paddleSpeed * 0.85f * dt);
  if (aiY + paddleH/2 > ballY) aiY -= (int)(paddleSpeed * 0.85f * dt);
  if (aiY < 0) aiY = 0; if (aiY > 135 - paddleH) aiY = 135 - paddleH;

  // Ball physics
  ballX += ballVX * dt; ballY += ballVY * dt;
  // top/bottom bounce
  if (ballY <= 2) { ballY = 2; ballVY = -ballVY; }
  if (ballY >= 133) { ballY = 133; ballVY = -ballVY; }

  // Player paddle collision (left)
  if (ballX <= 10 + paddleW && ballX >= 6) {
    if (ballY >= playerY && ballY <= playerY + paddleH) {
      ballX = 10 + paddleW; ballVX = fabs(ballVX);
      // add spin
      float hit = ((ballY - (playerY + paddleH/2)) / (paddleH/2));
      ballVY += hit * 80;
    }
  }
  if (ballX >= 240 - 10 - paddleW && ballX <= 240 - 6) {
    if (ballY >= aiY && ballY <= aiY + paddleH) {
      ballX = 240 - 10 - paddleW; ballVX = -fabs(ballVX);
      float hit = ((ballY - (aiY + paddleH/2)) / (paddleH/2));
      ballVY += hit * 80;
    }
  }

  if (ballX < 0) { aiScore++; ballX = 120; ballY = 68; ballVX = 140; ballVY = 90; }
  if (ballX > 240) { playerScore++; ballX = 120; ballY = 68; ballVX = -140; ballVY = 90; }

  canvas.fillSprite(currentBg);
  drawStatusBar("PONG");
  for (int y=30; y<120; y+=8) canvas.drawFastVLine(120, y, 4, currentDark);
  canvas.fillRect(6, playerY, paddleW, paddleH, currentTheme);
  canvas.fillRect(240-6-paddleW, aiY, paddleW, paddleH, currentTheme);
  canvas.fillRect((int)ballX - 2, (int)ballY - 2, 4, 4, currentText);
  canvas.setTextColor(currentTheme); canvas.setTextSize(2);
  canvas.drawString(String(playerScore), 40, 34);
  canvas.drawRightString(String(aiScore), 200, 34, 1);
  canvas.pushSprite(0,0);
}

void setup() {
  M5.begin();
  M5.Lcd.setRotation(3);
  randomSeed(analogRead(0));
  
  canvas.createSprite(240, 135);
  canvas.setTextSize(2);
  
  irsend.begin();
  Serial.begin(115200);

  if(!LittleFS.begin(true)) {
    canvas.fillSprite(RED); canvas.drawString("FS Error", 10, 10); canvas.pushSprite(0,0); while(1);
  }
  readHighScore();
  loadTheme();
  loadSettings();
  int u = settings.brightness; if (u < 1) u = 1; if (u > 10) u = 10;
  M5.Axp.ScreenBreath(mapUserBrightness(u));
  lastActivityTime = millis();
  
  renderMainMenu();
  forceRedraw = true;
}

void loop() {
  M5.update(); 
  handleSerialCommands();
  checkPowerManagement();
  
  if (currentState == BLE_MEDIA_ACTIVE || currentState == BLE_ATTACK_ACTIVE) {
    attemptBLEReconnect();
  }
  
  bool needsRedraw = forceRedraw || 
                     (lastRenderedState != currentState) || 
                     (lastRenderedIndex != selectedIndex) ||
                     (currentState == CLOCK_APP) || 
                     (currentState == SLOT_GAME) || 
                     (currentState == PONG_GAME) ||
                     (progressVisible) ||
                     (millis() < toastEndTime);
  
  if (needsRedraw && millis() - lastUpdate > 33) {
    lastRenderedState = currentState;
    lastRenderedIndex = selectedIndex;
    forceRedraw = false;
    if (currentState == CLOCK_APP) renderClock();
    else if (currentState == SLOT_GAME) updateSlotGame();
    else if (currentState == PONG_GAME) updatePong();
    else if (currentState == THEME_MENU) renderThemeMenu();
    else if (currentState == SETTINGS_MENU) renderSettingsMenu();
    else if (currentState == WIFI_MODE) renderWiFi();
    else if (currentState == IR_MENU) renderBleMenu("IR REMOTES", irMenuItems, irMenuCount);
    else if (currentState == GAMES_MENU) renderBleMenu("GAMES", gamesMenuItems, gamesMenuCount);
    else if (currentState == BLE_MENU) renderBleMenu("BLUETOOTH", bleMenuItems, bleMenuCount);
    else if (currentState == BLE_SPAM_MENU) renderBleMenu("DEVICE SPAM", spamMenuItems, spamMenuCount);
    else if (currentState == BLE_KEYBOARD_MENU) renderBleMenu("KEYBOARD ATTACKS", keyboardMenuItems, keyboardMenuCount);
    else if (currentState == BLE_PAIRING) renderBlePairing();
    else if (currentState == BLE_MEDIA_ACTIVE) renderMediaRemote();
    else if (currentState == BLE_ATTACK_ACTIVE) renderBleAttackScreen();
    else if (currentState == MAIN_MENU) renderMainMenu();
    else renderListMenu();
    
    drawProgress();
    
    lastUpdate = millis();
  }

  // Handle double-press on the power/back button to go back on list menus
  static bool lastPowerState = false;
  bool currentPowerState = (M5.Axp.GetBtnPress() > 0);
  if (!lastPowerState && currentPowerState) {
    unsigned long nowMs = millis();
    if (nowMs - lastBackPressTime <= 500) {
      backPressCount++;
    } else {
      backPressCount = 1;
    }
    lastBackPressTime = nowMs;

    // If in an active BLE mode, always stop and go back on any press
    if (currentState == BLE_ATTACK_ACTIVE || currentState == BLE_MEDIA_ACTIVE) {
      stopBle();
      goBack();
    } else if (backPressCount >= 2) {
      // Double press detected: go back one level (applies to non-main menus)
      goBack();
      backPressCount = 0;
    }
    updateActivity();
    forceRedraw = true;
    lastPowerState = currentPowerState;
    return;
  }
  lastPowerState = currentPowerState;

  if (currentState != MAIN_MENU && currentState != IR_MENU && currentState != GAMES_MENU && currentState != SETTINGS_MENU && currentState != FILE_BROWSER && currentState != REMOTE_CONTROL
      && currentState != BLE_MENU && currentState != BLE_PAIRING && currentState != BLE_KEYBOARD_MENU && currentState != BLE_SPAM_MENU && currentState != THEME_MENU) return;


  if (M5.BtnB.wasPressed()) { moveCursor(); updateActivity(); forceRedraw = true; }
  if (M5.BtnA.wasPressed()) { handleSelect(); updateActivity(); forceRedraw = true; }
  
  if (currentState == REMOTE_CONTROL) {
     String check = currentFileName; check.toUpperCase();
      if (check.indexOf("UNIVERSAL") >= 0) {
        if (M5.BtnA.isPressed()) {
         if (millis() - lastIrFire > 100) { fireUniversalFile(currentFileName); lastIrFire = millis(); }
        }
      } else {
        if (M5.BtnA.isPressed()) {
         if (millis() - lastIrFire > 100) { fireIR(selectedIndex); lastIrFire = millis(); }
        }
      }
  }

}

void moveCursor() {
  int maxItems = 0;
  if (currentState == MAIN_MENU) maxItems = mainMenuCount;
  else if (currentState == IR_MENU) maxItems = irMenuCount;
  else if (currentState == GAMES_MENU) maxItems = gamesMenuCount;
  else if (currentState == SETTINGS_MENU) maxItems = settingsMenuCount;
  else if (currentState == FILE_BROWSER) maxItems = totalFiles;
  else if (currentState == REMOTE_CONTROL) maxItems = totalCmds;
  else if (currentState == THEME_MENU) maxItems = 8; // number of color presets
  else if (currentState == BLE_MENU) maxItems = bleMenuCount;
  else if (currentState == BLE_PAIRING) maxItems = 1;
  else if (currentState == BLE_KEYBOARD_MENU) maxItems = keyboardMenuCount;
  else if (currentState == BLE_SPAM_MENU) maxItems = spamMenuCount;
  
  selectedIndex++;
  if (selectedIndex >= maxItems) { selectedIndex = 0; scrollOffset = 0; }
  if (currentState == MAIN_MENU) { lastMainMenuIndex = selectedIndex; }
  
  if (currentState == IR_MENU || currentState == FILE_BROWSER || currentState == REMOTE_CONTROL) {
    if (selectedIndex >= scrollOffset + 4) scrollOffset = selectedIndex - 3;
    if (selectedIndex < scrollOffset) scrollOffset = selectedIndex;
  }
}

void moveCursorBack() {
  int maxItems = 0;
  if (currentState == MAIN_MENU) maxItems = mainMenuCount;
  else if (currentState == IR_MENU) maxItems = irMenuCount;
  else if (currentState == GAMES_MENU) maxItems = gamesMenuCount;
  else if (currentState == SETTINGS_MENU) maxItems = settingsMenuCount;
  else if (currentState == FILE_BROWSER) maxItems = totalFiles;
  else if (currentState == REMOTE_CONTROL) maxItems = totalCmds;
  else if (currentState == THEME_MENU) maxItems = 8;
  else if (currentState == BLE_MENU) maxItems = bleMenuCount;
  else if (currentState == BLE_PAIRING) maxItems = 1;
  else if (currentState == BLE_KEYBOARD_MENU) maxItems = keyboardMenuCount;
  else if (currentState == BLE_SPAM_MENU) maxItems = spamMenuCount;
  
  selectedIndex--;
  if (selectedIndex < 0) { selectedIndex = maxItems - 1; scrollOffset = (maxItems > 4) ? maxItems - 4 : 0; }
  if (currentState == MAIN_MENU) { lastMainMenuIndex = selectedIndex; }
  
  if (currentState == IR_MENU || currentState == FILE_BROWSER || currentState == REMOTE_CONTROL) {
    if (selectedIndex < scrollOffset) scrollOffset = selectedIndex;
    if (selectedIndex >= scrollOffset + 4) scrollOffset = selectedIndex - 3;
  }
}

void handleSelect() {
  if (currentState == MAIN_MENU) {
    lastMainMenuIndex = selectedIndex;
    if (selectedIndex == 0) { currentState = IR_MENU; selectedIndex = 0; }
    else if (selectedIndex == 1) currentState = CLOCK_APP; 
    else if (selectedIndex == 2) { currentState = GAMES_MENU; selectedIndex = 0; }
    else if (selectedIndex == 3) startWiFi();
    else if (selectedIndex == 4) { currentState = BLE_MENU; selectedIndex = 0; }
    else if (selectedIndex == 5) { currentState = SETTINGS_MENU; selectedIndex = 0; }
      else { currentState = PLACEHOLDER; }        
  }
  else if (currentState == SETTINGS_MENU) {
    if (selectedIndex == 0) { // Brightness
      settings.brightness++;
      if (settings.brightness > 10) settings.brightness = 1;
      int u = settings.brightness;
      M5.Axp.ScreenBreath(mapUserBrightness(u));
      saveSettings();
      showToast("Brightness: " + String(settings.brightness) + "/10", TOAST_SUCCESS);
    }
    else if (selectedIndex == 1) { // Auto Dim
      settings.autoDim = !settings.autoDim;
      saveSettings();
      showToast(settings.autoDim ? "Auto-Dim ON" : "Auto-Dim OFF", TOAST_SUCCESS);
    }
    else if (selectedIndex == 2) { // Dim Timeout
      if (settings.dimTimeout == 15000) settings.dimTimeout = 30000;
      else if (settings.dimTimeout == 30000) settings.dimTimeout = 60000;
      else if (settings.dimTimeout == 60000) settings.dimTimeout = 120000;
      else settings.dimTimeout = 15000;
      saveSettings();
      showToast("Timeout: " + String(settings.dimTimeout / 1000) + "s", TOAST_SUCCESS);
    }
    else if (selectedIndex == 3) { // Auto-Reconnect BLE
      settings.autoReconnectBLE = !settings.autoReconnectBLE;
      saveSettings();
      showToast(settings.autoReconnectBLE ? "Auto-Reconnect ON" : "Auto-Reconnect OFF", TOAST_SUCCESS);
    }
    else if (selectedIndex == 4) { // Rapid Fire Delay
      if (settings.rapidFireDelay == 10) settings.rapidFireDelay = 25;
      else if (settings.rapidFireDelay == 25) settings.rapidFireDelay = 50;
      else if (settings.rapidFireDelay == 50) settings.rapidFireDelay = 100;
      else if (settings.rapidFireDelay == 100) settings.rapidFireDelay = 200;
      else settings.rapidFireDelay = 10;
      saveSettings();
      showToast("Delay: " + String(settings.rapidFireDelay) + "ms", TOAST_SUCCESS);
    }
    else if (selectedIndex == 5) { // Theme
      currentState = THEME_MENU;
      selectedIndex = 0;
    }
  }
  else if (currentState == GAMES_MENU) {
    if (selectedIndex == 0) {
      currentState = SLOT_GAME; statusMsg = "BET: 10"; credits = 100;
      // initialize slot game state
      slotsState = SLOTS_INIT;
      stopStage = 0; isSpinning = false;
      for (int i = 0; i < REEL_COUNT; i++) { reelState[i] = R_STOPPED; reelVel[i] = 0; reelAcc[i] = 0; reelAngle[i] = 0; reelIndex[i] = 0; slots[i]=0; }
      btnBPressActive = false; btnBPressStart = 0;
    }
    else if (selectedIndex == 1) { currentState = PONG_GAME; }
  }
  else if (currentState == IR_MENU) {
    if (selectedIndex == 0) loadFileList();
    else if (selectedIndex == 1) startTVBGone();
  }
  else if (currentState == BLE_MENU) {
    if (selectedIndex == 0) { 
      currentState = BLE_PAIRING;
      // Check if already connected when entering pairing screen
      if (!bleKeyboard.isConnected()) {
        bleKeyboard.begin();
      }
    }
    else if (selectedIndex == 1) startMediaRemote();
    else if (selectedIndex == 2) { currentState = BLE_KEYBOARD_MENU; selectedIndex = 0; }
    else if (selectedIndex == 3) { currentState = BLE_SPAM_MENU; selectedIndex = 0; }
  }
  else if (currentState == THEME_MENU) {
    // apply selected preset
    uint16_t colors[] = { 0x0400, 0x0010, 0x8000, 0x8280, 0x4007, 0x0410, 0x8200, 0x8010 };
    if (selectedIndex >= 0 && selectedIndex < 8) {
      currentTheme = colors[selectedIndex];
      currentText = currentTheme;
      uint8_t r = (currentTheme >> 11) & 0x1F;
      uint8_t g = (currentTheme >> 5) & 0x3F;
      uint8_t b = currentTheme & 0x1F;
      r = max(0, r - 3);
      g = max(0, g - 6);
      b = max(0, b - 3);
      currentDark = (r << 11) | (g << 5) | b;
      saveTheme();
      showToast("Theme saved!", TOAST_SUCCESS);
      // return to settings menu
      currentState = SETTINGS_MENU; selectedIndex = 5;
    }
  }
  else if (currentState == BLE_KEYBOARD_MENU) {
    currentAttackType = selectedIndex;
    startKeyboardAttack();
  }
  else if (currentState == BLE_SPAM_MENU) {
    currentAttackType = selectedIndex;
    startSpamAttack();
  }
  else if (currentState == FILE_BROWSER) {
    loadFileCommands(fileList[selectedIndex]);
  }
  else if (currentState == REMOTE_CONTROL) {
    String check = currentFileName; check.toUpperCase();
    if (check.indexOf("UNIVERSAL") >= 0) fireAll();
  }
}

void goBack() {
  State tempState = currentState;
  if (currentState == REMOTE_CONTROL) { 
    currentState = FILE_BROWSER; 
    selectedIndex = savedFileIndex; // Restore the file that was selected
    // Restore scroll position to show the selected file
    if (totalFiles > 4) {
      scrollOffset = selectedIndex;
      if (scrollOffset > totalFiles - 4) scrollOffset = totalFiles - 4;
      if (scrollOffset < 0) scrollOffset = 0;
    } else {
      scrollOffset = 0;
    }
  } 
  else if (currentState == FILE_BROWSER) { 
    currentState = previousState; // Return to IR_MENU
    selectedIndex = 0; 
  }
  else if (currentState == BLE_KEYBOARD_MENU || currentState == BLE_SPAM_MENU || currentState == BLE_PAIRING) { 
    currentState = BLE_MENU; 
    selectedIndex = 0; 
  }
  else if (currentState == GAMES_MENU) {
    currentState = MAIN_MENU;
    selectedIndex = lastMainMenuIndex;
  }
  else if (currentState == SETTINGS_MENU) {
    currentState = MAIN_MENU;
    selectedIndex = lastMainMenuIndex;
  }
  else if (currentState == SLOT_GAME || currentState == PONG_GAME) {
    currentState = GAMES_MENU;
    selectedIndex = 0;
  }
  else if (currentState == BLE_MEDIA_ACTIVE || currentState == BLE_ATTACK_ACTIVE) {
    currentState = previousState; // Return to where we came from
    selectedIndex = 0;
  }
  // Main menu card carousel navigation (go backwards with wrapping)
  else if (currentState == IR_MENU) { 
    currentState = MAIN_MENU; 
    selectedIndex = lastMainMenuIndex; // return to last card
  }
  else if (currentState == CLOCK_APP) {
    currentState = MAIN_MENU;
    selectedIndex = lastMainMenuIndex; // return to last card
  }
  else if (currentState == THEME_MENU) {
    currentState = SETTINGS_MENU;
    selectedIndex = 4; // return to Theme item in settings
  }
  else if (currentState == WIFI_MODE) {
    stopWiFi();
    currentState = MAIN_MENU;
    selectedIndex = lastMainMenuIndex; // return to last card
  }
  else if (currentState == BLE_MENU) {
    currentState = MAIN_MENU;
    selectedIndex = lastMainMenuIndex; // return to last card
  }
  else if (currentState == SETTINGS_MENU) {
    currentState = MAIN_MENU;
    selectedIndex = lastMainMenuIndex; // return to last card
  }
  else if (currentState == MAIN_MENU) {
    // Move backward across cards using the global back button
    selectedIndex = (selectedIndex - 1 + mainMenuCount) % mainMenuCount;
    lastMainMenuIndex = selectedIndex;
  }
  else { 
    currentState = MAIN_MENU; 
    selectedIndex = lastMainMenuIndex; 
    scrollOffset = 0; 
  }
}

void stopBle() {
  delay(100); // Small delay to ensure any pending operations complete
  
  if (bleKeyboard.isConnected()) {
    bleKeyboard.end();
    delay(50);
  }
  
  if (bleMedia.isConnected()) {
    bleMedia.end();
    delay(50);
  }
  
  if (pAdvertising != nullptr) {
    pAdvertising->stop();
    delay(100);
    BLEDevice::deinit(false);
    pAdvertising = nullptr;
  }
}

void startMediaRemote() {
  previousState = currentState; // Remember where we came from
  currentState = BLE_MEDIA_ACTIVE;
  if (!bleMedia.isConnected()) {
    bleMedia.begin();
    showToast("Pairing media...", TOAST_INFO);
  }
}

void startTVBGone() {
  currentState = PLACEHOLDER;
  canvas.fillSprite(currentBg);
  drawStatusBar("TV-B-GONE");
  canvas.setTextColor(currentTheme);
  canvas.drawCentreString("SENDING...", 120, 60, 1);
  canvas.pushSprite(0,0);
  delay(200);

  tvbgone_set_gap_ms(5);
  tvbgone_send_fast_repeats(2);
  tvbgone_send_fast();

  statusMsg = "TV-B-GONE DONE";
  currentState = MAIN_MENU;
}

void startKeyboardAttack() {
  previousState = currentState; // Remember where we came from
  currentState = BLE_ATTACK_ACTIVE;
  statusMsg = "Waiting to connect...";
  if (!bleKeyboard.isConnected()) {
    bleKeyboard.begin();
    showToast("Pairing keyboard...", TOAST_INFO);
  }
}

void executeKeyboardAttack() {
  if (!bleKeyboard.isConnected()) return;

  statusMsg = "Injecting...";
  delay(1000);

  if (currentAttackType == 0) {
    bleKeyboard.press(KEY_LEFT_GUI);
    bleKeyboard.press(KEY_LEFT_SHIFT);
    bleKeyboard.press('s');
    delay(100);
    bleKeyboard.releaseAll();
  }
  else if (currentAttackType == 1) {
    if (bleKeyboard.isConnected()) {
      statusMsg = "Opening Google...";
      bleKeyboard.press(KEY_LEFT_GUI); bleKeyboard.press('r'); delay(100);
      bleKeyboard.releaseAll(); delay(200);
      bleKeyboard.print("https://www.google.com");
      bleKeyboard.press(KEY_RETURN); delay(100);
      bleKeyboard.releaseAll();
    }
  }
  else if (currentAttackType == 2) {
    bleKeyboard.press(KEY_LEFT_GUI); bleKeyboard.press('r'); delay(100);
    bleKeyboard.releaseAll(); delay(200);
    bleKeyboard.print("start https://www.youtube.com/watch?v=dQw4w9WgXcQ");
    bleKeyboard.press(KEY_RETURN); delay(100);
    bleKeyboard.releaseAll();
  }
  statusMsg = "ATTACK SENT";
}

void startSpamAttack() {
  previousState = currentState; // Remember where we came from
  currentState = BLE_ATTACK_ACTIVE;
  BLEDevice::init("");
  pAdvertising = BLEDevice::getAdvertising();
  BLEAdvertisementData oAdvertisementData = BLEAdvertisementData();
  oAdvertisementData.addData(bleSpamPayloads[currentAttackType]);
  pAdvertising->setAdvertisementData(oAdvertisementData);
  pAdvertising->start();
  statusMsg = String(spamMenuItems[currentAttackType]);
}

void renderMainMenu() {
  canvas.fillSprite(currentBg);
  drawStatusBar("MAIN MENU");
  int cardW = 160; int cardH = 90; int cardY = 30; int centerX = (240 - cardW) / 2; 
  int leftCardX = PADDING - cardW;
  int rightCardX = 240 - PADDING;
  canvas.fillRoundRect(leftCardX, cardY + 10, cardW, cardH - 20, 8, currentDark); 
  canvas.fillRoundRect(rightCardX, cardY + 10, cardW, cardH - 20, 8, currentDark); 
  canvas.fillRoundRect(centerX, cardY, cardW, cardH, 8, currentTheme);
  canvas.drawRoundRect(centerX, cardY, cardW, cardH, 8, WHITE);
  canvas.drawRoundRect(centerX+1, cardY+1, cardW-2, cardH-2, 7, currentDark);
  
  int iconCenterX = centerX + cardW / 2;
  int iconCenterY = cardY + 30;
  float scale = 0.8;
  canvas.setTextColor(BLACK);
  
  if (selectedIndex == 0) { // IR Remotes - IR transmitter with waves (from Bruce IRMenu)
    int iconSize = scale * 60;
    int radius = scale * 7;
    int deltaRadius = scale * 10;
    if (iconSize % 2 != 0) iconSize++;
    // IR LED body (vertical rectangle and partial)
    canvas.fillRect(iconCenterX - iconSize / 2, iconCenterY - iconSize / 2, iconSize / 6, iconSize, BLACK);
    canvas.fillRect(iconCenterX - iconSize / 3, iconCenterY - iconSize / 3, iconSize / 6, 2 * iconSize / 3, BLACK);
    // Signal waves (Bruce IR arcs: 220..320 degrees)
    drawArcBasic(canvas, iconCenterX - iconSize / 6, iconCenterY, (int)(2.5 * radius), (int)(2 * radius), 220, 320, BLACK);
    drawArcBasic(canvas, iconCenterX - iconSize / 6, iconCenterY, (int)(2.5 * radius + deltaRadius), (int)(2 * radius + deltaRadius), 220, 320, BLACK);
    drawArcBasic(canvas, iconCenterX - iconSize / 6, iconCenterY, (int)(2.5 * radius + 2 * deltaRadius), (int)(2 * radius + 2 * deltaRadius), 220, 320, BLACK);
  }
  else if (selectedIndex == 1) { // Clock - analog clock (from Bruce ClockMenu)
    int radius = scale * 30;
    int pointerSize = scale * 15;
    // Outer case (arc to match Bruce)
    canvas.drawCircle(iconCenterX, iconCenterY, 1.1 * radius, BLACK);
    canvas.drawCircle(iconCenterX, iconCenterY, radius, BLACK);
    // Pivot center
    canvas.fillCircle(iconCenterX, iconCenterY, radius / 10, BLACK);
    // Hours & minutes (matching Bruce rotation: 10:10 style)
    canvas.drawLine(iconCenterX, iconCenterY, iconCenterX - 2 * pointerSize / 3, iconCenterY - 2 * pointerSize / 3, BLACK);
    canvas.drawLine(iconCenterX, iconCenterY, iconCenterX + pointerSize, iconCenterY - pointerSize, BLACK);
  }
  else if (selectedIndex == 2) { // Games - D-pad controller
    // D-pad cross design (larger)
    canvas.fillRect(iconCenterX - 6, iconCenterY - 16, 12, 32, BLACK); // vertical bar
    canvas.fillRect(iconCenterX - 16, iconCenterY - 6, 32, 12, BLACK); // horizontal bar
    canvas.fillCircle(iconCenterX, iconCenterY, 5, BLACK); // center button
  }
  else if (selectedIndex == 3) { // WiFi - Bruce Wifi icon (dot + arcs 130..230)
    int deltaY = (int)(scale * 20);
    int radius = (int)(scale * 6);
    // Base dot
    canvas.fillCircle(iconCenterX, iconCenterY + deltaY, radius, BLACK);
    // Three arcs per Bruce
    drawArcBasic(canvas, iconCenterX, iconCenterY + deltaY, deltaY + radius, deltaY, 130, 230, BLACK);
    drawArcBasic(canvas, iconCenterX, iconCenterY + deltaY, 2 * deltaY + radius, 2 * deltaY, 130, 230, BLACK);
    drawArcBasic(canvas, iconCenterX, iconCenterY + deltaY, 3 * deltaY + radius, 3 * deltaY, 130, 230, BLACK);
  }
  else if (selectedIndex == 4) { // Bluetooth - Bruce geometry
    int lineWidth = (int)(scale * 5);
    int iconW = (int)(scale * 36);
    int iconH = (int)(scale * 60);
    int radius = (int)(scale * 5);
    int deltaRadius = (int)(scale * 10);
    if (iconW % 2 != 0) iconW++;
    if (iconH % 4 != 0) iconH += 4 - (iconH % 4);
    // Core BT rune lines (approximate thick lines by drawing parallel offsets)
    auto thickLine = [&](int x1,int y1,int x2,int y2){
      for (int o = -(lineWidth/2); o <= (lineWidth/2); ++o) {
        canvas.drawLine(x1+o, y1, x2+o, y2, BLACK);
      }
    };
    thickLine(iconCenterX, iconCenterY + iconH / 4, iconCenterX - iconW, iconCenterY - iconH / 4);
    thickLine(iconCenterX, iconCenterY - iconH / 4, iconCenterX - iconW, iconCenterY + iconH / 4);

    // End caps to suggest thickness
    canvas.fillCircle(iconCenterX - iconW, iconCenterY - iconH / 4, lineWidth/3, BLACK);
    canvas.fillCircle(iconCenterX - iconW, iconCenterY + iconH / 4, lineWidth/3, BLACK);
    canvas.fillCircle(iconCenterX, iconCenterY + iconH / 4, lineWidth/3, BLACK);
    canvas.fillCircle(iconCenterX, iconCenterY - iconH / 4, lineWidth/3, BLACK);

    // Concentric arcs around center (Bruce style: 210-330 degrees)
    drawArcBasic(canvas, iconCenterX, iconCenterY, (int)(2.5 * radius), (int)(2 * radius), 210, 330, BLACK);
    drawArcBasic(canvas, iconCenterX, iconCenterY, (int)(2.5 * radius + deltaRadius), (int)(2 * radius + deltaRadius), 210, 330, BLACK);
    drawArcBasic(canvas, iconCenterX, iconCenterY, (int)(2.5 * radius + 2 * deltaRadius), (int)(2 * radius + 2 * deltaRadius), 210, 330, BLACK);
  }
  else if (selectedIndex == 5) { // Settings - gear (from Bruce ConfigMenu, simplified)
    int radius = scale * 9;
    // Gear teeth (radial lines)
    for (int i = 0; i < 6; i++) {
      float angle = i * 60 * PI / 180.0;
      int x1 = iconCenterX + cos(angle) * 2 * radius;
      int y1 = iconCenterY + sin(angle) * 2 * radius;
      int x2 = iconCenterX + cos(angle) * 3.5 * radius;
      int y2 = iconCenterY + sin(angle) * 3.5 * radius;
      canvas.drawLine(x1, y1, x2, y2, BLACK);
    }
    // Inner and outer circles
    canvas.drawCircle(iconCenterX, iconCenterY, 2.5 * radius, BLACK);
    canvas.drawCircle(iconCenterX, iconCenterY, radius, BLACK);
  }
  
  canvas.setTextColor(BLACK); canvas.setTextSize(TEXT_SIZE);
  canvas.drawCentreString(mainMenuItems[selectedIndex], 120, cardY + 60, 1);
  // focus ring around main card for clarity
  drawFocusRing(centerX, cardY, cardW, cardH, currentText, WHITE, 8);
  canvas.pushSprite(0,0);
}

void renderBleMenu(String title, const char* items[], int itemCount) {
  canvas.fillSprite(currentBg);
  drawStatusBar(title);

  // Full-width menu list
  int itemH = ITEM_HEIGHT; int listTop = LIST_TOP;
  for(int i=0; i<itemCount; i++) {
      if(i == selectedIndex) {
        canvas.fillRect(0, listTop + (i*itemH), 235, itemH, currentTheme);
        canvas.setTextColor(BLACK, currentTheme);
        drawFocusRing(0, listTop + (i*itemH), 235, itemH, currentText, WHITE);
      } else {
        canvas.setTextColor(currentTheme, BLACK);
      }
     // item text with padding
    canvas.setTextSize(TEXT_SIZE);
     canvas.drawString(items[i], PADDING + 2, listTop + (i*itemH) + 5);
     // row separator for non-selected
     if (i != selectedIndex) {
       canvas.drawFastHLine(PADDING, listTop + (i*itemH) + itemH - 1, 220, currentDark);
     }
  }

  drawToast();
  
  canvas.pushSprite(0,0);
}

void renderBleAttackScreen() {
  canvas.fillSprite(currentBg);
  
  bool keyboardAttack = (currentState == BLE_ATTACK_ACTIVE && (currentAttackType < 3 && currentAttackType >= 0));
  bool spamAttack = (currentState == BLE_ATTACK_ACTIVE && (currentAttackType >= 0));

  if (keyboardAttack) {
    if (bleKeyboard.isConnected()) {
      drawStatusBar("ATTACK ACTIVE");
      canvas.setTextColor(currentTheme);
      canvas.setTextSize(TEXT_SIZE);
      
      // Hold A or B to rapid-fire the attack
      static unsigned long lastAttackTime = 0;
      bool btnAHeld = M5.BtnA.isPressed();
      bool btnBHeld = M5.BtnB.isPressed();
      
      if ((btnAHeld || btnBHeld) && (millis() - lastAttackTime > settings.rapidFireDelay)) {
        executeKeyboardAttack();
        lastAttackTime = millis();
        statusMsg = "Sending...";
      }
      
      canvas.drawCentreString(statusMsg, 120, 50, 1);
      canvas.setTextSize(1);
      canvas.drawCentreString("Hold A or B to rapid-fire", 120, 70, 1);
      drawFocusRing(40, 42, 160, 40, currentText, WHITE);
    } else {
      drawStatusBar("WAITING");
      canvas.setTextColor(WHITE);
      canvas.setTextSize(TEXT_SIZE);
      canvas.drawCentreString("Pair:", 120, 50, 1);
      canvas.drawCentreString("connect for fun", 120, 65, 1);
      drawFocusRing(30, 42, 180, 40, currentText, WHITE);
    }
  } else if (spamAttack) {
      drawStatusBar("SPAM ACTIVE");
      canvas.setTextColor(RED);
      canvas.setTextSize(TEXT_SIZE);
      canvas.drawCentreString(String("Broadcasting: ") + statusMsg, 120, 60, 1);
      drawFocusRing(30, 48, 180, 24, currentText, WHITE);
  }
  
  canvas.pushSprite(0,0);
}

void renderBlePairing() {
  canvas.fillSprite(currentBg);
  drawStatusBar("BLE PAIRING");
  
  if (bleKeyboard.isConnected()) {
    canvas.setTextColor(0x07E0); // Green
    canvas.setTextSize(TEXT_SIZE);
    canvas.drawCentreString("Keyboard Paired!", 120, 50, 1);
    canvas.setTextSize(1);
    canvas.drawCentreString("Ready for attacks", 120, 70, 1);
    canvas.drawCentreString("Press Back to continue", 120, 90, 1);
    drawFocusRing(30, 42, 180, 56, currentText, WHITE);
  } else {
    canvas.setTextColor(WHITE);
    canvas.setTextSize(TEXT_SIZE);
    canvas.drawCentreString("Pair:", 120, 50, 1);
    canvas.drawCentreString("connect for fun", 120, 65, 1);
    canvas.setTextSize(1);
    canvas.drawCentreString("Waiting for connection...", 120, 85, 1);
    drawFocusRing(30, 42, 180, 50, currentText, WHITE);
  }
  
  canvas.pushSprite(0,0);
}

void renderMediaRemote() {
  canvas.fillSprite(currentBg);
  drawStatusBar("MEDIA REMOTE");
  if (bleMedia.isConnected()) {
    canvas.setTextColor(currentTheme);
    canvas.setTextSize(TEXT_SIZE);
    canvas.drawCentreString("A: Play/Pause", 120, 55, 1);
    canvas.drawCentreString("B: Next Track", 120, 70, 1);
    drawFocusRing(20, 48, 200, 40, currentText, WHITE);
    if(M5.BtnA.wasPressed()) bleMedia.write(KEY_MEDIA_PLAY_PAUSE);
    if(M5.BtnB.wasPressed()) bleMedia.write(KEY_MEDIA_NEXT_TRACK);
  } else {
    canvas.setTextColor(WHITE);
    canvas.setTextSize(TEXT_SIZE);
    canvas.drawCentreString("Pair:", 120, 50, 1);
    canvas.drawCentreString("connect for fun", 120, 65, 1);
    drawFocusRing(30, 42, 180, 40, currentText, WHITE);
  }
  canvas.pushSprite(0,0);
}

void renderSettingsMenu() {
  canvas.fillSprite(currentBg);
  drawStatusBar("SETTINGS");
  
  // Auto-scroll when selection goes off screen
  int maxVisible = 4;
  if (selectedIndex >= scrollOffset + maxVisible) scrollOffset = selectedIndex - maxVisible + 1;
  if (selectedIndex < scrollOffset) scrollOffset = selectedIndex;
  
  int itemH = 27; int listTop = 26;
  for(int i=0; i<settingsMenuCount; i++) {
    int displayIndex = i - scrollOffset;
    if (displayIndex < 0 || displayIndex >= maxVisible) continue;
    
    if(i == selectedIndex) {
      canvas.fillRect(0, listTop + (displayIndex*itemH), 235, itemH, currentTheme);
      canvas.setTextColor(BLACK, currentTheme);
      drawFocusRing(0, listTop + (displayIndex*itemH), 235, itemH, currentText, WHITE);
    } else {
      canvas.setTextColor(currentTheme, BLACK);
    }
    
    String label = String(settingsMenuItems[i]);
    canvas.setTextSize(TEXT_SIZE);
    canvas.drawString(label, 10, listTop + (displayIndex*itemH) + 3);
    
    // Show current value on right
    String value = "";
    if (i == 0) value = String(settings.brightness) + "/10";
    else if (i == 1) value = settings.autoDim ? "ON" : "OFF";
    else if (i == 2) value = String(settings.dimTimeout / 1000) + "s";
    else if (i == 3) value = settings.autoReconnectBLE ? "ON" : "OFF";
    else if (i == 4) value = String(settings.rapidFireDelay) + "ms";
    else if (i == 5) value = ">";
    
    if (i == selectedIndex) canvas.setTextColor(BLACK, currentTheme);
    else canvas.setTextColor(currentTheme, BLACK);
    canvas.setTextSize(TEXT_SIZE);
    canvas.drawRightString(value, 225, listTop + (displayIndex*itemH) + 3, 1);
  }
  
  canvas.setTextSize(TEXT_SIZE);
  canvas.setTextColor(currentTheme);
  canvas.drawCentreString("A: Toggle/Adjust | B: Next", 120, 125, 1);
  
  drawToast();
  canvas.setTextSize(TEXT_SIZE);
  canvas.pushSprite(0,0);
}

void renderThemeMenu() {
  // 8 preset chooser
  canvas.fillSprite(currentBg);
  drawStatusBar("THEME");
  const char* names[] = { "Matrix Green", "Blue", "Red", "Amber", "Purple", "Cyan", "Orange", "Pink" };
  uint16_t colors[] = { 0x0400, 0x0010, 0x8000, 0x8280, 0x4007, 0x0410, 0x8200, 0x8010 };
  int itemH = 13; int top = 28;
  for (int i = 0; i < 8; ++i) {
    int y = top + i * (itemH + 1);
    if (i == selectedIndex) {
      canvas.fillRect(8, y - 1, 224, itemH + 2, currentTheme);
      drawFocusRing(8, y - 1, 224, itemH + 2, currentText, WHITE);
    }
    // swatch
    canvas.fillRoundRect(14, y, 20, itemH, 4, colors[i]);
    canvas.setTextSize(TEXT_SIZE);
    if (i == selectedIndex) canvas.setTextColor(BLACK, currentTheme);
    else canvas.setTextColor(currentTheme, BLACK);
    canvas.drawString(names[i], 42, y + 2);
  }
  canvas.setTextSize(TEXT_SIZE);
  canvas.setTextColor(currentTheme);
  canvas.drawCentreString("A: Select | B: Next", 120, 130, 1);
  drawToast();
  canvas.pushSprite(0,0);
}


// --- FILE & IR & OTHER FUNCTIONS (UNCHANGED) ---

void loadFileList() {
  previousState = currentState; // Remember we came from IR_MENU
  currentState = FILE_BROWSER; selectedIndex = 0; scrollOffset = 0; totalFiles = 0;
  File root = LittleFS.open("/");
  File file = root.openNextFile();
  while(file && totalFiles < 50){
    if(!file.isDirectory()) {
      String fname = String(file.name());
      if(fname.startsWith("/")) fname = fname.substring(1);
      // Only show .txt files (IR files)
      if(fname.endsWith(".txt")) {
        fileList[totalFiles] = fname;
        totalFiles++;
      }
    }
    file = root.openNextFile();
  }
}

void loadFileCommands(String filename) {
  savedFileIndex = selectedIndex; // Save current file browser position
  currentFileName = filename; currentState = REMOTE_CONTROL; selectedIndex = 0; scrollOffset = 0; totalCmds = 0;
  File f = LittleFS.open("/" + filename, "r");
  if (!f) return;
  while(f.available() && totalCmds < 150) {
    String line = f.readStringUntil('\n'); line.trim();
    if(line.length() > 0 && line.indexOf(':') > 0) {
      int p1 = line.indexOf(':'); int p2 = line.indexOf(','); int p3 = line.lastIndexOf(',');
      irCommands[totalCmds].name = line.substring(0, p1);
      irCommands[totalCmds].proto = line.substring(p1+1, p2);
      String codeStr = line.substring(p2+1, p3);
      irCommands[totalCmds].code = strtoull(codeStr.c_str(), NULL, 16);
      irCommands[totalCmds].bits = line.substring(p3+1).toInt();
      totalCmds++;
    }
  }
  f.close();
}

decode_type_t getProtocolType(String protoName) {
  protoName.toUpperCase();
  if (protoName == "NEC") return NEC;
  if (protoName == "SAMSUNG") return SAMSUNG;
  if (protoName == "LG") return LG;
  if (protoName == "SONY") return SONY;
  if (protoName == "PANASONIC") return PANASONIC;
  if (protoName == "JVC") return JVC;
  if (protoName == "RC5") return RC5;
  if (protoName == "RC6") return RC6;
  if (protoName == "SHARP") return SHARP;
  return UNKNOWN;
}

void fireIR(int index) {
  decode_type_t type = getProtocolType(irCommands[index].proto);
  uint64_t code = irCommands[index].code;
  int bits = irCommands[index].bits;
  if (type == SHARP) {
    Serial.printf("SHARP: sending raw 0x%llx (%d bits)\n", (unsigned long long)code, bits);
    irsend.sendSharpRaw(code, bits);
    delay(50);
    // Fallback: try interpreting the code as device:command (upper:lower byte)
    uint8_t device = (code >> 8) & 0xFF;
    uint8_t command = code & 0xFF;
    uint32_t encoded = irsend.encodeSharp(device, command);
    Serial.printf("SHARP: fallback encode device=0x%02x cmd=0x%02x -> 0x%08x\n", device, command, encoded);
    irsend.sendSharpRaw(encoded);
  } else if (type != UNKNOWN) {
    irsend.send(type, code, bits);
  }
  confirmationEndTime = millis() + 300;
}

// Universal file sending is implemented in the self-contained TV-B-GONE
// module (`tvbgone.cpp`). Use that implementation instead of duplicating it.

void fireAll() {
  showProgress("Sending IR Codes", 0, totalCmds);
  for(int i=0; i<totalCmds; i++) {
    M5.update();
    if(M5.Axp.GetBtnPress() == 2) { hideProgress(); return; }

    showProgress(irCommands[i].name, i + 1, totalCmds);
    canvas.fillSprite(currentBg);
    drawStatusBar("TV-B-GONE");
    drawProgress();
    canvas.setTextColor(currentTheme); canvas.setTextSize(2);
    canvas.drawCentreString(irCommands[i].name, 120, 90, 1);
    canvas.pushSprite(0,0); 
    
    decode_type_t type = getProtocolType(irCommands[i].proto);
      if (type == SHARP) {
        uint64_t code = irCommands[i].code;
        int bits = irCommands[i].bits;
        Serial.printf("SHARP: sending raw 0x%llx (%d bits)\n", (unsigned long long)code, bits);
        irsend.sendSharpRaw(code, bits);
        delay(50);
        uint8_t device = (code >> 8) & 0xFF;
        uint8_t command = code & 0xFF;
        uint32_t encoded = irsend.encodeSharp(device, command);
        Serial.printf("SHARP: fallback encode device=0x%02x cmd=0x%02x -> 0x%08x\n", device, command, encoded);
        irsend.sendSharpRaw(encoded);
      } else if (type != UNKNOWN) {
        irsend.send(type, irCommands[i].code, irCommands[i].bits);
      }
    delay(150); 
  }
  hideProgress();
}

void renderListMenu() {
  canvas.fillSprite(currentBg); 
  String title = "MENU";
  if(currentState == FILE_BROWSER) title = "FILES";
  else if(currentState == REMOTE_CONTROL) { title = currentFileName; title.replace(".txt", ""); }
  else if(currentState == PLACEHOLDER) title = "INFO";
  drawStatusBar(title);
  int itemH = 27; int listTop = 26; 
  int count = 0;
  if (currentState == FILE_BROWSER) count = totalFiles;
  else if (currentState == REMOTE_CONTROL) count = totalCmds;
    if (currentState == PLACEHOLDER) {
      canvas.setTextColor(currentTheme); canvas.setTextSize(1);
      canvas.drawCentreString("Coming Soon", 120, 60, 1);
  } else {
      for(int i=0; i<4; i++) {
         int idx = scrollOffset + i; if(idx >= count) break;
        if(idx == selectedIndex) {
          canvas.fillRect(0, listTop + (i*itemH), 235, itemH, currentTheme); 
          canvas.setTextColor(BLACK, currentTheme); 
          drawFocusRing(0, listTop + (i*itemH), 235, itemH, currentText, WHITE);
        } else { canvas.setTextColor(currentTheme, BLACK); }
         String txt = "";
         if(currentState == FILE_BROWSER) txt = fileList[idx];
         else if(currentState == REMOTE_CONTROL) txt = irCommands[idx].name;
         canvas.drawString(txt, 10, listTop + (i*itemH) + 5);
      }
      if (count > 4) {
        int scrollHeight = 109; int barHeight = (scrollHeight / count) * 4; if (barHeight < 10) barHeight = 10; 
        int barPos = (scrollOffset * scrollHeight) / count;
        canvas.fillRect(236, listTop, 4, scrollHeight, currentDark); 
        canvas.fillRect(236, listTop + barPos, 4, barHeight, currentTheme);
      }
  }
  if (millis() < confirmationEndTime) {
    canvas.fillRect(40, 50, 160, 40, currentTheme);
    canvas.drawRect(40, 50, 160, 40, WHITE);
    canvas.setTextColor(BLACK); canvas.setTextSize(2);
    canvas.drawCentreString("SENT", 120, 62, 1);
  }
  canvas.pushSprite(0,0);
}

void drawStatusBar(String title) {
  canvas.fillRect(0, 0, 240, 26, currentTheme);
  canvas.setTextColor(BLACK, currentTheme); canvas.setTextSize(2);
  canvas.drawString(title, 5, 5);
  drawBattery(190, 5);
}

void drawBatteryIcon(int x, int y, int width, int height) {
  float v = M5.Axp.GetBatVoltage();
  int pct = (int)((v - 3.2) / (4.1 - 3.2) * 100.0);
  if(pct>100) pct=100; if(pct<0) pct=0;
  
  // Battery color based on charge level
  uint16_t fillColor = currentText;
  if (pct <= LOW_BATTERY_THRESHOLD) fillColor = 0xF800; // Red
  else if (pct <= 30) fillColor = 0xFD20; // Orange
  else fillColor = 0x07E0; // Green
  
  // Battery outline
  canvas.drawRect(x, y, width, height, WHITE);
  
  // Battery terminal (small nub on right)
  int termW = 2;
  int termH = height / 2;
  canvas.fillRect(x + width, y + (height - termH) / 2, termW, termH, WHITE);
  
  // Fill level
  int fillW = ((width - 4) * pct) / 100;
  if (fillW > 0) {
    canvas.fillRect(x + 2, y + 2, fillW, height - 4, fillColor);
  }
  
  // Show percentage text if space allows
  if (width >= 30) {
    canvas.setTextSize(1);
    canvas.setTextColor(BLACK, currentTheme);
    canvas.drawRightString(String(pct) + "%", x - 4, y + (height / 2) - 4, 1);
  }
}

void drawFocusRing(int x, int y, int w, int h, uint16_t colorOuter, uint16_t colorInner, int radius) {
  // Outer rounded ring
  canvas.drawRoundRect(x - FOCUS_RING_INNER_GAP, y - FOCUS_RING_INNER_GAP, w + 2 * FOCUS_RING_INNER_GAP, h + 2 * FOCUS_RING_INNER_GAP, radius, colorOuter);
  for (int i = 1; i < FOCUS_RING_THICKNESS; ++i) {
    canvas.drawRoundRect(x - FOCUS_RING_INNER_GAP - i, y - FOCUS_RING_INNER_GAP - i, w + 2 * (FOCUS_RING_INNER_GAP + i), h + 2 * (FOCUS_RING_INNER_GAP + i), max(0, radius - i), colorOuter);
  }
  // Inner subtle rounded ring
  canvas.drawRoundRect(x - 1, y - 1, w + 2, h + 2, max(0, radius - 1), colorInner);
}

void drawBattery(int x, int y) {
  // Draw bluetooth icon if any BLE connection exists
  bool bt = (bleKeyboard.isConnected() || bleMedia.isConnected());
  if (bt) {
    int bx = x - 20; int by = y + 2;
    // Draw 8x10 Bluetooth bitmap
    for (int row = 0; row < 10; row++) {
      for (int col = 0; col < 8; col++) {
        if (btIcon[row] & (1 << (7 - col))) {
          canvas.drawPixel(bx + col, by + row, WHITE);
        }
      }
    }
  }
  
  // Draw battery icon
  drawBatteryIcon(x + 10, y, 24, 12);
}

void renderClock() {
  canvas.fillSprite(BLACK);
  M5.Rtc.GetTime(&RTC_TimeStruct);
  canvas.setTextColor(currentTheme, BLACK); canvas.setTextSize(5);
  String h = (RTC_TimeStruct.Hours < 10 ? "0" : "") + String(RTC_TimeStruct.Hours);
  String m = (RTC_TimeStruct.Minutes < 10 ? "0" : "") + String(RTC_TimeStruct.Minutes);
  canvas.drawCentreString(h + ":" + m, 120, 35, 1);
  float v = M5.Axp.GetBatVoltage();
  int pct = (int)((v - 3.2) / (4.1 - 3.2) * 100.0);
  canvas.setTextSize(1);
  canvas.drawCentreString("Battery: " + String(pct) + "%", 120, 100, 1);
  drawFocusRing(40, 28, 160, 50, currentText, WHITE);
  canvas.pushSprite(0,0);
}

void handleSerialCommands() {
  if (Serial.available() > 0) {
    String cmd = Serial.readStringUntil('\n'); cmd.trim();
    if (cmd.startsWith("UPLOAD")) {
      currentState = UPLOADING;
      String fileName = "/" + cmd.substring(7, cmd.indexOf(' ', 7));
      int fileSize = cmd.substring(cmd.lastIndexOf(' ') + 1).toInt();
      canvas.fillSprite(currentTheme); canvas.setTextColor(BLACK); canvas.setTextSize(2);
      canvas.drawString("RX DATA...", 10, 50); canvas.drawString(fileName, 10, 80); canvas.pushSprite(0,0);
      if (LittleFS.exists(fileName)) LittleFS.remove(fileName);
      File f = LittleFS.open(fileName, "w");
      if (f) {
        Serial.println("READY"); int totalRead = 0; unsigned long t = millis();
        while (totalRead < fileSize && millis() - t < 10000) {
          if (Serial.available()) { f.write(Serial.read()); totalRead++; t = millis(); }
        }
        f.close(); Serial.println("DONE"); currentState = MAIN_MENU;
      }
    }
  }
}

void startWiFi() {
  currentState = WIFI_MODE;
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  WiFi.softAP("BruceLite", "12345678");
  dnsServer.start(DNS_PORT, "cool.shit", apIP);
  
  server.on("/", HTTP_GET, []() {
    String html = "<html><head><style>body{background:#000;color:#07E000;font-family:Courier New,monospace;text-align:center;margin:20px;}h1{border-bottom:2px solid #07E000;display:inline-block;padding:10px;} .box{background:#111;border:1px solid #07E000;padding:12px;display:inline-block;border-radius:8px;margin:8px;} a{color:#07E000;} table{color:#07E000;margin:0 auto;} td{padding:6px;} input,select{padding:6px;margin:4px;} </style></head><body>";
    html += "<h1>BruceLite File Manager</h1>";
    html += "<div class='box'><h3>Upload File</h3>";
    html += "<form method='POST' action='/upload' enctype='multipart/form-data'><input type='file' name='file'><br><input type='submit' value='Upload'></form></div>";

    html += "<div class='box'><h3>Create Rapid Fire Config</h3>";
    html += "<form method='POST' action='/create_rapid'>";
    html += "CHAR: <input name='char' value='a' size='2'> REPEATS: <input name='repeats' value='20' size='4'> GAP_MS: <input name='gap' value='50' size='4'><br>";
    html += "OS: <select name='os'><option>WINDOWS</option><option>MAC</option><option>CHROME</option></select> URL: <input name='url' size='30' placeholder='optional'><br>";
    html += "<input type='submit' value='Create Rapid Fire'></form></div>";

    html += "<div class='box'><h3>Theme Color Picker</h3>";
    html += "<form method='POST' action='/set_theme'>";
    html += "Pick Color: <input type='color' name='color' value='#00ff00'><br>";
    html += "<input type='submit' value='Set Theme Color'></form></div>";

    html += "<div class='box'><h3>Files on LittleFS</h3>";
    html += "<table><tr><th>File</th><th>Actions</th></tr>";
    File root = LittleFS.open("/");
    File file = root.openNextFile();
    while (file) {
      if (!file.isDirectory()) {
        String fname = String(file.name());
        if (fname.startsWith("/")) fname = fname.substring(1);
        html += "<tr><td>" + fname + "</td>";
        html += "<td><a href='/view?file=" + fname + "' target='_blank'>View</a> ";
        html += "<a href='/delete?file=" + fname + "'>Delete</a></td></tr>";
      }
      file = root.openNextFile();
    }
    root.close();
    html += "</table></div>";
    html += "</body></html>";
    server.send(200, "text/html", html);
  });

  server.on("/upload", HTTP_POST, []() { server.send(200, "text/plain", "File Uploaded!"); }, handleFileUpload);

  server.on("/view", HTTP_GET, []() {
    String fname = server.arg("file");
    if (!fname.startsWith("/")) fname = "/" + fname;
    if (!LittleFS.exists(fname)) { server.send(404, "text/plain", "Not found"); return; }
    File f = LittleFS.open(fname, "r");
    String content = f.readString(); f.close();
    server.send(200, "text/plain", content);
  });

  server.on("/delete", HTTP_GET, []() {
    String fname = server.arg("file");
    if (!fname.startsWith("/")) fname = "/" + fname;
    if (LittleFS.exists(fname)) LittleFS.remove(fname);
    server.sendHeader("Location", "/");
    server.send(303, "text/plain", "");
  });

  server.on("/create_rapid", HTTP_POST, []() {
    String ch = server.arg("char");
    String repeats = server.arg("repeats");
    String gap = server.arg("gap");
    String os = server.arg("os");
    String url = server.arg("url");
    File f = LittleFS.open("/rapid_fire.cfg", "w");
    if (f) {
      f.printf("CHAR=%s\nREPEATS=%s\nGAP_MS=%s\nOS=%s\nOPEN_URL=%s\n", ch.c_str(), repeats.c_str(), gap.c_str(), os.c_str(), url.c_str());
      f.close();
    }
    server.sendHeader("Location", "/");
    server.send(303, "text/plain", "");
  });

  server.on("/set_theme", HTTP_POST, []() {
    String hexColor = server.arg("color");
    if (hexColor.startsWith("#")) hexColor = hexColor.substring(1);
    unsigned long rgb24 = strtoul(hexColor.c_str(), NULL, 16);
    uint8_t r = (rgb24 >> 16) & 0xFF;
    uint8_t g = (rgb24 >> 8) & 0xFF;
    uint8_t b = rgb24 & 0xFF;
    // Convert RGB888 to RGB565
    uint16_t r5 = (r >> 3) & 0x1F;
    uint16_t g6 = (g >> 2) & 0x3F;
    uint16_t b5 = (b >> 3) & 0x1F;
    currentTheme = (r5 << 11) | (g6 << 5) | b5;
    currentText = currentTheme;
    // derive dark
    uint8_t rd = max(0, r5 - 3);
    uint8_t gd = max(0, g6 - 6);
    uint8_t bd = max(0, b5 - 3);
    currentDark = (rd << 11) | (gd << 5) | bd;
    saveTheme();
    server.sendHeader("Location", "/");
    server.send(303, "text/plain", "");
  });

  server.begin();
}

void stopWiFi() {
  server.stop();
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
}

void renderWiFi() {
  canvas.fillSprite(currentBg);
  drawStatusBar("WIFI SERVER");

  canvas.setTextColor(WHITE);
  canvas.setTextSize(TEXT_SIZE);
  canvas.drawCentreString("SSID: BruceLite", 120, 45, 1);
  canvas.drawCentreString("Pass: 12345678", 120, 60, 1);
  
  canvas.setTextColor(currentTheme);
  canvas.drawCentreString("URL: cool.shit", 120, 85, 1);
  
  canvas.setTextSize(TEXT_SIZE);
  canvas.setTextColor(LIGHTGREY);
  canvas.drawCentreString("Power: Stop", 120, 115, 1);
  
  canvas.pushSprite(0,0);
}

// Read a simple key=value config from LittleFS and return value or default
String cfg_get_string(const String &path, const String &key, const String &def="") {
  if (!LittleFS.exists(path)) return def;
  File f = LittleFS.open(path, "r");
  if (!f) return def;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;
    if (line.startsWith("#")) continue;
    int p = line.indexOf('=');
    if (p <= 0) continue;
    String k = line.substring(0, p); k.trim(); k.toUpperCase();
    String v = line.substring(p+1); v.trim();
    if (k == key) { f.close(); return v; }
  }
  f.close();
  return def;
}

int cfg_get_int(const String &path, const String &key, int def=0) {
  String v = cfg_get_string(path, key, "");
  if (v.length() == 0) return def;
  return v.toInt();
}

// Open a URL using key sequences appropriate for the OS: WINDOWS, MAC, CHROME
void openUrlForOs(const String &os, const String &url) {
  if (!bleKeyboard.isConnected()) return;
  String u = url;
  if (u.length() == 0) return;
  String up = os; up.toUpperCase();
  if (up == "MAC") {
    // Spotlight: CMD+SPACE, type URL, Enter
    bleKeyboard.press(KEY_LEFT_GUI); bleKeyboard.press(' '); delay(100);
    bleKeyboard.releaseAll(); delay(200);
    bleKeyboard.print(u);
    bleKeyboard.press(KEY_RETURN); delay(100);
    bleKeyboard.releaseAll();
  } else if (up == "CHROME" || up == "CHROMEOS") {
    // ChromeOS: focus address bar with CTRL+L, type URL, Enter
    bleKeyboard.press(KEY_LEFT_CTRL); bleKeyboard.press('l'); delay(50);
    bleKeyboard.releaseAll(); delay(150);
    bleKeyboard.print(u);
    bleKeyboard.press(KEY_RETURN); delay(100);
    bleKeyboard.releaseAll();
  } else {
    // Default to WINDOWS behavior: GUI+R (Run dialog), type URL, Enter
    bleKeyboard.press(KEY_LEFT_GUI); bleKeyboard.press('r'); delay(100);
    bleKeyboard.releaseAll(); delay(200);
    bleKeyboard.print(u);
    bleKeyboard.press(KEY_RETURN); delay(100);
    bleKeyboard.releaseAll();
  }
}

// --- TOAST NOTIFICATION SYSTEM ---
void showToast(String msg, ToastType type) {
  toastMessage = msg;
  toastType = type;
  toastEndTime = millis() + TOAST_DURATION_MS;
  updateActivity();
}

void drawToast() {
  if (millis() < toastEndTime && toastMessage.length() > 0) {
    int w = 180; int h = 26;
    int x = (240 - w) / 2; int y = 100;
    
    // Color-coded toast backgrounds
    uint16_t bgColor = currentTheme;
    uint16_t borderColor = WHITE;
    if (toastType == TOAST_SUCCESS) {
      bgColor = 0x0400; // Dark green
      borderColor = 0x07E0; // Bright green
    } else if (toastType == TOAST_ERROR) {
      bgColor = 0x8000; // Dark red
      borderColor = 0xF800; // Bright red
    } else if (toastType == TOAST_WARNING) {
      bgColor = 0x8280; // Dark orange
      borderColor = 0xFD20; // Bright orange
    } else {
      bgColor = 0x0010; // Dark blue
      borderColor = 0x001F; // Bright blue
    }
    
    canvas.fillRoundRect(x, y, w, h, 6, bgColor);
    canvas.drawRoundRect(x, y, w, h, 6, borderColor);
    canvas.setTextSize(TEXT_SIZE); canvas.setTextColor(WHITE, bgColor);
    canvas.drawCentreString(toastMessage, 120, y + 9, 1);
  }
}

// --- PROGRESS TRACKING ---
void showProgress(String label, int current, int total) {
  progressLabel = label;
  progressCurrent = current;
  progressTotal = total;
  progressVisible = true;
  updateActivity();
}

void hideProgress() {
  progressVisible = false;
}

void drawProgress() {
  if (!progressVisible) return;
  
  int barW = 200;
  int barH = 16;
  int x = (240 - barW) / 2;
  int y = 55;
  
  // Background bar
  canvas.fillRoundRect(x, y, barW, barH, 4, currentDark);
  // subtle inner background for depth
  canvas.fillRoundRect(x+1, y+1, barW-2, barH-2, 3, BLACK);
  
  // Progress fill
  int fillW = (progressCurrent * (barW - 4)) / max(1, progressTotal);
  if (fillW > 0) {
    canvas.fillRoundRect(x + 2, y + 2, fillW, barH - 4, 3, currentTheme);
    // glossy highlight
    canvas.fillRect(x + 2, y + 2, fillW, (barH - 4)/3, currentText);
  }
  
  // Border
  canvas.drawRoundRect(x, y, barW, barH, 4, currentTheme);
  
  // Label
  canvas.setTextSize(TEXT_SIZE);
  canvas.setTextColor(currentTheme);
  canvas.drawCentreString(progressLabel, 120, y - 12, 1);
  
  // Percentage
  int pct = (progressCurrent * 100) / max(1, progressTotal);
  // Render percentage inside bar if space permits
  canvas.setTextColor(WHITE);
  canvas.drawCentreString(String(pct) + "%", 120, y + 3, 1);
}

// --- ACTIVITY & POWER MANAGEMENT ---
void updateActivity() {
  lastActivityTime = millis();
  if (screenDimmed) {
    int u = settings.brightness; if (u < 1) u = 1; if (u > 10) u = 10;
    M5.Axp.ScreenBreath(mapUserBrightness(u));
    screenDimmed = false;
  }
}

void checkPowerManagement() {
  if (!settings.autoDim) return;
  
  unsigned long idle = millis() - lastActivityTime;
  
  // Dim screen after timeout
  if (!screenDimmed && idle > settings.dimTimeout) {
    // Dim to a low but readable level relative to current brightness
    int u = settings.brightness; if (u < 1) u = 1; if (u > 10) u = 10;
    int target = mapUserBrightness(max(1, u - 3));
    M5.Axp.ScreenBreath(target);
    screenDimmed = true;
  }
}

// --- SETTINGS MANAGEMENT ---
void loadSettings() {
  if (!LittleFS.exists(SETTINGS_FILE)) return;
  
  File f = LittleFS.open(SETTINGS_FILE, "r");
  if (!f) return;
  
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() == 0 || line.startsWith("#")) continue;
    
    int p = line.indexOf('=');
    if (p <= 0) continue;
    
    String key = line.substring(0, p);
    String val = line.substring(p + 1);
    key.trim();
    val.trim();
    
    if (key == "BRIGHTNESS") settings.brightness = val.toInt();
    else if (key == "AUTO_DIM") settings.autoDim = (val == "1" || val == "true");
    else if (key == "DIM_TIMEOUT") settings.dimTimeout = val.toInt();
    else if (key == "AUTO_RECONNECT_BLE") settings.autoReconnectBLE = (val == "1" || val == "true");
    else if (key == "RAPID_FIRE_DELAY") settings.rapidFireDelay = val.toInt();
    else if (key == "LAST_KEYBOARD_MAC") settings.lastKeyboardMAC = val;
    else if (key == "LAST_MEDIA_MAC") settings.lastMediaMAC = val;
  }
  f.close();
  
  // Apply settings
  int u = settings.brightness; if (u < 1) u = 1; if (u > 10) u = 10; settings.brightness = u;
  M5.Axp.ScreenBreath(mapUserBrightness(u));
}

void saveSettings() {
  File f = LittleFS.open(SETTINGS_FILE, "w");
  if (!f) return;
  
  f.printf("BRIGHTNESS=%d\n", settings.brightness);
  f.printf("AUTO_DIM=%d\n", settings.autoDim ? 1 : 0);
  f.printf("DIM_TIMEOUT=%lu\n", settings.dimTimeout);
  f.printf("AUTO_RECONNECT_BLE=%d\n", settings.autoReconnectBLE ? 1 : 0);
  f.printf("RAPID_FIRE_DELAY=%d\n", settings.rapidFireDelay);
  if (settings.lastKeyboardMAC.length() > 0) f.printf("LAST_KEYBOARD_MAC=%s\n", settings.lastKeyboardMAC.c_str());
  if (settings.lastMediaMAC.length() > 0) f.printf("LAST_MEDIA_MAC=%s\n", settings.lastMediaMAC.c_str());
  
  f.close();
}

void attemptBLEReconnect() {
  if (!settings.autoReconnectBLE) return;
  
  static unsigned long lastReconnectAttempt = 0;
  if (millis() - lastReconnectAttempt < 5000) return; // Try every 5 seconds
  lastReconnectAttempt = millis();
  
  // Auto-reconnect logic would go here
  // This is a placeholder - full implementation would require storing paired device info
}

// --- THEME LOAD/SAVE ---
void loadTheme() {
  if (!LittleFS.begin(true)) return;
  if (LittleFS.exists(THEME_FILE)) {
    File f = LittleFS.open(THEME_FILE, "r");
    if (f) {
      String s = f.readString(); s.trim();
      unsigned long v = strtoul(s.c_str(), NULL, 16);
      if (v != 0) {
        currentTheme = (uint16_t)v;
        currentText = currentTheme;
        // derive dark by shifting down brightness a little
        uint8_t r = (currentTheme >> 11) & 0x1F;
        uint8_t g = (currentTheme >> 5) & 0x3F;
        uint8_t b = currentTheme & 0x1F;
        r = max(0, r - 3);
        g = max(0, g - 6);
        b = max(0, b - 3);
        currentDark = (r << 11) | (g << 5) | b;
      }
      f.close();
    }
  }
}

void saveTheme() {
  File f = LittleFS.open(THEME_FILE, "w");
  if (f) { char buf[8]; sprintf(buf, "%04x", currentTheme); f.print(String(buf)); f.close(); }
}

// (duplicate removed; see earlier definition of mapUserBrightness)

// Simple web UI authentication helpers
String readWebPassword() {
  if (!LittleFS.exists("/webpass.txt")) return String("bruce");
  File f = LittleFS.open("/webpass.txt", "r");
  if (!f) return String("bruce");
  String p = f.readStringUntil('\n'); p.trim(); f.close();
  if (p.length() == 0) return String("bruce");
  return p;
}

void setWebPassword(const String &pw) {
  File f = LittleFS.open("/webpass.txt", "w");
  if (f) { f.print(pw); f.close(); }
}

bool isAuthenticated() {
  // If no password file exists, allow access (open mode)
  if (!LittleFS.exists("/webpass.txt")) return true;
  if (!server.hasHeader("Cookie")) return false;
  String cookie = server.header("Cookie");
  if (cookie.indexOf("BRUCE_AUTH=1") >= 0) return true;
  return false;
}
