#pragma once
#include "Arduino.h"
#include <string>
constexpr int WIFI_STA=1,WIFI_AP_STA=3,WL_DISCONNECTED=6,WL_CONNECTED=3;
struct FakeWiFi {
    int connection=WL_DISCONNECTED, attempts=0;
    bool accessPoint=false, apSuccess=true;
    uint32_t apDelay=0;
    std::string attemptedSSID, attemptedPassword, apPassword;
    void persistent(bool) {}
    void mode(int) {}
    void setAutoReconnect(bool) {}
    void hostname(const char*) {}
    void disconnect(bool) { connection=WL_DISCONNECTED; }
    void begin(const char* ssid,const char* pass) { attemptedSSID=ssid; attemptedPassword=pass; ++attempts; }
    int status() const { return connection; }
    int softAPIP() const { return 1; }
    struct Address { String toString() const { return "192.168.1.50"; } };
    Address localIP() const { return {}; }
    std::string SSID() const { return attemptedSSID; }
    bool softAPConfig(IPAddress,IPAddress,IPAddress) { return true; }
    bool softAP(const char*,const char* key=nullptr) { testMillis+=apDelay; accessPoint=apSuccess; if(accessPoint) apPassword=key?key:""; return accessPoint; }
    void softAPdisconnect(bool) { accessPoint=false; }
};
extern FakeWiFi WiFi;
