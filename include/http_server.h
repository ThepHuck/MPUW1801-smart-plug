#pragma once
#include <ESP8266WebServer.h>
#include "http_guard.h"
#include "diagnostics.h"

// One server request at a time. Copies of the framework's client share the read
// cursor, just as copies of WiFiClient share their underlying TCP receive queue.
struct HTTPRequestBuffer {
    uint8_t bytes[plug::MAX_REQUEST];
    size_t length=0,position=0;
    void clear() { memset(bytes,0,sizeof(bytes)); length=position=0; }
    size_t remaining() const { return length-position; }
    void consume(size_t count) {
        count=count<remaining()?count:remaining();
        memset(bytes+position,0,count); position+=count;
    }
};
class BufferedWiFiClient : public WiFiClient {
    HTTPRequestBuffer* request=nullptr;
public:
    BufferedWiFiClient()=default;
    BufferedWiFiClient(const WiFiClient& socket,HTTPRequestBuffer& buffer):WiFiClient(socket),request(&buffer) {}
    int available() override { return request?int(request->remaining()):0; }
    int peek() override { return available()?request->bytes[request->position]:-1; }
    int read() override { const int byte=peek(); if(byte>=0) request->consume(1); return byte; }
    int read(uint8_t* out,size_t size) override {
        const size_t count=peekBytes(out,size); if(request) request->consume(count); return int(count);
    }
    size_t peekBytes(uint8_t* out,size_t size) override {
        const size_t count=size<size_t(available())?size:size_t(available());
        if(count) memcpy(out,request->bytes+request->position,count);
        return count;
    }
    bool hasPeekBufferAPI() const override { return true; }
    size_t peekAvailable() override { return available(); }
    const char* peekBuffer() override { return request?reinterpret_cast<const char*>(request->bytes+request->position):nullptr; }
    void peekConsume(size_t size) override { if(request) request->consume(size); }
};

class BoundedWiFiServer : public WiFiServer {
    WiFiClient pending;
    uint32_t acceptedAt=0;
    HTTPRequestBuffer request; // Static storage, never half the ESP8266 stack.
public:
    using ClientType=BufferedWiFiClient;
    using WiFiServer::WiFiServer;
    BufferedWiFiClient accept() {
        if(!pending) { pending=WiFiServer::accept(); acceptedAt=millis(); request.clear(); }
        if(!pending) return BufferedWiFiClient();
        const int available=pending.available();
        if(available>int(plug::MAX_REQUEST-request.length) || uint32_t(millis()-acceptedAt)>5000) {
            diagnostic("[http] Request exceeded size or intake timeout; no configuration handler ran.");
            pending.stop(1); pending=WiFiClient(); request.clear(); return BufferedWiFiClient();
        }
        // read() consumes across TCP buffers; peekBytes() only sees the first
        // lwIP buffer, so it cannot gate a request whose body arrives separately.
        if(available>0) {
            const int count=pending.read(request.bytes+request.length,size_t(available));
            if(count>0) request.length+=size_t(count);
        }
        const auto state=plug::inspectRequest(request.bytes,request.length);
        if(state==plug::RequestState::Reject) {
            diagnostic("[http] Request rejected by bounded HTTP validation; no configuration handler ran.");
            pending.stop(1); pending=WiFiClient(); request.clear(); return BufferedWiFiClient();
        }
        if(state!=plug::RequestState::Ready) return BufferedWiFiClient();
        request.position=0;
        BufferedWiFiClient result(pending,request); pending=WiFiClient(); result.setTimeout(5000); return result;
    }
};
class HTTPServer : public esp8266webserver::ESP8266WebServerTemplate<BoundedWiFiServer> {
    using Base=esp8266webserver::ESP8266WebServerTemplate<BoundedWiFiServer>;
public:
    using Base::Base;
    void handleClient() {
        Base::handleClient();
        // The framework's close-wait state can otherwise parse pipelined input on this socket.
        if(!keepAlive() && client()) { client().stop(1000); client()=BufferedWiFiClient(); }
    }
};
