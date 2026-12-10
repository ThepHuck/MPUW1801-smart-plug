#pragma once
#include <Arduino.h>
#include <functional>
#include <map>
#include <string>
constexpr int HTTP_GET=0,HTTP_POST=1,DIGEST_AUTH=1;
constexpr size_t CONTENT_LENGTH_UNKNOWN=size_t(-1);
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
    std::string defaultConfigCookie;
    void keepAlive(bool) {}
    Client& client() { return socket; }
    String hostHeader() const { return host; }
    String header(const char* name) const { auto it=headers.find(name); return it==headers.end()?String():String(it->second); }
    String arg(const char* name) const { auto it=args.find(name); return it==args.end()?String():String(it->second); }
    bool hasArg(const char* name) const { return args.count(name)!=0; }
    int method() const { return methodValue; }
    String uri() const { return path; }
    void sendHeader(const char* name,const String& value) { responseHeaders[name]=value.c_str(); }
    void send(int code,const char* type,const String& content) { status=code; media=type; body=content.c_str(); }
    void sendContent(const String& content) { body+=content.c_str(); }
    void setContentLength(size_t) {}
    bool authenticateDigest(const char*,const String&) const { return digestOK; }
    void requestAuthentication(int,const char*,const char* message) {
        ++digestChallenges; sendHeader("WWW-Authenticate","Digest realm=MPUW1801"); send(401,"text/plain",message);
    }
    template<typename... Args> void collectHeaders(const Args&...) {}
    void on(const char* route,int method,Handler handler) { routes[{route,method}]=handler; }
    void onNotFound(Handler handler) { missing=handler; }
    void begin() {}
    void request(const char* route,int method=HTTP_GET,const std::map<std::string,std::string>& values={},const std::string& cookie="",bool ap=true,const char* hostValue="192.168.4.1") {
        args=values; headers.clear(); const auto cookies=cookie+(cookie.empty() || defaultConfigCookie.empty()?"":"; ")+defaultConfigCookie; if(!cookies.empty()) headers["Cookie"]=cookies;
        responseHeaders.clear(); body.clear(); media.clear(); status=0; socket.ip=ap?1:2;
        host=hostValue; path=route; methodValue=method;
        auto found=routes.find({route,method}); if(found!=routes.end()) found->second(); else missing();
    }
};
