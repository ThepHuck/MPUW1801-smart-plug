#pragma once
#include "storage.h"
#include "power.h"
#include <time.h>
class ScheduleManager {
    ConfigStore& store;
    PowerManager& power;
    plug::ScheduleSettings saved;
    int lastRunDays[MAX_REBOOT_SCHEDULES]={};
    time_t lastChecked=0;
    bool synced=false,healthy=false;
public:
    ScheduleManager(ConfigStore& storage,PowerManager& output):store(storage),power(output) {}
    void begin();
    void noteSync(bool fromNtp,time_t utc);
    void invalidateClock() { synced=false; lastChecked=0; }
    void tick(time_t utc,const tm& local,uint32_t now,bool blocked);
    int setTime(const char* host,unsigned hours,const char* zone);
    int put(unsigned id,const RebootSchedule& entry);
    int remove(unsigned id);
    int replace(const RebootSchedule* entries,unsigned count);
    bool clockSynced() const { return synced; }
    bool storageHealthy() const { return healthy; }
    const plug::ScheduleSettings& settings() const { return saved; }
};
// ESP8266 adapter; scheduler policy/storage tests do not require an NTP service.
void beginScheduleClock();
void syncScheduleClock();
void updateSchedules();
void formatScheduleClock(char (&out)[96]);
