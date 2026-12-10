#pragma once
// Host adapter for the production portal handlers. No sockets, serial ports or real flash.
#include "core.h"
#include "power_policy.h"
#include "schedule_policy.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <Arduino.h>
constexpr int WL_CONNECTED=3;
struct FakeWiFi { struct Address { String toString() const { return "192.168.1.50"; } }; int softAPIP() const { return 1; } Address localIP() const { return {}; } int status() const { return WL_CONNECTED; } };
extern FakeWiFi WiFi;
struct ConfigStore {
    enum class Rotation { Saved,Unchanged,Unauthorized,Invalid,Mismatch,Unavailable,Failed };
    plug::Config config;
    char recoveryKey[64]="OldRecoveryPass16";
    bool mounted=true,identityValid=true;
    Rotation rotationResult=Rotation::Failed;
    int rotations=0;
    std::string lastCurrent,lastNext,lastConfirmation;
    bool pristine() const { return false; }
    bool resetPending() const { return false; }
    bool save(const plug::Config& candidate) { config=candidate; return true; }
    int authState=0; uint8_t salt[16]={},hash[32]={}; bool authWriteFails=false;
    int loadWebAuth(uint8_t* s,uint8_t* h) { memcpy(s,salt,16); memcpy(h,hash,32); return authState; }
    bool saveWebAuth(const uint8_t* s,const uint8_t* h,bool replaceExisting=false) { if(authWriteFails || authState!=(replaceExisting?1:0)) return false; memcpy(salt,s,16); memcpy(hash,h,32); authState=1; return true; }
    Rotation rotateRecoveryKey(const char* current,const char* next,const char* confirmation) {
        ++rotations;
        lastCurrent=current; lastNext=next; lastConfirmation=confirmation;
        if(rotationResult==Rotation::Saved) strcpy(recoveryKey,next);
        return rotationResult;
    }
};
struct NetworkManager {
    bool apActive=true,isBusy=false,restartScheduled=false,queued=false;
    uint32_t apGeneration=1;
    const char* result="idle";
    plug::Config candidate;
    bool busy() const { return isBusy; }
    bool startAP(plug::APReason) { apActive=true; return true; }
    bool stopAP() { apActive=false; return true; }
    bool queue(const plug::Config& next) { candidate=next; queued=true; return true; }
    void scheduleRecoveryRestart() { restartScheduled=true; isBusy=true; }
};
struct FakeEvents { String json() const { return "[]"; } };
struct FakePowerManager {
    plug::PowerSettings saved;
    bool running=false,saveFails=false;
    uint32_t left=0;
    const plug::PowerSettings& settings() const { return saved; }
    bool active() const { return running; }
    uint32_t remaining(uint32_t) const { return left; }
    void tick(uint32_t,bool) {}
    bool saveDelay(uint32_t seconds) { if(saveFails) return false; saved.delaySeconds=seconds; return true; }
};
extern FakePowerManager power;
struct FakeScheduler {
    plug::ScheduleSettings saved;
    bool saveFails=false;
    const plug::ScheduleSettings& settings() const { return saved; }
    bool storageHealthy() const { return true; }
    int setTime(const char* host,unsigned hours,const char* zone) {
        if(saveFails) return 503;
        strcpy(saved.ntpServer,host); strcpy(saved.timeZone,zone); saved.syncHours=uint8_t(hours); return 200;
    }
    int put(unsigned id,const RebootSchedule& entry) {
        if(saveFails) return 503;
        for(unsigned i=0;i<saved.count;++i) if(i!=id && rebootSchedulesOverlap(saved.entries[i],entry)) return 409;
        saved.entries[id]=entry; if(id==saved.count) ++saved.count; return 200;
    }
    int remove(unsigned id) {
        if(id>=saved.count) return 404;
        if(saveFails) return 503;
        for(unsigned i=id+1;i<saved.count;++i) saved.entries[i-1]=saved.entries[i];
        --saved.count; return 200;
    }
};
extern FakeScheduler scheduler;
inline void yield() {}
#include "../support/web_server_fake.h"
extern ConfigStore store;
extern NetworkManager network;
extern HTTPServer server;
extern FakeEvents events;
extern bool powerState,otaBusy,rebootPending;
void setPower(bool state);
String statusJSON();
void queueReboot();
bool initializeStorage(bool,const char*);
void setupPortal();
void registerApiKeyRoutes();
void registerApi();
bool authorizeScheduleRoute(bool mutation);
String scheduleCsrfInput();
String scheduleEscape(const char* value);
void registerScheduleRoutes();
void syncScheduleClock();
void formatScheduleClock(char (&out)[96]);
