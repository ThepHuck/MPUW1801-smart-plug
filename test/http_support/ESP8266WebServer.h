#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
extern uint32_t testMillis;
inline uint32_t millis() { return testMillis; }
struct FakeSocket {
    std::deque<std::string> packets;
    bool open=true;
};
class WiFiClient {
protected:
    std::shared_ptr<FakeSocket> socket;
public:
    WiFiClient()=default;
    explicit WiFiClient(std::shared_ptr<FakeSocket> value):socket(value) {}
    virtual ~WiFiClient()=default;
    virtual operator bool() { return socket && socket->open; }
    virtual int available() { size_t n=0; if(socket) for(const auto& p:socket->packets) n+=p.size(); return int(n); }
    virtual int peek() { return available()?uint8_t(socket->packets.front()[0]):-1; }
    virtual int read() { uint8_t out; return read(&out,1)==1?out:-1; }
    virtual int read(uint8_t* out,size_t size) {
        size_t total=0;
        while(total<size && socket && !socket->packets.empty()) {
            auto& packet=socket->packets.front();
            const size_t count=std::min(size-total,packet.size());
            memcpy(out+total,packet.data(),count); packet.erase(0,count); total+=count;
            if(packet.empty()) socket->packets.pop_front();
        }
        return int(total);
    }
    // Model the installed ESP8266 ClientContext: peek exposes one TCP buffer.
    virtual size_t peekBytes(uint8_t* out,size_t size) {
        if(!socket || socket->packets.empty()) return 0;
        size=std::min(size,socket->packets.front().size()); memcpy(out,socket->packets.front().data(),size); return size;
    }
    virtual bool hasPeekBufferAPI() const { return true; }
    virtual size_t peekAvailable() { return socket && !socket->packets.empty()?socket->packets.front().size():0; }
    virtual const char* peekBuffer() { return socket && !socket->packets.empty()?socket->packets.front().data():nullptr; }
    virtual void peekConsume(size_t size) { while(size-- && available()) read(); }
    void setTimeout(int) {}
    bool stop(int) { if(socket) socket->open=false; return true; }
};
class WiFiServer {
public:
    using ClientType=WiFiClient;
    std::deque<std::shared_ptr<FakeSocket>> waiting;
    explicit WiFiServer(int) {}
    WiFiClient accept() { if(waiting.empty()) return {}; auto s=waiting.front(); waiting.pop_front(); return WiFiClient(s); }
};
namespace esp8266webserver {
template<typename Server> class ESP8266WebServerTemplate {
    typename Server::ClientType current;
public:
    explicit ESP8266WebServerTemplate(int) {}
    void handleClient() {}
    bool keepAlive() { return false; }
    typename Server::ClientType& client() { return current; }
};
}
