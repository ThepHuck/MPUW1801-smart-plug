#pragma once
#define PROGMEM
inline unsigned char pgm_read_byte(const char* p) { return static_cast<unsigned char>(*p); }
