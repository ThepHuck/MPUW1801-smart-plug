#include "app.h"
#include <coredecls.h>
#include <time.h>
// ESP8266 lwIP weak hook: interval after each successful NTP synchronization.
uint32_t sntp_update_delay_MS_rfc_not_less_than_15000() {
    return static_cast<uint32_t>(scheduler.settings().syncHours)*3600000U;
}
void syncScheduleClock() {
    char rule[64];
    if(findTimeZone(scheduler.settings().timeZone,rule)) configTime(rule,scheduler.settings().ntpServer);
}
void beginScheduleClock() {
    scheduler.invalidateClock(); // A retained system timestamp is not proof of a new NTP sync.
    settimeofday_cb([](bool fromNtp) { scheduler.noteSync(fromNtp,time(nullptr)); });
    syncScheduleClock();
}
void updateSchedules() {
    const time_t utc=time(nullptr); tm local={};
    if(!scheduler.clockSynced() || !localtime_r(&utc,&local)) return;
    scheduler.tick(utc,local,millis(),otaBusy || rebootPending);
}
void formatScheduleClock(char (&out)[96]) {
    if(!scheduler.clockSynced()) { strcpy(out,"Waiting for NTP sync. Schedules are paused until the time is set."); return; }
    const time_t utc=time(nullptr); tm local={};
    if(!localtime_r(&utc,&local) || !strftime(out,sizeof(out),"%Y-%m-%d %H:%M:%S %Z (UTC%z)",&local)) strcpy(out,"Clock unavailable.");
}
