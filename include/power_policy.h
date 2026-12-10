#pragma once
#include "core.h"
namespace plug {
constexpr uint32_t MAX_POWER_DELAY_SECONDS=4294967;
struct PowerSettings {
    uint32_t delaySeconds=60;
    bool lastOn=false;
};
inline bool validPowerSettings(const PowerSettings& settings) {
    return settings.delaySeconds>=1 && settings.delaySeconds<=MAX_POWER_DELAY_SECONDS;
}
inline bool parsePowerDelay(const char* text,size_t length,uint32_t& result) {
    if(!length || length>7) return false;
    uint32_t value=0;
    for(size_t i=0;i<length;++i) {
        if(text[i]<'0' || text[i]>'9') return false;
        value=value*10+uint32_t(text[i]-'0');
        if(value>MAX_POWER_DELAY_SECONDS) return false;
    }
    if(!value) return false;
    result=value; return true;
}
class StartupTimer {
    bool running=false;
    uint32_t started=0,duration=0,spent=0;
public:
    void begin(const PowerSettings& settings,bool restore,uint32_t bootTime) {
        started=bootTime; duration=settings.delaySeconds*1000U; spent=0;
        running=restore && settings.lastOn && validPowerSettings(settings);
    }
    void cancel() { running=false; }
    bool active() const { return running; }
    uint32_t remaining(uint32_t now) const {
        if(!running || elapsed(now,started)>=duration-spent) return 0;
        const uint32_t ms=duration-spent-elapsed(now,started);
        return ms/1000+(ms%1000!=0);
    }
    bool tick(uint32_t now) {
        if(!running) return false;
        const uint32_t step=elapsed(now,started);
        if(step>=duration-spent) { running=false; return true; }
        // Accumulate per-loop deltas so the longest supported delay cannot miss
        // its narrow expiry window when a handler runs across millis() wrap.
        spent+=step; started=now; return false;
    }
};
}
