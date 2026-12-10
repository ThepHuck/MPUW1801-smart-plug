#include "app.h"
#include "device_services.h"
bool saveDeviceConfiguration(const String& name,const String& hostname,unsigned long seconds) {
    if(otaBusy || rebootPending || network.busy() || store.resetPending() || !plug::validField(name.c_str(),name.length(),64,false) ||
       !plug::validField(hostname.c_str(),hostname.length(),63,false)) return false;
    auto candidate=store.config;
    name.toCharArray(candidate.displayName,sizeof(candidate.displayName)); hostname.toCharArray(candidate.hostname,sizeof(candidate.hostname));
    candidate.startupDelaySeconds=seconds;
    if(!plug::validConfig(candidate)) return false;
    const bool reboot=strcmp(candidate.hostname,store.config.hostname)!=0;
    if(!store.save(candidate)) return false;
    power.applyConfiguredDelay(); if(reboot) queueReboot(); return true;
}
int queueWifiConfiguration(const String& ssid,const String& password,String& error) {
    if(otaBusy || rebootPending || network.busy()) {error=F("A configuration operation is already pending.");return 409;}
    if(!plug::validField(ssid.c_str(),ssid.length(),32,false) || !plug::validField(password.c_str(),password.length(),64)) {error=F("Invalid Wi-Fi fields.");return 400;}
    auto candidate=store.config; ssid.toCharArray(candidate.ssid,sizeof(candidate.ssid)); password.toCharArray(candidate.wifiPassword,sizeof(candidate.wifiPassword));
    if(!plug::validConfig(candidate)) {error=F("Invalid SSID or Wi-Fi password.");return 400;}
    if(!network.startAP(plug::APReason::Manual)) {error=F("Setup hotspot unavailable.");return 503;}
    if(!network.queue(candidate)) {error=F("Configuration storage unavailable.");return 500;}
    return 202;
}
