#pragma once
#include <ESP8266WebServer.h>
#include "http_guard.h"

class BoundedWiFiServer : public WiFiServer {
    WiFiClient pending;
    uint32_t acceptedAt=0;
    uint8_t bytes[plug::MAX_REQUEST]; // Static server storage; avoid using half the ESP8266 stack.
public:
    using WiFiServer::WiFiServer;
    WiFiClient accept() {
        if(!pending) { pending=WiFiServer::accept(); acceptedAt=millis(); }
        if(!pending) return WiFiClient();
        const int available=pending.available();
        if(available>int(plug::MAX_REQUEST) || uint32_t(millis()-acceptedAt)>5000) { pending.stop(1); pending=WiFiClient(); return WiFiClient(); }
        if(!available) return WiFiClient();
        const size_t count=pending.peekBytes(bytes,available); // Never ask for bytes not already available.
        const auto state=plug::inspectRequest(bytes,count);
        if(state==plug::RequestState::Reject) { pending.stop(1); pending=WiFiClient(); return WiFiClient(); }
        if(state!=plug::RequestState::Ready) return WiFiClient();
        WiFiClient result=pending; pending=WiFiClient(); result.setTimeout(5000); return result;
    }
};
class HTTPServer : public esp8266webserver::ESP8266WebServerTemplate<BoundedWiFiServer> {
    using Base=esp8266webserver::ESP8266WebServerTemplate<BoundedWiFiServer>;
public:
    using Base::Base;
    void handleClient() {
        Base::handleClient();
        // The framework's close-wait state can otherwise parse pipelined input on this socket.
        if(!keepAlive() && client()) { client().stop(1000); client()=WiFiClient(); }
    }
};
