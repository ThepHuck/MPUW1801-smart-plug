#include <app.h>
#include "api.h"
#include "api_keys.h"
#include "device_services.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <cassert>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <map>
#include <regex>
#include <stdexcept>

uint32_t testMillis=0;
time_t wall=1893456000; // 2030-01-01 UTC; no network time service is contacted.
extern "C" time_t time(time_t* out) noexcept { if(out) *out=wall; return wall; }
FakeESP ESP;
FakeSerial Serial;
FakeDisk disk;
FakeLittleFS LittleFS;
FakeWiFi WiFi;
bool powerState=false,otaBusy=false,rebootPending=false;
ConfigStore store;
void drive(bool on){powerState=on;}
PowerManager power(store,drive);
ScheduleManager scheduler(store,power);
NetworkManager network(store);
EventLog events;
HTTPServer server;
const char* firmwareVersion="0.5.0-dev-test";
std::function<void()> apiYield;
std::function<void(bool)> clockCallback;
unsigned controls=0,checks=0;
#define CHECK(...) do { ++checks; if(!(__VA_ARGS__)) {std::cerr<<"API check failed at "<<__LINE__<<": "<<#__VA_ARGS__<<'\n';std::abort();} } while(0)
void emitDiagnostic(const char*){}
void setPower(bool on){power.command(on,otaBusy||rebootPending);}
void queueReboot(){rebootPending=true;power.stop();}
String statusJSON(){return powerState?"{\"power\":\"on\"}":"{\"power\":\"off\"}";}
bool initializeStorage(bool,const char*){return false;}
void configTime(const char* rule,const char*){setenv("TZ",rule,1);tzset();}
void settimeofday_cb(std::function<void(bool)> callback){clockCallback=callback;}
void serviceControlTasks(){++controls;power.tick(testMillis,otaBusy||rebootPending);updateSchedules();if(!rebootPending)network.tick(testMillis);}

struct Response {
    int code=0;
    std::map<std::string,std::string> headers;
    std::string body;
    DynamicJsonDocument json{65536};
    std::shared_ptr<FakeSocket> socket;
};
Response parse(std::shared_ptr<FakeSocket> socket){
    Response r; r.socket=socket; const auto& raw=socket->output;
    CHECK(raw.find("HTTP/1.1 ")==0); r.code=std::stoi(raw.substr(9,3));
    const auto split=raw.find("\r\n\r\n");CHECK(split!=std::string::npos);
    size_t pos=raw.find("\r\n")+2;
    while(pos<split){auto end=raw.find("\r\n",pos),colon=raw.find(':',pos);CHECK(colon<end);r.headers[raw.substr(pos,colon-pos)]=raw.substr(colon+2,end-colon-2);pos=end+2;}
    pos=split+4;
    if(r.headers["Transfer-Encoding"]=="chunked"){
        while(true){const auto end=raw.find("\r\n",pos);CHECK(end!=std::string::npos);const auto n=std::stoul(raw.substr(pos,end-pos),nullptr,16);pos=end+2;if(!n)break;CHECK(pos+n+2<=raw.size());r.body+=raw.substr(pos,n);pos+=n+2;}
    }else r.body=raw.substr(pos);
    CHECK(!deserializeJson(r.json,r.body)); CHECK(r.headers["Cache-Control"]=="no-store"); CHECK(r.headers["Connection"]=="close");
    return r;
}
std::string wire(const std::string& method,const std::string& path,const std::string& key="",const std::string& body="",const std::string& extra=""){
    std::string text=method+" "+path+" HTTP/1.1\r\nHost: plug\r\n";
    if(!key.empty()) text+="Authorization: Bearer "+key+"\r\n";
    if(method=="PUT"||method=="POST"||method=="PATCH") text+="Content-Type: application/json\r\nContent-Length: "+std::to_string(body.size())+"\r\n";
    return text+extra+"\r\n"+body;
}
Response rawRequest(const std::string& raw){auto socket=std::make_shared<FakeSocket>();socket->packets={raw};WiFiClient client(socket);handleApiClient(client,nullptr,0,testMillis);return parse(socket);}
Response request(const std::string& method,const std::string& path,const std::string& key="",const std::string& body="",const std::string& extra=""){return rawRequest(wire(method,path,key,body,extra));}
std::string csrf(){const auto at=server.body.find("name='csrf' value='");CHECK(at!=std::string::npos);return server.body.substr(at+19,32);}
std::string cookie(){const auto text=server.responseHeaders["Set-Cookie"];CHECK(!text.empty());return text.substr(0,text.find(';'));}
void bootstrap(){
    store.begin();CHECK(store.initialize("FixtureRecoveryKey16",true));
    auto config=store.config;strcpy(config.ssid,"FixtureNetwork");strcpy(config.wifiPassword,"FixtureNetworkPass");strcpy(config.otaHash,"0123456789abcdef0123456789abcdef");CHECK(store.save(config));
    power.begin(0);scheduler.begin();loadApiKeys();beginScheduleClock();WiFi.connection=WL_CONNECTED;WiFi.attemptedSSID=config.ssid;setupPortal();
    server.request("/configure/login",HTTP_GET,{},"",false);const auto token=csrf();
    server.request("/configure/login",HTTP_POST,{{"csrf",token},{"password","FixtureAdminPass1"},{"confirm_password","FixtureAdminPass1"}},"",false);CHECK(server.status==303);server.defaultConfigCookie=cookie();
}
std::string webKey(){
    server.request("/configure/api-keys",HTTP_GET,{},"",false);CHECK(server.status==200);const auto token=csrf();
    server.request("/configure/api-keys",HTTP_POST,{{"csrf",token},{"label","Initial fixture"},{"expirationMode","none"}},"",false);CHECK(server.status==201);
    std::smatch match;CHECK(std::regex_search(server.body,match,std::regex("esp_[0-9a-f]{64}")));const std::string key=match.str();
    server.request("/configure/api-keys",HTTP_GET,{},"",false);CHECK(server.body.find(key)==std::string::npos);
    const auto& stored=disk.files["/api-keys.dat"];CHECK(std::search(stored.begin(),stored.end(),key.begin(),key.end())==stored.end());
    return key;
}
void framing(const std::string& key){
    CHECK(request("GET","/api/v1").code==401);CHECK(request("GET","/api/v1/status","bad").code==401);
    CHECK(rawRequest("GET /api/v1/status?key="+key+" HTTP/1.1\r\nCookie: mpuw_config=01234567890123456789012345678901\r\n\r\n").code==401);
    auto noAuth=request("PUT","/api/v1/relay","","{\"on\":true}");CHECK(noAuth.code==401);CHECK(noAuth.socket->packets.front()=="{\"on\":true}");
    CHECK(request("GET","/api/v1",key).json["version"].as<int>()==1);
    CHECK(request("GET","/api/v1/status",key).code==200);CHECK(request("GET","/api/v1/missing",key).code==404);
    auto wrong=request("DELETE","/api/v1/status",key);CHECK(wrong.code==405);CHECK(wrong.headers["Allow"]=="GET");
    CHECK(request("PUT","/api/v1/relay",key,"{\"on\":true}","authorization: Bearer "+key+"\r\n").code==400);
    CHECK(request("GET","/api/v1/status",key,"","Content-Length: 0\r\nContent-Length: 0\r\n").code==400);
    CHECK(request("GET","/api/v1/status",key,"","If-Match: \"a\"\r\nif-match: \"b\"\r\n").code==400);
    CHECK(request("GET","/api/v1/status",key,"","Transfer-Encoding: chunked\r\n").code==400);
    CHECK(request("GET","/api/v1/status",key,"","Expect: 100-continue\r\n").code==400);
    CHECK(request("GET","/api/v1/status",key,"","X-Pad: "+std::string(600,'x')+"\r\n").code==431);
    std::string largeHeaders;for(unsigned i=0;i<6;++i)largeHeaders+="X-Pad"+std::to_string(i)+": "+std::string(400,'x')+"\r\n";
    CHECK(request("GET","/api/v1/status",key,"",largeHeaders).code==431);
    CHECK(request("PUT","/api/v1/relay",key,std::string(4097,'x')).code==413);
    CHECK(rawRequest("PUT /api/v1/relay HTTP/1.1\r\nAuthorization: Bearer "+key+"\r\nContent-Type: application/json\r\n\r\n").code==411);
    CHECK(rawRequest("PUT /api/v1/relay HTTP/1.1\r\nAuthorization: Bearer "+key+"\r\nContent-Type: text/plain\r\nContent-Length: 2\r\n\r\n{}").code==415);
    for(const auto& json:std::vector<std::string>{"{} trailing","[]","", "{\"on\":tru}","{\"on\\u0000x\":true}",std::string("{\"on\":true}")+std::string(1,'\0')+"extra"}) CHECK(request("PUT","/api/v1/relay",key,json).code==400);
    CHECK(request("PUT","/api/v1/relay",key,"{\"on\":1}").code==400);
    CHECK(request("POST","/api/v1/timer",key,"{\"seconds\":true}").code==400);
    CHECK(request("POST","/api/v1/timer",key,"{\"seconds\":1.0}").code==400);
    CHECK(request("POST","/api/v1/timer",key,"{\"seconds\":\"10\"}").code==400);
    CHECK(request("PUT","/api/v1/relay",key,"{\"on\":true,\"other\":false}").code==400);
    CHECK(rawRequest("GET /api/v1 HTTP/1.1\n\n").code==400);
    const unsigned before=controls;
    CHECK(rawRequest("GET /api/v1 HTTP/1.1\r\nAuthorization: Bearer "+key+"\r\n").code==408);CHECK(controls>before);
    CHECK(rawRequest("PUT /api/v1/relay HTTP/1.1\r\nAuthorization: Bearer "+key+"\r\nContent-Type: application/json\r\nContent-Length: 20\r\n\r\n{}").code==408);
}
void resources(const std::string& key){
    CHECK(request("PUT","/api/v1/relay",key,"{\"on\":true}").json["on"].as<bool>());CHECK(powerState);
    CHECK(request("POST","/api/v1/timer",key,"{\"seconds\":10}").code==200);CHECK(!powerState);CHECK(power.active());
    CHECK(request("POST","/api/v1/timer",key,"{\"seconds\":5}").code==200);CHECK(power.remaining(testMillis)==5);
    CHECK(request("DELETE","/api/v1/timer",key).code==200);CHECK(!power.active());CHECK(!powerState);CHECK(!power.settings().lastOn);
    const std::string ssid=store.config.ssid,wifi=store.config.wifiPassword,ota=store.config.otaHash;
    CHECK(request("PATCH","/api/v1/config",key,"{\"displayName\":\"Fixture Plug\",\"startupDelaySeconds\":30}").code==200);
    CHECK(!strcmp(store.config.displayName,"Fixture Plug"));CHECK(store.config.startupDelaySeconds==30);CHECK(power.settings().delaySeconds==30);CHECK(!rebootPending);
    CHECK(ssid==store.config.ssid && wifi==store.config.wifiPassword && ota==store.config.otaHash);
    auto zones=request("GET","/api/v1/timezones",key);CHECK(zones.code==200);CHECK(zones.json["timeZones"].size()==461);
    CHECK(request("GET","/api/v1/time",key).json["unixTime"].isNull());
    CHECK(request("PATCH","/api/v1/time",key,"{\"timeZone\":\"America/Chicago\",\"syncHours\":3}").code==200);
    CHECK(!strcmp(scheduler.settings().timeZone,"America/Chicago"));CHECK(scheduler.settings().syncHours==3);
    CHECK(request("PATCH","/api/v1/time",key,"{\"syncHours\":7}").code==400);
    CHECK(request("PATCH","/api/v1/config",key,"{\"displayName\":\"bad\\u0000name\"}").code==400);
    CHECK(request("PATCH","/api/v1/config",key,"{\"startupDelaySeconds\":0}").code==400);
    CHECK(request("PATCH","/api/v1/config",key,"{}").code==400);
    disk.failWrites=true;CHECK(request("PATCH","/api/v1/config",key,"{\"displayName\":\"Rejected\",\"startupDelaySeconds\":60}").code==500);
    CHECK(!strcmp(store.config.displayName,"Fixture Plug"));CHECK(store.config.startupDelaySeconds==30);disk.failWrites=false;
    otaBusy=true;CHECK(request("PUT","/api/v1/relay",key,"{\"on\":true}").code==409);otaBusy=false;
    auto wifiStart=request("PUT","/api/v1/wifi",key,"{\"ssid\":\"New Fixture\",\"password\":\"NewFixturePass\"}");CHECK(wifiStart.code==202);
    const auto operation=wifiStart.json["operationId"].as<uint32_t>();CHECK(operation>0);CHECK(network.busy());
    CHECK(request("PATCH","/api/v1/config",key,"{\"displayName\":\"Pending\"}").code==409);CHECK(!strcmp(store.config.displayName,"Fixture Plug"));
    CHECK(request("PUT","/api/v1/wifi",key,"{\"ssid\":\"Other\",\"password\":\"OtherFixturePass\"}").code==409);
    testMillis+=500;network.tick(testMillis);WiFi.connection=WL_CONNECTED;network.tick(++testMillis);
    auto wifiSaved=request("GET","/api/v1/wifi",key);CHECK(wifiSaved.code==200);CHECK(wifiSaved.json["operationId"]==operation);CHECK(wifiSaved.json["operationStatus"]=="saved");
    CHECK(wifiSaved.body.find("NewFixturePass")==std::string::npos);CHECK(!strcmp(store.config.ssid,"New Fixture"));CHECK(ota==store.config.otaHash);
}
void schedules(const std::string& key){
    auto collection=request("GET","/api/v1/schedules",key);const std::string first=collection.headers["ETag"];CHECK(!first.empty());
    const std::string entry="{\"hour\":3,\"minute\":15,\"delaySeconds\":10,\"days\":[1]}";
    CHECK(request("POST","/api/v1/schedules",key,entry).code==428);
    CHECK(request("POST","/api/v1/schedules",key,entry,"If-Match: \"stale\"\r\n").code==412);
    auto added=request("POST","/api/v1/schedules",key,entry,"If-Match: "+first+"\r\n");CHECK(added.code==201);CHECK(added.json["schedules"].size()==1);
    CHECK(request("GET","/api/v1/schedules/0",key).json["days"][0]==1);
    CHECK(request("POST","/api/v1/schedules",key,entry,"If-Match: "+added.headers["ETag"]+"\r\n").code==409);
    CHECK(request("DELETE","/api/v1/schedules/0",key,"","If-Match: "+first+"\r\n").code==412);
    std::string full="{\"schedules\":[";
    for(unsigned i=0;i<32;++i){if(i)full+=',';full+="{\"hour\":"+std::to_string(i/12)+",\"minute\":"+std::to_string((i%12)*5)+",\"delaySeconds\":5,\"days\":[0,1,2,3,4,5,6]}";}
    full+="]}";CHECK(full.size()<=4096);
    auto replaced=request("PUT","/api/v1/schedules",key,full,"If-Match: "+added.headers["ETag"]+"\r\n");
    if(replaced.code!=200) std::cerr<<"Collection replacement fixture: "<<replaced.code<<' '<<replaced.body<<'\n';
    CHECK(replaced.code==200);CHECK(replaced.json["schedules"].size()==32);
    auto invalid=request("PUT","/api/v1/schedules/0",key,"{\"hour\":0,\"minute\":0,\"delaySeconds\":5,\"days\":[1,1]}","If-Match: "+replaced.headers["ETag"]+"\r\n");CHECK(invalid.code==400);
    CHECK(request("PUT","/api/v1/schedules",key,"{\"schedules\":[]}","If-Match: "+replaced.headers["ETag"]+"\r\n").code==200);CHECK(!scheduler.settings().count);
}
void keys(const std::string& key){
    auto expiring=request("POST","/api/v1/keys",key,"{\"label\":\"Days\",\"expiration\":{\"mode\":\"days\",\"days\":1}}");CHECK(expiring.code==503);
    scheduler.noteSync(true,wall);CHECK(request("GET","/api/v1/time",key).json["unixTime"].as<int64_t>()==wall);
    expiring=request("POST","/api/v1/keys",key,"{\"label\":\"Days\",\"expiration\":{\"mode\":\"days\",\"days\":1}}");CHECK(expiring.code==201);
    const std::string expKey=expiring.json["token"].as<const char*>(),expId=expiring.json["id"].as<const char*>();
    CHECK(request("GET","/api/v1/status",expKey).code==200);
    auto metadata=request("GET","/api/v1/keys",key);CHECK(metadata.body.find(expKey)==std::string::npos);CHECK(metadata.body.find("digest")==std::string::npos);
    loadApiKeys();scheduler.invalidateClock();CHECK(request("GET","/api/v1/status",expKey).code==503);CHECK(request("GET","/api/v1/status",key).code==200);
    scheduler.noteSync(true,wall);wall+=86401;testMillis+=86401000;CHECK(request("GET","/api/v1/status",expKey).code==401);
    wall-=86401;loadApiKeys();scheduler.noteSync(true,wall);CHECK(request("GET","/api/v1/status",expKey).code==401); // Durable latch prevents rollback resurrection.
    CHECK(request("DELETE","/api/v1/keys/"+expId,key).code==200);
    auto date=request("POST","/api/v1/keys",key,"{\"label\":\"Date\",\"expiration\":{\"mode\":\"date\",\"date\":\"2030-01-31\"}}");CHECK(date.code==201);
    const std::string dateKey=date.json["token"].as<const char*>(),dateId=date.json["id"].as<const char*>();CHECK(request("DELETE","/api/v1/keys/"+dateId,dateKey).code==200);CHECK(request("GET","/api/v1/status",dateKey).code==401);
    CHECK(request("POST","/api/v1/keys",key,"{\"label\":\"Bad\",\"expiration\":{\"mode\":\"date\",\"date\":\"2030-02-30\"}}").code==400);
    // Revoke while a body is arriving: dispatch must re-authenticate after parsing.
    auto temporary=request("POST","/api/v1/keys",key,"{\"label\":\"In-flight\",\"expiration\":{\"mode\":\"none\"}}");CHECK(temporary.code==201);
    const std::string temporaryKey=temporary.json["token"].as<const char*>(),temporaryId=temporary.json["id"].as<const char*>();
    auto socket=std::make_shared<FakeSocket>(); const std::string body="{\"on\":true}";
    std::string header=wire("PUT","/api/v1/relay",temporaryKey,body);header.resize(header.size()-body.size());socket->packets={header};
    power.command(false,false); bool revoked=false;
    apiYield=[&](){if(!revoked){String error;CHECK(revokeApiKey(temporaryId.c_str(),error)==200);socket->packets.push_back(body);revoked=true;}};
    WiFiClient pending(socket);handleApiClient(pending,nullptr,0,testMillis);apiYield={};CHECK(parse(socket).code==401);CHECK(!powerState);
    // Local midnight on the spring DST transition is 23 hours after local midnight.
    wall=1899352800; // 2030-03-10 06:00 UTC = midnight CST.
    scheduler.noteSync(true,wall);
    auto dst=request("POST","/api/v1/keys",key,"{\"label\":\"DST date\",\"expiration\":{\"mode\":\"date\",\"date\":\"2030-03-10\"}}");CHECK(dst.code==201);
    const std::string dstId=dst.json["id"].as<const char*>();
    bool found=false;for(JsonObject row:dst.json["keys"].as<JsonArray>())if(row["id"]==dstId){CHECK(row["expiresAt"]=="2030-03-11T05:00:00Z");CHECK(row["expirationTimeZone"]=="America/Chicago");found=true;}CHECK(found);
    CHECK(request("PATCH","/api/v1/time",key,"{\"timeZone\":\"Etc/UTC\"}").code==200);
    auto afterZone=request("GET","/api/v1/keys",key);for(JsonObject row:afterZone.json["keys"].as<JsonArray>())if(row["id"]==dstId)CHECK(row["expiresAt"]=="2030-03-11T05:00:00Z");
    CHECK(request("DELETE","/api/v1/keys/"+dstId,key).code==200);
    disk.failWrites=true;auto failed=request("POST","/api/v1/keys",key,"{\"label\":\"Failed\",\"expiration\":{\"mode\":\"none\"}}");CHECK(failed.code==500);CHECK(failed.body.find("esp_")==std::string::npos);disk.failWrites=false;
    for(unsigned i=0;i<4;++i)CHECK(request("POST","/api/v1/keys",key,"{\"label\":\"Slot\",\"expiration\":{\"mode\":\"none\"}}").code==201);
    CHECK(request("POST","/api/v1/keys",key,"{\"label\":\"Full\",\"expiration\":{\"mode\":\"none\"}}").code==409);
}
void passwordAndConfig(const std::string& key){
    testMillis+=1000;CHECK(request("PUT","/api/v1/password",key,"{\"currentPassword\":\"wrong-password\",\"newPassword\":\"NewFixtureAdmin2\"}").code==403);
    CHECK(request("PUT","/api/v1/password",key,"{\"currentPassword\":\"FixtureAdminPass1\",\"newPassword\":\"NewFixtureAdmin2\"}").code==429);
    testMillis+=1000;CHECK(request("PUT","/api/v1/password",key,"{\"currentPassword\":\"FixtureAdminPass1\",\"newPassword\":\"NewFixtureAdmin2\"}").code==200);
    CHECK(request("GET","/api/v1/status",key).code==200);server.request("/configure",HTTP_GET,{},"",false);CHECK(server.status==303);
    CHECK(request("PATCH","/api/v1/config",key,"{\"mdnsName\":\"Kitchen-Plug\",\"displayName\":\"Kitchen\",\"startupDelaySeconds\":45}").code==200);
    CHECK(rebootPending);CHECK(!powerState);CHECK(!strcmp(store.config.hostname,"kitchen-plug"));CHECK(store.config.startupDelaySeconds==45);
    ConfigStore reboot;CHECK(reboot.begin());CHECK(!strcmp(reboot.config.hostname,"kitchen-plug"));CHECK(!strcmp(reboot.config.displayName,"Kitchen"));CHECK(reboot.config.startupDelaySeconds==45);
    rebootPending=false;server.defaultConfigCookie="";server.request("/on",HTTP_POST,{},"",false);CHECK(server.status==200);CHECK(powerState);
}
int main(){bootstrap();const auto key=webKey();framing(key);resources(key);schedules(key);keys(key);passwordAndConfig(key);std::cout<<checks<<" production API/key/service checks passed\n";}
