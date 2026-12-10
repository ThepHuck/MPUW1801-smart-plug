#include "schedules.h"
#include <LittleFS.h>
#include <cassert>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <string>
uint32_t testMillis=0;
FakeDisk disk;
FakeLittleFS LittleFS;
FakeESP ESP;
bool otaBusy=false,rebootPending=false,output=false;
void emitDiagnostic(const char*) {}
void drive(bool on) { output=on; }
ConfigStore store;
PowerManager power(store,drive);
ScheduleManager scheduler(store,power);
std::function<void(bool)> syncCallback;
std::string configuredHost,configuredRule;
void settimeofday_cb(std::function<void(bool)> callback) { syncCallback=callback; }
void configTime(const char* rule,const char* server) { configuredHost=server; configuredRule=rule; setenv("TZ",rule,1); tzset(); }
uint32_t sntp_update_delay_MS_rfc_not_less_than_15000();
int main() {
    store.begin(); assert(store.initialize("FixtureRecoveryKey16",true)); power.begin(0); scheduler.begin();
    char clock[96]; beginScheduleClock(); assert(!scheduler.clockSynced()); assert(syncCallback);
    assert(configuredHost=="pool.ntp.org"); assert(!configuredRule.empty());
    assert(sntp_update_delay_MS_rfc_not_less_than_15000()==3600000);
    formatScheduleClock(clock); assert(strstr(clock,"Waiting for NTP"));
    syncCallback(false); assert(!scheduler.clockSynced());
    syncCallback(true); assert(scheduler.clockSynced());
    formatScheduleClock(clock); assert(strstr(clock,"UTC")); assert(!strstr(clock,"Waiting"));
    assert(scheduler.setTime("private-ntp.example",6,"America/Chicago")==200);
    syncScheduleClock(); assert(configuredHost=="private-ntp.example"); assert(configuredRule.find("CST")!=std::string::npos);
    assert(sntp_update_delay_MS_rfc_not_less_than_15000()==21600000);
    // Hook trust is boot-local; merely retaining a valid libc time cannot enable schedules.
    beginScheduleClock(); assert(!scheduler.clockSynced()); updateSchedules(); assert(!output);
    formatScheduleClock(clock); assert(strstr(clock,"Waiting for NTP"));
    syncCallback(true); assert(scheduler.clockSynced());
    otaBusy=true; updateSchedules(); assert(!output); otaBusy=false;
    std::cout<<"Production NTP adapter checks passed: boot trust, callback source, configured host/TZ, sync interval and clock text\n";
}
