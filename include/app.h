#pragma once
#include "http_server.h"
#include "network.h"
#include "events.h"

extern ConfigStore store;
extern NetworkManager network;
extern EventLog events;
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
