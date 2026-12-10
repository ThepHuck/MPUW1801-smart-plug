#include "schedules.h"
#include "diagnostics.h"
void ScheduleManager::begin() {
    saved=plug::ScheduleSettings(); synced=false; lastChecked=0; memset(lastRunDays,0,sizeof(lastRunDays));
    healthy=store.loadSchedules(saved)>=0;
    if(!healthy) diagnostic("[schedules] Storage unavailable or invalid; no schedules loaded.");
}
void ScheduleManager::noteSync(bool fromNtp,time_t utc) {
    if(fromNtp && utc>=1704067200) { synced=true; diagnostic("[clock] NTP time synchronized; scheduled actions are available."); }
}
void ScheduleManager::tick(time_t utc,const tm& local,uint32_t now,bool blocked) {
    if(!synced || !healthy || utc<1704067200 || utc==lastChecked) return;
    lastChecked=utc;
    const int day=local.tm_year*366+local.tm_yday+1;
    for(unsigned i=0;i<saved.count;++i) {
        if(!rebootScheduleDue(saved.entries[i],local.tm_hour,local.tm_min,local.tm_wday,day,lastRunDays[i])) continue;
        // Consume due events even when blocked: never replay a missed action.
        if(blocked || power.active()) continue;
        if(power.cycle(saved.entries[i].delaySeconds,now,false)) diagnostic("[schedules] Scheduled outlet power cycle started; controller remains running.");
    }
}
int ScheduleManager::setTime(const char* host,unsigned hours,const char* zone) {
    if(strlen(host)>253 || strlen(zone)>48 || hours<1 || hours>6) return 400;
    auto candidate=saved; memset(candidate.ntpServer,0,sizeof(candidate.ntpServer)); memset(candidate.timeZone,0,sizeof(candidate.timeZone));
    strcpy(candidate.ntpServer,host); strcpy(candidate.timeZone,zone); candidate.syncHours=uint8_t(hours);
    if(!plug::validSchedules(candidate)) return 400;
    if(!store.saveSchedules(candidate)) return 503;
    saved=candidate; healthy=true; lastChecked=0; return 200;
}
int ScheduleManager::put(unsigned id,const RebootSchedule& entry) {
    if(id>saved.count || id>=MAX_REBOOT_SCHEDULES) return 404;
    if(!validRebootSchedule(entry)) return 400;
    for(unsigned i=0;i<saved.count;++i) if(i!=id && rebootSchedulesOverlap(entry,saved.entries[i])) return 409;
    auto candidate=saved; candidate.entries[id]=entry; const bool adding=id==candidate.count;
    if(adding) ++candidate.count;
    if(!store.saveSchedules(candidate)) return 503;
    saved=candidate; healthy=true; if(adding) lastRunDays[id]=0;
    return adding?201:200;
}
int ScheduleManager::remove(unsigned id) {
    if(id>=saved.count) return 404;
    auto candidate=saved;
    for(unsigned i=id+1;i<candidate.count;++i) candidate.entries[i-1]=candidate.entries[i];
    candidate.entries[--candidate.count]={};
    if(!store.saveSchedules(candidate)) return 503;
    saved=candidate; healthy=true;
    for(unsigned i=id+1;i<=saved.count;++i) lastRunDays[i-1]=lastRunDays[i];
    lastRunDays[saved.count]=0; return 200;
}
int ScheduleManager::replace(const RebootSchedule* entries,unsigned count) {
    if(count>MAX_REBOOT_SCHEDULES) return 400;
    auto candidate=saved; candidate.count=uint8_t(count); int nextDays[MAX_REBOOT_SCHEDULES]={};
    for(unsigned i=0;i<count;++i) {
        candidate.entries[i]=entries[i];
        for(unsigned j=0;j<saved.count;++j) if(entries[i].hour==saved.entries[j].hour && entries[i].minute==saved.entries[j].minute && lastRunDays[j]>nextDays[i]) nextDays[i]=lastRunDays[j];
    }
    for(unsigned i=count;i<MAX_REBOOT_SCHEDULES;++i) candidate.entries[i]={};
    if(!plug::validSchedules(candidate)) return 400;
    if(!store.saveSchedules(candidate)) return 500;
    saved=candidate; healthy=true; memcpy(lastRunDays,nextDays,sizeof(nextDays)); return 200;
}
