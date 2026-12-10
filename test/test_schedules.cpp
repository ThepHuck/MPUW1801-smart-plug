#include "schedules.h"
#include <LittleFS.h>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <vector>

uint32_t testMillis=0;
FakeDisk disk;
FakeLittleFS LittleFS;
FakeESP ESP;
bool output=false;
std::vector<bool> transitions;
void emitDiagnostic(const char*) {}
void drive(bool on) { output=on; transitions.push_back(on); }
unsigned checks=0;
#define CHECK(...) do { ++checks; if(!(__VA_ARGS__)) { std::cerr<<"Schedule check failed at "<<__LINE__<<": "<<#__VA_ARGS__<<'\n'; std::abort(); } } while(0)
constexpr const char* key="FixtureRecoveryKey16";
constexpr time_t VALID_TIME=1780000000;
tm monday() { tm t={}; t.tm_year=126; t.tm_yday=150; t.tm_wday=1; t.tm_hour=6; return t; }
struct Rig {
    ConfigStore store;
    PowerManager power;
    ScheduleManager scheduler;
    Rig():power(store,drive),scheduler(store,power) {
        disk=FakeDisk(); store.begin(); CHECK(store.initialize(key,true));
        power.begin(0); scheduler.begin(); transitions.clear();
    }
};
void validation() {
    char name[49],rule[64]; size_t position=0,count=0;
    while(nextTimeZone(position,name,rule)) { CHECK(name[0]); CHECK(rule[0]); CHECK(strlen(name)<=48); CHECK(strlen(rule)<=63); ++count; }
    CHECK(count==461); CHECK(findTimeZone("Etc/UTC",rule)); CHECK(findTimeZone("America/Chicago",rule)); CHECK(!findTimeZone("Unknown/Zone",rule));
    for(unsigned hour=0;hour<24;++hour) for(unsigned minute=0;minute<60;minute+=5) for(auto delay:REBOOT_DELAYS)
        CHECK(validRebootSchedule({uint8_t(hour),uint8_t(minute),delay,0}));
    for(unsigned days=0;days<=127;++days) {
        RebootSchedule e={6,0,5,uint8_t(days)}; CHECK(validRebootSchedule(e));
        for(int day=0;day<7;++day) CHECK(scheduleRunsOnWeekday(e,day)==bool((days?days:127)&(1U<<day)));
    }
    CHECK(!validRebootSchedule({24,0,5,0})); CHECK(!validRebootSchedule({0,1,5,0})); CHECK(!validRebootSchedule({0,60,5,0}));
    CHECK(!validRebootSchedule({0,0,20,0})); CHECK(!validRebootSchedule({0,0,5,128}));
    for(const char* host:{"pool.ntp.org","192.168.1.1","ntp","a-b.example","UPPER.example"}) CHECK(plug::validNtpServer(host));
    for(const char* host:{"","a..b","-a","a-",".a","a.","https://pool.ntp.org","pool ntp","under_score"}) CHECK(!plug::validNtpServer(host));
    CHECK(!plug::validNtpServer(std::string(64,'a').c_str()));
    plug::ScheduleSettings settings; CHECK(plug::validSchedules(settings));
    settings.syncHours=0; CHECK(!plug::validSchedules(settings)); settings.syncHours=7; CHECK(!plug::validSchedules(settings)); settings.syncHours=6;
    settings.count=33; CHECK(!plug::validSchedules(settings)); settings.count=2;
    settings.entries[0]={6,0,5,2}; settings.entries[1]={6,0,10,4}; CHECK(plug::validSchedules(settings));
    settings.entries[1].weekdays=0; CHECK(!plug::validSchedules(settings)); settings.entries[1].weekdays=4;
    uint8_t bytes[plug::SCHEDULE_RECORD_SIZE]; CHECK(plug::encodeSchedules(settings,bytes));
    plug::ScheduleSettings decoded; CHECK(plug::decodeSchedules(bytes,sizeof(bytes),decoded)); CHECK(decoded.count==2); CHECK(decoded.entries[1].weekdays==4);
    for(unsigned i=0;i<sizeof(bytes);++i) { bytes[i]^=1; CHECK(!plug::decodeSchedules(bytes,sizeof(bytes),decoded)); bytes[i]^=1; }
    CHECK(!plug::decodeSchedules(bytes,sizeof(bytes)-1,decoded));
    unsigned parsed; CHECK(plug::parseScheduleNumber("0",1,23,parsed)); CHECK(parsed==0);
    for(const char* text:{"","-1","1.5","24","999999999999999","1x"," 1"}) CHECK(!plug::parseScheduleNumber(text,strlen(text),23,parsed));
}
void firingAndEditing() {
    Rig r; CHECK(!r.scheduler.clockSynced()); CHECK(r.scheduler.settings().count==0);
    CHECK(r.scheduler.put(0,{6,0,5,2})==201); tm local=monday();
    r.scheduler.tick(VALID_TIME,local,100,false); CHECK(!r.power.active());
    r.scheduler.noteSync(false,VALID_TIME); CHECK(!r.scheduler.clockSynced()); r.scheduler.noteSync(true,100); CHECK(!r.scheduler.clockSynced());
    r.scheduler.noteSync(true,VALID_TIME); CHECK(r.scheduler.clockSynced());
    const int before=disk.operations; r.scheduler.tick(VALID_TIME,local,100,false); CHECK(r.power.active()); CHECK(!output);
    CHECK(r.power.remaining(100)==5); CHECK(r.power.settings().lastOn); CHECK(disk.operations>before);
    for(bool transition:transitions) CHECK(!transition); // No transient ON at cycle start.
    const int afterStart=disk.operations;
    r.power.tick(5099,false); CHECK(!output); r.power.tick(5100,false); CHECK(output); CHECK(!r.power.active()); CHECK(disk.operations==afterStart);
    r.scheduler.tick(VALID_TIME+1,local,5200,false); CHECK(!r.power.active()); CHECK(disk.operations==afterStart);
    // Changing the time/days/delay retains today's execution guard.
    CHECK(r.scheduler.put(0,{7,0,10,0})==200); local.tm_hour=7;
    r.scheduler.tick(VALID_TIME+3600,local,6000,false); CHECK(!r.power.active());
    RebootSchedule replacement[1]={{7,0,15,0}}; CHECK(r.scheduler.replace(replacement,1)==200);
    r.scheduler.tick(VALID_TIME+3601,local,6001,false); CHECK(!r.power.active());
    local.tm_yday--; r.scheduler.tick(VALID_TIME-86400,local,6100,false); CHECK(!r.power.active());
    local.tm_yday+=2; local.tm_wday=2; r.scheduler.tick(VALID_TIME+86400,local,7000,false); CHECK(r.power.active()); CHECK(r.power.remaining(7000)==15);
    r.power.command(false,false); CHECK(!r.power.active()); CHECK(!output); CHECK(!r.power.settings().lastOn);
    r.scheduler.tick(VALID_TIME+86401,local,7100,false); CHECK(!r.power.active());
    // Reboot invalidates trust even if the host/system timestamp is already valid.
    r.scheduler.begin(); CHECK(!r.scheduler.clockSynced()); r.scheduler.tick(VALID_TIME+86402,local,7200,false); CHECK(!r.power.active());
    r.scheduler.noteSync(true,VALID_TIME); r.scheduler.tick(VALID_TIME+86403,local,7300,false); CHECK(r.power.active());
    CHECK(r.power.settings().delaySeconds==60); // Per-schedule delay never changes startup preference.
}
void skipsAndCrud() {
    Rig r; tm local=monday(); CHECK(r.scheduler.put(0,{6,0,5,0})==201); r.scheduler.noteSync(true,VALID_TIME);
    r.scheduler.tick(VALID_TIME,local,100,true); CHECK(!r.power.active()); // OTA/reboot consumes this occurrence.
    r.scheduler.tick(VALID_TIME+1,local,200,false); CHECK(!r.power.active());
    local.tm_yday++; local.tm_wday=2; r.power.command(true,false); r.power.begin(1000); CHECK(r.power.active());
    r.scheduler.tick(VALID_TIME+86400,local,2000,false); CHECK(r.power.remaining(2000)==59); // Existing countdown wins.
    r.power.command(false,false); r.scheduler.tick(VALID_TIME+86401,local,2100,false); CHECK(!r.power.active());
    local.tm_yday++; local.tm_min=5; r.scheduler.tick(VALID_TIME+172800,local,3000,false); CHECK(!r.power.active()); // No catch-up.
    local.tm_yday++; local.tm_min=0; r.scheduler.tick(VALID_TIME+259200,local,4000,false); CHECK(r.power.active());
    r.power.stop(); r.scheduler.invalidateClock(); CHECK(!r.scheduler.clockSynced());
    CHECK(r.scheduler.put(1,{6,0,5,1})==409); CHECK(r.scheduler.put(3,{7,0,5,0})==404);
    CHECK(r.scheduler.put(1,{7,5,15,0})==201);
    disk.failWrites=true; CHECK(r.scheduler.remove(0)==503); CHECK(r.scheduler.settings().count==2);
    CHECK(r.scheduler.put(1,{8,0,10,0})==503); CHECK(r.scheduler.settings().entries[1].hour==7);
    CHECK(r.scheduler.setTime("time.example",3,"America/Chicago")==503); CHECK(!strcmp(r.scheduler.settings().timeZone,"Etc/UTC"));
    disk.failWrites=false; CHECK(r.scheduler.setTime("time.example",3,"America/Chicago")==200); CHECK(r.scheduler.settings().syncHours==3);
    CHECK(r.scheduler.setTime("bad/host",2,"Etc/UTC")==400); CHECK(r.scheduler.setTime("time.example",0,"Etc/UTC")==400);
    CHECK(r.scheduler.setTime("time.example",1,"Invalid/Zone")==400);
    CHECK(r.scheduler.remove(0)==200); CHECK(r.scheduler.settings().count==1); CHECK(r.scheduler.settings().entries[0].hour==7); CHECK(r.scheduler.remove(1)==404);
    r.scheduler.begin(); CHECK(r.scheduler.settings().count==1); CHECK(!strcmp(r.scheduler.settings().ntpServer,"time.example")); CHECK(!r.scheduler.clockSynced());
    // Deletion shifts the per-day guard with its surviving entry.
    CHECK(r.scheduler.put(1,{8,0,5,0})==201); r.scheduler.noteSync(true,VALID_TIME); local=monday(); local.tm_hour=8;
    r.scheduler.tick(VALID_TIME,local,10000,false); CHECK(r.power.active()); r.power.stop();
    CHECK(r.scheduler.remove(0)==200); r.scheduler.tick(VALID_TIME+1,local,11000,false); CHECK(!r.power.active());
    CHECK(r.scheduler.remove(0)==200);
    for(unsigned i=0;i<32;++i) CHECK(r.scheduler.put(i,{uint8_t(i/12),uint8_t((i%12)*5),5,0})==201);
    CHECK(r.scheduler.put(32,{9,0,5,0})==404); CHECK(r.scheduler.settings().count==32);
    r.scheduler.begin(); CHECK(r.scheduler.settings().count==32);
}
void recovery() {
    Rig r; CHECK(r.scheduler.put(0,{6,0,5,0})==201);
    const auto record=disk.files["/schedules.dat"]; CHECK(record.size()==plug::SCHEDULE_RECORD_SIZE);
    disk.files["/schedules.dat"][20]^=1; r.scheduler.begin(); CHECK(!r.scheduler.storageHealthy()); CHECK(!r.scheduler.settings().count);
    r.scheduler.noteSync(true,VALID_TIME); r.scheduler.tick(VALID_TIME,monday(),100,false); CHECK(!r.power.active());
    CHECK(r.scheduler.setTime("pool.ntp.org",1,"Etc/UTC")==200); CHECK(r.scheduler.storageHealthy());
    disk.files["/schedules.dat"]=record; CHECK(r.store.reset()); disk.files["/schedules.dat"]=record;
    r.scheduler.begin(); CHECK(!r.scheduler.settings().count); CHECK(!r.scheduler.clockSynced());
    CHECK(r.scheduler.put(0,{6,0,5,0})==503); // Complete Wi-Fi reset setup before schedule edits.
    plug::Config c; strcpy(c.ssid,"public-fixture"); CHECK(r.store.save(c));
    r.scheduler.begin(); CHECK(!r.scheduler.settings().count); CHECK(r.scheduler.put(0,{6,0,5,0})==201);
    const auto snapshot=disk;
    for(int cut=0;cut<10;++cut) {
        disk=snapshot; disk.operations=0; disk.cut=cut;
        auto changed=r.scheduler.settings(); changed.entries[0].hour=7;
        try { r.store.saveSchedules(changed); } catch(const PowerLoss&) {}
        disk.cut=-1; ConfigStore reboot; CHECK(reboot.begin()); plug::ScheduleSettings saved; CHECK(reboot.loadSchedules(saved)==1);
        CHECK(saved.count==1); CHECK(saved.entries[0].hour==6 || saved.entries[0].hour==7);
    }
    ConfigStore unavailable; unavailable.mounted=false; plug::ScheduleSettings s; CHECK(unavailable.loadSchedules(s)==-1); CHECK(!unavailable.saveSchedules(s));
}
time_t utc(int month,int day,int hour,int minute) { tm t={}; t.tm_year=126; t.tm_mon=month-1; t.tm_mday=day; t.tm_hour=hour; t.tm_min=minute; return timegm(&t); }
void dstRules() {
    char rule[64]; CHECK(findTimeZone("America/Chicago",rule)); setenv("TZ",rule,1); tzset();
    tm first={},second={},spring={}; const time_t a=utc(11,1,6,30),b=utc(11,1,7,30),c=utc(3,8,8,0);
    CHECK(localtime_r(&a,&first)); CHECK(localtime_r(&b,&second)); CHECK(localtime_r(&c,&spring));
    CHECK(first.tm_hour==1 && second.tm_hour==1); CHECK(first.tm_isdst==1 && second.tm_isdst==0); CHECK(spring.tm_hour==3);
    int last=0; RebootSchedule entry={1,30,5,1};
    CHECK(rebootScheduleDue(entry,first.tm_hour,first.tm_min,first.tm_wday,first.tm_year*366+first.tm_yday+1,last));
    CHECK(!rebootScheduleDue(entry,second.tm_hour,second.tm_min,second.tm_wday,second.tm_year*366+second.tm_yday+1,last));
    CHECK(!rebootScheduleDue({2,0,5,0},spring.tm_hour,spring.tm_min,spring.tm_wday,spring.tm_year*366+spring.tm_yday+1,last));
    CHECK(findTimeZone("Asia/Kathmandu",rule)); setenv("TZ",rule,1); tzset(); const time_t midnight=utc(1,1,0,0); tm nepal={};
    CHECK(localtime_r(&midnight,&nepal)); CHECK(nepal.tm_hour==5 && nepal.tm_min==45);
    setenv("TZ","UTC0",1); tzset();
}
int main() { validation(); firingAndEditing(); skipsAndCrud(); recovery(); dstRules(); std::cout<<checks<<" scheduler/storage/DST checks passed\n"; }
