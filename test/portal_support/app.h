#pragma once
// Host adapter for the production portal handlers. No sockets, serial ports or real flash.
#include "core.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>
#define F(text) text
class String {
    std::string value;
public:
    String()=default;
    String(const char* text):value(text?text:""){}
    String(const std::string& text):value(text){}
    const char* c_str() const { return value.c_str(); }
    size_t length() const { return value.size(); }
    char operator[](size_t index) const { return value[index]; }
    void reserve(size_t n) { value.reserve(n); }
    void toLowerCase() { for(auto& c:value) c=char(std::tolower(static_cast<unsigned char>(c))); }
    void toCharArray(char* target,size_t n) const { if(n) { const size_t count=std::min(n-1,value.size()); memcpy(target,value.data(),count); target[count]=0; } }
    String& operator+=(const String& other) { value+=other.value; return *this; }
    String& operator+=(char c) { value+=c; return *this; }
    String& operator+=(uint32_t n) { value+=std::to_string(n); return *this; }
    friend String operator+(String first,const String& second) { first+=second; return first; }
    friend bool operator==(const String& first,const String& second) { return first.value==second.value; }
    friend bool operator!=(const String& first,const String& second) { return !(first==second); }
};
extern uint32_t testMillis;
inline uint32_t millis() { return testMillis; }
struct FakeESP {
    uint8_t next=1;
    void random(uint8_t* bytes,size_t n) { for(size_t i=0;i<n;++i) bytes[i]=next++; }
};
extern FakeESP ESP;
struct FakeSerial {
    int available() const { return 0; }
    int read() const { return -1; }
    void println(const char*) {}
};
extern FakeSerial Serial;
constexpr int WL_CONNECTED=3;
struct FakeWiFi { struct Address { String toString() const { return "192.168.1.50"; } }; int softAPIP() const { return 1; } Address localIP() const { return {}; } int status() const { return WL_CONNECTED; } };
extern FakeWiFi WiFi;
constexpr int HTTP_GET=0,HTTP_POST=1,DIGEST_AUTH=1;
struct ConfigStore {
    enum class Rotation { Saved,Unchanged,Unauthorized,Invalid,Mismatch,Unavailable,Failed };
    plug::Config config;
    char recoveryKey[64]="OldRecoveryPass16";
    bool mounted=true,identityValid=true;
    Rotation rotationResult=Rotation::Failed;
    int rotations=0;
    std::string lastCurrent,lastNext,lastConfirmation;
    bool pristine() const { return false; }
    Rotation rotateRecoveryKey(const char* current,const char* next,const char* confirmation) {
        ++rotations;
        lastCurrent=current; lastNext=next; lastConfirmation=confirmation;
        if(rotationResult==Rotation::Saved) strcpy(recoveryKey,next);
        return rotationResult;
    }
};
struct NetworkManager {
    bool apActive=true,isBusy=false,restartScheduled=false,queued=false;
    uint32_t apGeneration=1;
    const char* result="idle";
    bool busy() const { return isBusy; }
    bool startAP(plug::APReason) { apActive=true; return true; }
    bool stopAP() { apActive=false; return true; }
    bool queue(const plug::Config&) { queued=true; return true; }
    void scheduleRecoveryRestart() { restartScheduled=true; isBusy=true; }
};
struct FakeEvents { String json() const { return "[]"; } };
class HTTPServer {
public:
    using Handler=std::function<void()>;
    struct Client {
        int ip=1;
        int localIP() const { return ip; }
        void setTimeout(int) {}
    } socket;
    std::map<std::pair<std::string,int>,Handler> routes;
    Handler missing;
    std::map<std::string,std::string> args,headers,responseHeaders;
    std::string path,host="192.168.4.1",body,media;
    int methodValue=HTTP_GET,status=0,digestChallenges=0;
    bool digestOK=false;
    void keepAlive(bool) {}
    Client& client() { return socket; }
    String hostHeader() const { return host; }
    String header(const char* name) const { auto it=headers.find(name); return it==headers.end()?String():String(it->second); }
    String arg(const char* name) const { auto it=args.find(name); return it==args.end()?String():String(it->second); }
    int method() const { return methodValue; }
    String uri() const { return path; }
    void sendHeader(const char* name,const String& value) { responseHeaders[name]=value.c_str(); }
    void send(int code,const char* type,const String& content) { status=code; media=type; body=content.c_str(); }
    bool authenticateDigest(const char*,const String&) const { return digestOK; }
    void requestAuthentication(int,const char*,const char* message) {
        ++digestChallenges; sendHeader("WWW-Authenticate","Digest realm=MPUW1801"); send(401,"text/plain",message);
    }
    template<typename... Args> void collectHeaders(const Args&...) {}
    void on(const char* route,int method,Handler handler) { routes[{route,method}]=handler; }
    void onNotFound(Handler handler) { missing=handler; }
    void begin() {}
    void request(const char* route,int method=HTTP_GET,const std::map<std::string,std::string>& values={},const std::string& cookie="",bool ap=true,const char* hostValue="192.168.4.1") {
        args=values; headers.clear(); if(!cookie.empty()) headers["Cookie"]=cookie;
        responseHeaders.clear(); body.clear(); media.clear(); status=0; socket.ip=ap?1:2;
        host=hostValue; path=route; methodValue=method;
        auto found=routes.find({route,method}); if(found!=routes.end()) found->second(); else missing();
    }
};
extern ConfigStore store;
extern NetworkManager network;
extern HTTPServer server;
extern FakeEvents events;
extern bool powerState,otaBusy,rebootPending;
void setPower(bool state);
String statusJSON();
void queueReboot();
bool initializeStorage(bool,const char*);
void setupPortal();
