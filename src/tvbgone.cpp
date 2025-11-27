#include <Arduino.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include "tvbgone.h"
#include <LittleFS.h>

// helper to map proto string to decode_type_t
static decode_type_t parseProto(const String &p) {
  String proto = p; proto.toUpperCase();
  if (proto == "NEC") return NEC;
  if (proto == "SAMSUNG") return SAMSUNG;
  if (proto == "LG") return LG;
  if (proto == "SONY") return SONY;
  if (proto == "PANASONIC") return PANASONIC;
  if (proto == "JVC") return JVC;
  if (proto == "RC5") return RC5;
  if (proto == "RC6") return RC6;
  if (proto == "SHARP") return SHARP;
  return UNKNOWN;
}

// Use the global IR sender from main.cpp
extern IRsend irsend;

// Parse and send a universal file from LittleFS. Supports existing file formats
// used elsewhere in the project (name:proto,code,bits) or simple hex lists.
void fireUniversalFile(const String &filename) {
  String path = filename;
  if (!path.startsWith("/")) path = "/" + path;
  if (!LittleFS.exists(path)) return;
  File f = LittleFS.open(path, "r");
  if (!f) return;
  // send all lines quickly
  while (f.available()) {
    String line = f.readStringUntil('\n'); line.trim();
    if (line.length() == 0) continue;
    // If formatted like name:PROTO,HEX,BITS
    int p1 = line.indexOf(':');
    String protoName = "NEC";
    String codeStr = "";
    int bits = 32;
    if (p1 >= 0) {
      String after = line.substring(p1+1);
      int c1 = after.indexOf(',');
      int c2 = after.lastIndexOf(',');
      if (c1 > 0 && c2 > c1) {
        protoName = after.substring(0, c1);
        codeStr = after.substring(c1+1, c2);
        bits = after.substring(c2+1).toInt();
      } else {
        // fallback: treat after as hex
        codeStr = after;
      }
    } else {
      // plain hex line
      codeStr = line;
    }
    codeStr.replace("0x", ""); codeStr.replace("#", ""); codeStr.trim();
    // parse hex value
    uint64_t code = 0;
    for (unsigned int i = 0; i < codeStr.length(); i++) {
      char c = codeStr.charAt(i);
      int v = -1;
      if (c >= '0' && c <= '9') v = c - '0';
      else if (c >= 'A' && c <= 'F') v = 10 + (c - 'A');
      else if (c >= 'a' && c <= 'f') v = 10 + (c - 'a');
      if (v >= 0) code = (code << 4) | (uint64_t)v;
    }
    decode_type_t t = parseProto(protoName);
    if (t == UNKNOWN) t = NEC;
    // send quickly
    irsend.send(t, code, bits);
    delay(8); // tiny gap to keep pulses valid but very fast
  }
  f.close();
}

// Use the global IR sender from main.cpp
extern IRsend irsend;

// Minimal curated power codes across common protocols. This list is intentionally
// small but diverse; you can extend it by adding more entries if desired.
struct IrEntry { decode_type_t type; uint64_t code; int bits; };

static IrEntry tv_codes[] = {
  // NEC (Samsung, Panasonic, common power codes)
  { NEC, 0x20DF10EFULL, 32 }, // Samsung power
  { NEC, 0xE0E040BFULL, 32 }, // example Panasonic/NEC
  { NEC, 0xA90, 32 },         // placeholder NEC variant
  // SONY power codes (12 bits typical)
  { SONY, 0xA90, 12 },
  { SONY, 0x1FE, 12 },
  // RC5/RC6 examples
  { RC5, 0x120F, 13 },
  { RC6, 0x400F, 20 },
  // JVC example
  { JVC, 0xA90, 16 },
  // Sharp (device:command encoded as 16-bit)
  { SHARP, 0x0102, 16 },
  // Vendor-specific entries
  { SAMSUNG, 0xE0E040BFULL, 32 },
  { LG, 0x20DF40BFULL, 32 },
  { PANASONIC, 0x4004B, 48 },
};

static int tv_code_count = sizeof(tv_codes) / sizeof(tv_codes[0]);
static int repeat_count = 2;
// inter-code gap in milliseconds (lower = faster)
static int gap_ms = 10;

int tvbgone_get_gap_ms() { return gap_ms; }
int tvbgone_get_repeats() { return repeat_count; }

void tvbgone_send_fast_repeats(int repeats) {
  repeat_count = repeats;
}

void tvbgone_set_gap_ms(int ms) {
  if (ms < 0) ms = 0;
  gap_ms = ms;
}

void tvbgone_send_fast() {
  // aggressive fast sending: iterate through list and send each code with minimal delay.
  // Some protocols require small pauses — leave a tiny gap (10 ms) to avoid collisions.
  for (int r = 0; r < repeat_count; r++) {
    for (int i = 0; i < tv_code_count; i++) {
      IrEntry &e = tv_codes[i];
      // send using the generic send(type, code, bits)
      if (e.type != UNKNOWN) {
        irsend.send(e.type, e.code, e.bits);
      }
      // minimal pause — configurable for speed vs reliability
      delay(gap_ms);
    }
  }
}
