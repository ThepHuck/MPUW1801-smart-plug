#pragma once
#include "storage.h"
class PowerManager {
    ConfigStore& store;
    void (*drive)(bool);
    plug::PowerSettings saved;
    plug::StartupTimer timer;
    bool healthy=false,persisted=false,desiredOn=false;
    void remember(bool on);
public:
    PowerManager(ConfigStore& storage,void (*output)(bool)):store(storage),drive(output) {}
    void begin(uint32_t bootTime);
    void command(bool on,bool blocked);
    void stop(); // Safety OFF without overwriting remembered user state.
    void tick(uint32_t now,bool blocked);
    bool cycle(uint32_t seconds,uint32_t now,bool blocked);
    bool saveDelay(uint32_t seconds);
    void applyConfiguredDelay() { saved.delaySeconds=store.config.startupDelaySeconds; }
    void cancelTimer() { timer.cancel(); }
    bool restartTimer(uint32_t seconds,uint32_t now,bool blocked) { if(blocked) return false; timer.cancel(); return cycle(seconds,now,false); }
    const plug::PowerSettings& settings() const { return saved; }
    bool active() const { return timer.active(); }
    uint32_t remaining(uint32_t now) const { return timer.remaining(now); }
    bool storageHealthy() const { return healthy; }
    bool statePersisted() const { return persisted; }
};
