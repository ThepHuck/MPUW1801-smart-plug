#pragma once
#include <app.h>
#include "device_services.h"
using ScheduleSettings=plug::ScheduleSettings;
inline const ScheduleSettings& getScheduleSettings(){return scheduler.settings();}
inline bool scheduleClockSynced(){return scheduler.clockSynced();}
inline void updateTimer(){power.tick(millis(),otaBusy||rebootPending);}
inline unsigned long secondsRemaining(){return power.remaining(millis());}
inline bool validDisplayName(const String& v){return plug::validField(v.c_str(),v.length(),64,false)&&plug::validDisplayName(v.c_str());}
inline bool validMdnsName(const String& v){return plug::validField(v.c_str(),v.length(),63,false)&&plug::validHostname(v.c_str());}
inline uint32_t scheduleChecksum(const ScheduleSettings& s){uint8_t b[plug::SCHEDULE_RECORD_SIZE]; return plug::encodeSchedules(s,b)?plug::checksum(b,sizeof(b)-4):0;}
inline int scheduleResult(int status,String& error){if(status>=400) error=status==409?"Schedule days and times overlap.":status==404?"Schedule not found.":status==400?"Invalid schedule or time settings.":"Could not persist settings; finish reset setup and check storage.";return status;}
inline int setScheduleTimeSettings(const String& host,unsigned hours,const String& zone,String& error){int code=scheduleResult(scheduler.setTime(host.c_str(),hours,zone.c_str()),error); if(code==200) syncScheduleClock(); return code;}
inline int putRebootSchedule(unsigned id,const RebootSchedule& entry,String& error){return scheduleResult(scheduler.put(id,entry),error);}
inline int removeRebootSchedule(unsigned id,String& error){return scheduleResult(scheduler.remove(id),error);}
inline int replaceRebootSchedules(const RebootSchedule* entries,unsigned count,String& error){return scheduleResult(scheduler.replace(entries,count),error);}
template<typename Visitor> void forEachTimeZone(Visitor visitor){size_t position=0;char name[49],rule[64];while(nextTimeZone(position,name,rule)){visitor(String(name));serviceControlTasks();yield();}}
