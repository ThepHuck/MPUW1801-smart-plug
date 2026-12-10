#pragma once
#include "../support/Arduino.h"
#include "schedules.h"
extern ScheduleManager scheduler;
extern bool otaBusy,rebootPending;
void configTime(const char* rule,const char* server);
