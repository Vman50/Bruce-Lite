# Arduino IDE Setup Instructions

Due to Windows toolchain path issues with PlatformIO, you can use Arduino IDE instead:

## 1. Install Arduino IDE 2.x
Download from: https://www.arduino.cc/en/software

## 2. Add ESP32 Board Support
1. Open Arduino IDE
2. Go to File → Preferences
3. In "Additional Board Manager URLs", add:
   ```
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```
4. Go to Tools → Board → Boards Manager
5. Search for "esp32" and install "esp32 by Espressif Systems"

## 3. Install Required Libraries
Go to Tools → Manage Libraries and install:
- **M5StickCPlus** by M5Stack
- **IRremoteESP8266** by crankyoldgit  
- **ESP32 BLE Keyboard** by T-vK

## 4. Configure Board Settings
1. Select Tools → Board → ESP32 Arduino → M5Stick-C
2. Upload Speed: 1500000
3. Select your COM port under Tools → Port

## 5. Handle IR Files
The `platformio.ini` excludes `src/ir/*` files. You may need to:
- Delete or move the `src/ir/` folder temporarily, OR
- Comment out those files in Arduino IDE if they cause conflicts

## 6. Compile and Upload
Click the Upload button (→) to compile and upload to your M5Stick-C

---

**Alternative**: Try using WSL (Windows Subsystem for Linux) with PlatformIO, which doesn't have these Windows path issues.
