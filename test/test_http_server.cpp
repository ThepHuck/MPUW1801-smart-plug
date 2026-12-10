#include "http_server.h"
#include <cassert>
#include <iostream>
#include <vector>
uint32_t testMillis=0;
std::vector<std::string> diagnostics;
void emitDiagnostic(const char* message) { diagnostics.emplace_back(message); }
unsigned apiIntakes=0;
void handleApiClient(WiFiClient& client,const uint8_t*,size_t,uint32_t) { ++apiIntakes; client.stop(1); }

int main() {
    const std::string body="csrf=01234567890123456789012345678901&password=PublicFixture123&confirm_password=PublicFixture123";
    const std::string header="POST /configure/login HTTP/1.1\r\nHost: plug\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n";
    const std::string full=header+body;
    // Exercise EVERY split, including a separate body and split header lines.
    for(size_t split=1;split<full.size();++split) {
        BoundedWiFiServer server(80);
        auto socket=std::make_shared<FakeSocket>(); server.waiting.push_back(socket);
        socket->packets.push_back(full.substr(0,split));
        assert(!server.accept());
        testMillis+=10;
        socket->packets.push_back(full.substr(split));
        auto client=server.accept(); assert(client);
        assert(size_t(client.available())==full.size());
        auto copy=client;
        assert(copy.read()==full[0]); assert(size_t(client.available())==full.size()-1);
        std::string received(1,full[0]);
        while(client.available()) {
            const size_t count=std::min(size_t(7),client.peekAvailable());
            received.append(client.peekBuffer(),count); client.peekConsume(count);
        }
        assert(received==full); assert(copy.peek()==-1);
        // The underlying socket's unvalidated pipelined input stays inaccessible.
        socket->packets.push_back("POST /on HTTP/1.1\r\n\r\n");
        assert(client.available()==0); assert(copy.read()==-1);
    }
    // All fragments already queued: old peek-based guard could never progress.
    BoundedWiFiServer server(80);
    auto socket=std::make_shared<FakeSocket>(); socket->packets={header,body}; server.waiting.push_back(socket);
    uint8_t bytes[plug::MAX_REQUEST];
    WiFiClient oldPeek(socket);
    const size_t peeked=oldPeek.peekBytes(bytes,size_t(oldPeek.available()));
    assert(peeked==header.size());
    assert(plug::inspectRequest(bytes,peeked)==plug::RequestState::Incomplete);
    assert(oldPeek.peekBytes(bytes,size_t(oldPeek.available()))==peeked); // No forward progress.
    auto client=server.accept(); assert(client);
    assert(client.peekBytes(bytes,sizeof(bytes))==full.size());
    assert(client.read(bytes,sizeof(bytes))==int(full.size()));
    assert(!memcmp(bytes,full.data(),full.size())); assert(client.available()==0);
    auto slow=std::make_shared<FakeSocket>(); slow->packets={header}; server.waiting.push_back(slow);
    assert(!server.accept()); testMillis+=5001; assert(!server.accept()); assert(!slow->open);
    auto oversized=std::make_shared<FakeSocket>(); oversized->packets={std::string(plug::MAX_REQUEST+1,'x')}; server.waiting.push_back(oversized);
    assert(!server.accept()); assert(!oversized->open);
    auto malformed=std::make_shared<FakeSocket>(); malformed->packets={"GET / HTTP/1.1\n\n"}; server.waiting.push_back(malformed);
    assert(!server.accept()); assert(!malformed->open);
    for(const auto& message:diagnostics) assert(message.find("PublicFixture123")==std::string::npos);
    assert(diagnostics.size()==3);
    // Three maximum-length printable passwords can triple in URL encoding.
    std::string encoded; for(unsigned i=0;i<128;++i) encoded+="%25";
    const std::string rotationBody="csrf=01234567890123456789012345678901&current_password="+encoded+"&new_password="+encoded+"&confirm_password="+encoded;
    const std::string browserHeader="POST /configure/password HTTP/1.1\r\nHost: plug\r\nUser-Agent: "+std::string(180,'a')+"\r\nAccept: "+std::string(180,'b')+"\r\nCookie: mpuw_config=01234567890123456789012345678901\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: "+std::to_string(rotationBody.size())+"\r\nReferer: http://plug/configure\r\nOrigin: http://plug\r\nAccept-Language: en-US,en;q=0.9\r\nAccept-Encoding: gzip, deflate\r\nCache-Control: max-age=0\r\nSec-Fetch-Mode: navigate\r\nSec-Fetch-Dest: document\r\n\r\n";
    auto rotation=std::make_shared<FakeSocket>(); rotation->packets={browserHeader,rotationBody}; server.waiting.push_back(rotation);
    auto rotationClient=server.accept(); assert(rotationClient); assert(size_t(rotationClient.available())==browserHeader.size()+rotationBody.size());
    HTTPRequestBuffer request; memcpy(request.bytes,full.data(),full.size()); request.length=full.size();
    request.consume(header.size()); for(size_t i=0;i<header.size();++i) assert(!request.bytes[i]);
    request.clear(); for(auto byte:request.bytes) assert(!byte);
    for(const char* method:{"PUT","PATCH","DELETE"}) {
        const std::string first=std::string(method)+" /api/v1/relay ";
        const std::string rest="HTTP/1.1\r\nAuthorization: Bearer fixture\r\nContent-Length: 4096\r\n\r\n"+std::string(4096,'x');
        auto api=std::make_shared<FakeSocket>(); api->packets={first+rest}; server.waiting.push_back(api);
        assert(!server.accept()); assert(!api->open); assert(api->packets.front()==rest); // Routing consumed no headers/body.
    }
    assert(apiIntakes==3);
    std::cout<<"HTTP transport regression passed: "<<full.size()-1<<" fragmented POST boundaries, queued TCP buffers, shared replay cursor, zeroing, timeout/size/malformed guards and pipelining isolation\n";
}
