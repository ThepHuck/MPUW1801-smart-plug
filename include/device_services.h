#pragma once
#include <Arduino.h>
bool saveDeviceConfiguration(const String& name,const String& hostname,unsigned long delaySeconds);
int changeAdminPasswordService(const String& current,const String& replacement,String& error);
int queueWifiConfiguration(const String& ssid,const String& password,String& error);
void serviceControlTasks();
