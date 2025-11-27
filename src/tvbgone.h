// FAST TV-B-GONE module header
#ifndef TVBGONE_H
#define TVBGONE_H

// Send the fast TV-B-GONE sequence (blocking). Call from main when "UNIVERSAL" file selected.
void tvbgone_send_fast();

// Optionally set how many repeats the sequence does
void tvbgone_send_fast_repeats(int repeats);

// Set the inter-code gap in milliseconds (lower = faster)
void tvbgone_set_gap_ms(int ms);

// Getters for current configuration
int tvbgone_get_gap_ms();
int tvbgone_get_repeats();

// Fire a universal file stored on LittleFS. The file may contain lines in the
// format `name:PROTO,HEXCODE,BITS` or plain hex codes; this function will
// parse and send entries quickly.
void fireUniversalFile(const String &filename);

#endif // TVBGONE_H
