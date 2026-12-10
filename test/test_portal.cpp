#include "app.h"
#include <cstdlib>
#include <iostream>

uint32_t testMillis=0;
FakeESP ESP;
FakeSerial Serial;
FakeWiFi WiFi;
ConfigStore store;
NetworkManager network;
HTTPServer server;
FakeEvents events;
bool powerState=false,otaBusy=false,rebootPending=false;
void setPower(bool state) { powerState=state; }
String statusJSON() { return powerState?"{\"power\":\"on\"}":"{\"power\":\"off\"}"; }
void queueReboot() { rebootPending=true; }
bool initializeStorage(bool,const char*) { return false; }
void emitDiagnostic(const char*) {}
static unsigned checks=0;
#define CHECK(...) do { ++checks; if(!(__VA_ARGS__)) { std::cerr<<"Portal check failed at line "<<__LINE__<<": "<<#__VA_ARGS__<<'\n'; std::abort(); } } while(0)
std::string token(const std::string& body) {
    const auto at=body.find("name='csrf' value='");
    CHECK(at!=std::string::npos);
    return body.substr(at+19,32);
}
std::string cookie() {
    const auto it=server.responseHeaders.find("Set-Cookie"); CHECK(it!=server.responseHeaders.end());
    CHECK(it->second.find("HttpOnly")!=std::string::npos); CHECK(it->second.find("SameSite=Strict")!=std::string::npos);
    return it->second.substr(0,it->second.find(';'));
}
void noPasswordEcho() {
    CHECK(server.body.find("OldRecoveryPass16")==std::string::npos);
    CHECK(server.body.find("NewRecoveryPass16")==std::string::npos);
    CHECK(!server.responseHeaders.count("WWW-Authenticate"));
}
int main() {
    setupPortal();
    server.request("/wifi"); CHECK(server.status==200); CHECK(server.body.find("Refresh connection status")!=std::string::npos); noPasswordEcho();
    const auto setupCSRF=token(server.body);
    server.request("/wifi",HTTP_POST,{{"ssid","home"},{"wifiPassword","fixture-password"}}); CHECK(server.status==403); CHECK(!network.queued);
    server.request("/wifi",HTTP_POST,{{"csrf",setupCSRF},{"ssid","home"},{"wifiPassword","fixture-password"}},"",false); CHECK(server.status==403); CHECK(!network.queued);
    server.request("/wifi",HTTP_POST,{{"csrf",setupCSRF},{"ssid","home"},{"wifiPassword","fixture-password"}}); CHECK(server.status==202); CHECK(network.queued); CHECK(!rebootPending);
    CHECK(server.body.find("fixture-password")==std::string::npos);
    server.request("/login"); CHECK(server.status==200); CHECK(server.media=="text/html"); noPasswordEcho();
    const auto loginCSRF=token(server.body);
    const char* probes[]={"/hotspot-detect.html","/library/test/success.html","/generate_204","/gen_204","/connecttest.txt","/ncsi.txt","/redirect","/canonical.html","/success.txt","/unknown-probe"};
    for(const auto* path:probes) {
        server.request(path,HTTP_GET,{},"",true,"captive.example");
        CHECK(server.status==303); CHECK(server.responseHeaders["Location"]=="http://192.168.4.1/wifi"); noPasswordEcho();
        server.request(path,HTTP_GET,{},"",false); CHECK(server.status==404);
    }
    server.request("/config"); CHECK(server.status==303); noPasswordEcho();
    server.request("/login",HTTP_GET,{},"",false); CHECK(server.status==403);
    server.request("/login",HTTP_POST,{{"username","admin"},{"password",""}}); CHECK(server.status==403); noPasswordEcho();
    testMillis=1000;
    server.request("/login",HTTP_POST,{{"csrf",loginCSRF},{"username","admin"},{"password","incorrect"}}); CHECK(server.status==403); noPasswordEcho();
    testMillis=2000;
    server.request("/login",HTTP_POST,{{"csrf",loginCSRF},{"username","admin"},{"password",""}});
    CHECK(server.status==303); const auto session=cookie(); noPasswordEcho();
    server.request("/config",HTTP_GET,{},session); CHECK(server.status==200); noPasswordEcho();
    CHECK(server.body.find("will disconnect your current AP session")!=std::string::npos);
    CHECK(server.body.find("minlength='12'")!=std::string::npos);
    const auto csrf=token(server.body); CHECK(csrf!=loginCSRF);
    const std::map<std::string,std::string> values={{"csrf",csrf},{"current_password","OldRecoveryPass16"},{"new_password","NewRecoveryPass16"},{"confirm_password","NewRecoveryPass16"}};
    server.request("/config/recovery-password",HTTP_POST,values); CHECK(server.status==403); CHECK(!store.rotations);
    server.request("/config/recovery-password",HTTP_POST,values,session,false); CHECK(server.status==403); CHECK(!store.rotations);
    network.apActive=false; server.request("/config/recovery-password",HTTP_POST,values,session); CHECK(server.status==403); CHECK(!store.rotations); network.apActive=true;
    auto badCSRF=values; badCSRF["csrf"]="incorrect";
    server.request("/config/recovery-password",HTTP_POST,badCSRF,session); CHECK(server.status==403); CHECK(!store.rotations);
    auto oversized=values; oversized["new_password"]=std::string(64,'a');
    testMillis=3000; server.request("/config/recovery-password",HTTP_POST,oversized,session); CHECK(server.status==400); CHECK(!store.rotations);
    testMillis=4000; store.rotationResult=ConfigStore::Rotation::Unauthorized;
    server.request("/config/recovery-password",HTTP_POST,values,session); CHECK(server.status==403); CHECK(!network.restartScheduled); noPasswordEcho();
    testMillis=5000;
    store.rotationResult=ConfigStore::Rotation::Failed;
    server.request("/config/recovery-password",HTTP_POST,values,session); CHECK(server.status==503); CHECK(!network.restartScheduled); noPasswordEcho();
    CHECK(!strcmp(store.recoveryKey,"OldRecoveryPass16"));
    server.request("/config",HTTP_GET,{},session); CHECK(server.status==200);
    testMillis=6000; store.rotationResult=ConfigStore::Rotation::Mismatch;
    server.request("/config/recovery-password",HTTP_POST,values,session); CHECK(server.status==400); CHECK(!network.restartScheduled);
    testMillis=7000; store.rotationResult=ConfigStore::Rotation::Saved;
    server.request("/config/recovery-password",HTTP_POST,values,session); CHECK(server.status==200); CHECK(network.restartScheduled); noPasswordEcho();
    CHECK(server.body.find("disconnect in about one second")!=std::string::npos);
    CHECK(!strcmp(store.recoveryKey,"NewRecoveryPass16"));
    CHECK(store.lastCurrent=="OldRecoveryPass16"); CHECK(store.lastNext=="NewRecoveryPass16"); CHECK(store.lastConfirmation=="NewRecoveryPass16");
    CHECK(server.responseHeaders["Set-Cookie"].find("Max-Age=0")!=std::string::npos);
    server.request("/config",HTTP_GET,{},session); CHECK(server.status==303); noPasswordEcho();
    network.isBusy=false;
    server.request("/login",HTTP_POST,{{"csrf",loginCSRF},{"username","admin"},{"password",""}}); CHECK(server.status==403);
    server.request("/config/start",HTTP_POST,{},"",false); CHECK(server.status==401); CHECK(server.responseHeaders.count("WWW-Authenticate"));
    server.digestOK=true;
    server.request("/config/token",HTTP_GET,{},"",false); CHECK(server.status==200);
    const auto apiToken=server.body.substr(9,32);
    server.request("/config/start",HTTP_POST,{{"csrf",apiToken}},"",false); CHECK(server.status==200);
    server.digestOK=false;
    server.request("/on",HTTP_POST,{},"",false); CHECK(server.status==200); CHECK(server.media=="application/json"); CHECK(powerState);
    server.request("/off",HTTP_POST,{},"",false); CHECK(server.status==200); CHECK(!powerState);
    server.request("/login"); const auto freshCSRF=token(server.body);
    testMillis=8000;
    server.request("/login",HTTP_POST,{{"csrf",freshCSRF},{"username","admin"},{"password",""}}); CHECK(server.status==303); const auto second=cookie();
    server.request("/config",HTTP_GET,{},second); CHECK(server.status==200); const auto secondCSRF=token(server.body);
    server.request("/logout",HTTP_POST,{{"csrf",secondCSRF}},second); CHECK(server.status==303);
    server.request("/config",HTTP_GET,{},second); CHECK(server.status==303);
    testMillis=10000;
    server.request("/login",HTTP_POST,{{"csrf",freshCSRF},{"username","admin"},{"password",""}}); const auto third=cookie();
    ++network.apGeneration; server.request("/config",HTTP_GET,{},third); CHECK(server.status==303);
    CHECK(server.digestChallenges==1);
    std::cout<<checks<<" production portal handler checks passed\n";
}
