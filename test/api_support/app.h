#pragma once
#include <ESP8266WiFi.h>
#include "../support/web_server_fake.h"
#include "network.h"
#include "events.h"
#include "power.h"
#include "schedules.h"

extern ConfigStore store;
extern NetworkManager network;
extern EventLog events;
extern PowerManager power;
extern ScheduleManager scheduler;
extern HTTPServer server;
extern bool powerState, otaBusy, rebootPending;
extern const char* firmwareVersion;
void setPower(bool on);
void queueReboot();
String statusJSON();
void setupPortal();
void handleMaintenance();
bool initializeStorage(bool forceFormat, const char* key);
void setMaintenanceWindow();
bool authorizeScheduleRoute(bool mutation);
String scheduleCsrfInput();
String scheduleEscape(const char* value);
void registerScheduleRoutes();
void registerApiKeyRoutes();
void registerApi();

#include <functional>
extern std::function<void()> apiYield;
inline void yield(){++testMillis;if(apiYield) apiYield();}
void configTime(const char*,const char*);
