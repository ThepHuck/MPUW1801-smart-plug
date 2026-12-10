#include "power.h"
#include "diagnostics.h"
void PowerManager::begin(uint32_t bootTime) {
    stop(); saved=plug::PowerSettings();
    const int state=store.loadPowerSettings(saved);
    saved.delaySeconds=store.config.startupDelaySeconds;
    desiredOn=state==1 && saved.lastOn;
    healthy=state>=0; persisted=state==1;
    timer.begin(saved,state==1 && store.loaded && store.identityValid,bootTime);
    if(!healthy) diagnostic("[power] Power settings unavailable or damaged; startup restoration disabled.");
    else if(timer.active()) diagnostic("[power] Last saved state was ON; startup delay armed.");
    else diagnostic("[power] No saved ON state; outlet remains OFF.");
}
void PowerManager::command(bool on,bool blocked) {
    if(blocked) { stop(); return; }
    timer.cancel();
    remember(on); drive(on);
}
void PowerManager::remember(bool on) {
    desiredOn=on;
    if(saved.lastOn!=on || !healthy || !persisted) {
        auto candidate=saved; candidate.lastOn=on;
        persisted=store.savePowerSettings(candidate);
        healthy=persisted;
        if(persisted) saved=candidate;
        else diagnostic("[power] User power state could not be saved; output follows the manual command, restoration uses the last successful save.");
    }
}
bool PowerManager::cycle(uint32_t seconds,uint32_t now,bool blocked) {
    if(blocked || timer.active() || seconds<1 || seconds>plug::MAX_POWER_DELAY_SECONDS) return false;
    drive(false); remember(true);
    auto cycle=saved; cycle.delaySeconds=seconds; cycle.lastOn=true;
    timer.begin(cycle,true,now); return true;
}
void PowerManager::stop() { timer.cancel(); drive(false); }
void PowerManager::tick(uint32_t now,bool blocked) {
    if(blocked) { stop(); return; }
    if(timer.tick(now)) { drive(true); diagnostic("[power] Power-on countdown completed; outlet commanded ON."); }
}
bool PowerManager::saveDelay(uint32_t seconds) {
    auto candidate=saved; candidate.delaySeconds=seconds; candidate.lastOn=desiredOn;
    if(!plug::validPowerSettings(candidate)) return false;
    if(store.resetPending()) {
        if(!store.savePowerSettings(candidate)) { healthy=false; return false; }
        store.config.startupDelaySeconds=seconds;
    } else {
        if(!persisted || saved.lastOn!=desiredOn) {
            auto state=saved; state.lastOn=desiredOn;
            if(!store.savePowerSettings(state)) { healthy=false; return false; }
            saved.lastOn=desiredOn; persisted=true;
        }
        auto config=store.config; config.startupDelaySeconds=seconds;
        if(!store.save(config)) { healthy=false; return false; }
    }
    saved=candidate; healthy=persisted=true;
    return true; // Existing countdown keeps its original duration.
}
