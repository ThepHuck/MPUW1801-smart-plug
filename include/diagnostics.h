#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Accept fixed internal messages only, never user input, keys, or authentication hashes.
#ifdef ARDUINO
#include <Arduino.h>
void emitDiagnostic(const __FlashStringHelper* message);
#define diagnostic(message) emitDiagnostic(F(message))
#else
void emitDiagnostic(const char* message);
#define diagnostic(message) emitDiagnostic(message)
#endif

namespace plug {
inline void formatRSSI(bool connected, int32_t rssi, char (&out)[16]) {
    if (connected) snprintf(out,sizeof(out),"%ld",static_cast<long>(rssi));
    else strcpy(out,"null");
}
}
