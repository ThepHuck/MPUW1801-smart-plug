#pragma once
#include <Arduino.h>

// Fixed messages only. Never accept user input or secret-bearing strings.
enum class Event : uint8_t { Boot, StorageReady, StorageFault, APStarted, APStopped, Connected,
    Disconnected, ConfigSaved, ConfigFailed, ResetArmed, ResetDone, ResetFailed, OTAStart, OTAEnd, OTAError, RebootQueued };
class EventLog {
    struct Entry { uint32_t at; Event code; };
    Entry entries[24] = {};
    uint8_t next = 0, count = 0;
public:
    void add(Event code) {
        entries[next] = {millis()/1000, code}; next = (next+1)%24; if (count < 24) ++count;
    }
    String json() const {
        static const char* const names[] = {"boot","storage_ready","storage_fault","ap_started","ap_stopped",
            "connected","disconnected","config_saved","config_failed","reset_armed","reset_done","reset_failed",
            "ota_start","ota_end","ota_error","reboot_queued"};
        String out; out.reserve(1200); out = '[';
        for (uint8_t i = 0; i < count; ++i) {
            const Entry& e = entries[(next+24-count+i)%24];
            if (i) out += ',';
            out += F("{\"uptime\":"); out += e.at; out += F(",\"event\":\""); out += names[uint8_t(e.code)]; out += F("\"}");
        }
        out += ']'; return out;
    }
};
