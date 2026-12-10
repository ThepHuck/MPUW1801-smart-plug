#pragma once
#include "core.h"
#include "reboot_schedule.h"
#include "time_zone.h"
namespace plug {
struct ScheduleSettings {
    char ntpServer[254]="pool.ntp.org";
    char timeZone[49]="Etc/UTC";
    uint8_t syncHours=1,count=0;
    RebootSchedule entries[MAX_REBOOT_SCHEDULES]={};
};
inline bool validNtpServer(const char* host) {
    const size_t n=strlen(host); if(!n || n>253) return false;
    unsigned label=0; char previous=0;
    for(size_t i=0;i<n;++i) {
        const char c=host[i];
        if(c=='.') { if(!label || previous=='-') return false; label=0; }
        else {
            if(!((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-')) return false;
            if((!label && c=='-') || ++label>63) return false;
        }
        previous=c;
    }
    return label && previous!='-';
}
inline bool validSchedules(const ScheduleSettings& s) {
    if(!bounded(s.ntpServer,sizeof(s.ntpServer)) || !bounded(s.timeZone,sizeof(s.timeZone)) ||
        !validNtpServer(s.ntpServer) || s.syncHours<1 || s.syncHours>6 || s.count>MAX_REBOOT_SCHEDULES) return false;
    char rule[64]; if(!findTimeZone(s.timeZone,rule)) return false;
    for(unsigned i=0;i<s.count;++i) {
        if(!validRebootSchedule(s.entries[i])) return false;
        for(unsigned j=0;j<i;++j) if(rebootSchedulesOverlap(s.entries[i],s.entries[j])) return false;
    }
    return true;
}
constexpr size_t SCHEDULE_RECORD_SIZE=4+254+49+1+1+4*MAX_REBOOT_SCHEDULES+4;
inline bool encodeSchedules(const ScheduleSettings& s,uint8_t* out) {
    if(!validSchedules(s)) return false;
    memset(out,0,SCHEDULE_RECORD_SIZE); memcpy(out,"SC01",4);
    memcpy(out+4,s.ntpServer,strlen(s.ntpServer)); memcpy(out+258,s.timeZone,strlen(s.timeZone));
    out[307]=s.syncHours; out[308]=s.count;
    for(unsigned i=0;i<s.count;++i) {
        const auto& e=s.entries[i]; uint8_t* p=out+309+4*i;
        p[0]=e.hour; p[1]=e.minute; p[2]=e.delaySeconds; p[3]=e.weekdays;
    }
    put32(out+SCHEDULE_RECORD_SIZE-4,checksum(out,SCHEDULE_RECORD_SIZE-4)); return true;
}
inline bool decodeSchedules(const uint8_t* in,size_t size,ScheduleSettings& out) {
    if(size!=SCHEDULE_RECORD_SIZE || memcmp(in,"SC01",4) || get32(in+size-4)!=checksum(in,size-4)) return false;
    ScheduleSettings candidate; memcpy(candidate.ntpServer,in+4,254); memcpy(candidate.timeZone,in+258,49);
    candidate.syncHours=in[307]; candidate.count=in[308];
    for(unsigned i=0;i<MAX_REBOOT_SCHEDULES;++i) {
        const uint8_t* p=in+309+4*i; candidate.entries[i]={p[0],p[1],p[2],p[3]};
    }
    if(!validSchedules(candidate)) return false;
    out=candidate; return true;
}
// Explicit whole-number parsing with overflow rejection, shared by schedule forms.
inline bool parseScheduleNumber(const char* text,size_t size,unsigned maximum,unsigned& out) {
    if(!size || size>10) return false;
    unsigned value=0;
    for(size_t i=0;i<size;++i) {
        if(text[i]<'0' || text[i]>'9') return false;
        const unsigned digit=unsigned(text[i]-'0');
        if(digit>maximum || value>(maximum-digit)/10) return false;
        value=value*10+digit;
    }
    out=value; return true;
}
}
