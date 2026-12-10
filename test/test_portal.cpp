#include "app.h"
#include <cstdlib>
#include <iostream>
#include <vector>

uint32_t testMillis=0;
FakeESP ESP;
FakeSerial Serial;
FakeWiFi WiFi;
ConfigStore store;
NetworkManager network;
HTTPServer server;
FakeEvents events;
FakePowerManager power;
FakeScheduler scheduler;
void syncScheduleClock() {}
void registerApiKeyRoutes() {}
void registerApi() {}
void formatScheduleClock(char (&out)[96]) { strcpy(out,"Waiting for NTP sync. Schedules are paused until the time is set."); }
bool powerState=false,otaBusy=false,rebootPending=false;
void setPower(bool state) { powerState=state; }
String statusJSON() { return powerState?"{\"power\":\"on\"}":"{\"power\":\"off\"}"; }
void queueReboot() { rebootPending=true; }
bool initializeStorage(bool,const char*) { return false; }
void emitDiagnostic(const char*) {}
// Route adapter only; production PBKDF2 is compiled/tested separately.
void deriveConfigPassword(const char* password,const uint8_t* salt,uint8_t* hash) { for(unsigned i=0;i<32;++i) hash[i]=uint8_t(password[i%strlen(password)])^salt[i%16]; }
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
    server.request("/configure",HTTP_GET,{},"",false); CHECK(server.status==303);
    server.request("/",HTTP_GET,{},"",false); CHECK(server.status==200); CHECK(server.body.find("Configure")!=std::string::npos);
    server.request("/configure/login",HTTP_GET,{},"",false); CHECK(server.status==200); CHECK(server.body.find("Set a configuration password")!=std::string::npos); const auto enrollmentCSRF=token(server.body);
    server.request("/configure/login",HTTP_POST,{{"csrf",enrollmentCSRF},{"password","ConfigFixture123"},{"confirm_password","different"}},"",false); CHECK(server.status==400); CHECK(!store.authState);
    testMillis=1000; store.authWriteFails=true;
    server.request("/configure/login",HTTP_POST,{{"csrf",enrollmentCSRF},{"password","ConfigFixture123"},{"confirm_password","ConfigFixture123"}},"",false); CHECK(server.status==503); CHECK(!store.authState);
    testMillis=2000; store.authWriteFails=false;
    server.request("/configure/login",HTTP_POST,{{"csrf",enrollmentCSRF},{"password","ConfigFixture123"},{"confirm_password","ConfigFixture123"}},"",false); CHECK(server.status==303); CHECK(store.authState==1);
    server.defaultConfigCookie=cookie(); CHECK(server.defaultConfigCookie.find("mpuw_config=")==0);
    testMillis=10000; // Independent legacy AP-session timing tests below.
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
    testMillis=11000;
    server.request("/login",HTTP_POST,{{"csrf",loginCSRF},{"username","admin"},{"password","incorrect"}}); CHECK(server.status==403); noPasswordEcho();
    testMillis=12000;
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
    testMillis=13000; server.request("/config/recovery-password",HTTP_POST,oversized,session); CHECK(server.status==400); CHECK(!store.rotations);
    testMillis=14000; store.rotationResult=ConfigStore::Rotation::Unauthorized;
    server.request("/config/recovery-password",HTTP_POST,values,session); CHECK(server.status==403); CHECK(!network.restartScheduled); noPasswordEcho();
    testMillis=15000;
    store.rotationResult=ConfigStore::Rotation::Failed;
    server.request("/config/recovery-password",HTTP_POST,values,session); CHECK(server.status==503); CHECK(!network.restartScheduled); noPasswordEcho();
    CHECK(!strcmp(store.recoveryKey,"OldRecoveryPass16"));
    server.request("/config",HTTP_GET,{},session); CHECK(server.status==200);
    testMillis=16000; store.rotationResult=ConfigStore::Rotation::Mismatch;
    server.request("/config/recovery-password",HTTP_POST,values,session); CHECK(server.status==400); CHECK(!network.restartScheduled);
    testMillis=17000; store.rotationResult=ConfigStore::Rotation::Saved;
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
    testMillis=18000;
    server.request("/login",HTTP_POST,{{"csrf",freshCSRF},{"username","admin"},{"password",""}}); CHECK(server.status==303); const auto second=cookie();
    server.request("/config",HTTP_GET,{},second); CHECK(server.status==200); const auto secondCSRF=token(server.body);
    server.request("/logout",HTTP_POST,{{"csrf",secondCSRF}},second); CHECK(server.status==303);
    server.request("/config",HTTP_GET,{},second); CHECK(server.status==303);
    testMillis=20000;
    server.request("/login",HTTP_POST,{{"csrf",freshCSRF},{"username","admin"},{"password",""}}); const auto third=cookie();
    ++network.apGeneration; server.request("/config",HTTP_GET,{},third); CHECK(server.status==303);
    CHECK(server.digestChallenges==1);
    server.digestOK=false; rebootPending=false;
    server.request("/",HTTP_GET,{},"",false); CHECK(server.status==200); CHECK(server.body.find("href='/configure'")!=std::string::npos); CHECK(server.body.find("id='switch'")!=std::string::npos); noPasswordEcho();
    strcpy(store.config.ssid,"home"); strcpy(store.config.wifiPassword,"fixture-password"); strcpy(store.config.otaHash,"0123456789abcdef0123456789abcdef");
    server.request("/configure",HTTP_GET,{},"",false); CHECK(server.status==200); noPasswordEcho(); const auto configCSRF=token(server.body);
    CHECK(server.body.find("name='hostname'")!=std::string::npos); CHECK(server.body.find("fixture-password")==std::string::npos);
    const std::map<std::string,std::string> settings={{"csrf",configCSRF},{"hostname","Kitchen-Plug"},{"ssid","home"},{"wifiPassword",""}};
    auto bad=settings; bad["csrf"]="bad"; server.request("/configure",HTTP_POST,bad,"",false); CHECK(server.status==403); CHECK(!rebootPending);
    bad=settings; bad["hostname"]="invalid.local"; server.request("/configure",HTTP_POST,bad,"",false); CHECK(server.status==400);
    server.request("/configure",HTTP_POST,settings,"",false); CHECK(server.status==200); CHECK(rebootPending); CHECK(!strcmp(store.config.hostname,"kitchen-plug"));
    CHECK(!strcmp(store.config.wifiPassword,"fixture-password")); CHECK(!strcmp(store.config.otaHash,"0123456789abcdef0123456789abcdef"));
    rebootPending=false; auto wifi=settings; wifi["ssid"]="new-home"; wifi["wifiPassword"]="new-fixture-password";
    server.request("/configure",HTTP_POST,wifi,"",false); CHECK(server.status==202); CHECK(network.queued); CHECK(!rebootPending); CHECK(!strcmp(network.candidate.ssid,"new-home"));
    server.defaultConfigCookie=""; network.isBusy=false; rebootPending=false;
    server.request("/configure",HTTP_POST,settings,"",false); CHECK(server.status==403);
    server.request("/configure/login",HTTP_GET,{},"",false); CHECK(server.body.find("Sign in to configuration")!=std::string::npos); CHECK(server.body.find("Confirm password")==std::string::npos); const auto signInCSRF=token(server.body);
    testMillis=30000; server.request("/configure/login",HTTP_POST,{{"csrf",signInCSRF},{"username","other"},{"password","ConfigFixture123"}},"",false); CHECK(server.status==400);
    testMillis=31000; server.request("/configure/login",HTTP_POST,{{"csrf",signInCSRF},{"password","IncorrectFixture"}},"",false); CHECK(server.status==403);
    testMillis=32000; server.request("/configure/login",HTTP_POST,{{"csrf",signInCSRF},{"password","ConfigFixture123"}},"",false); CHECK(server.status==303);
    CHECK(server.body.find("ConfigFixture123")==std::string::npos);
    const auto adminCookie=cookie();
    server.request("/configure/password",HTTP_POST,{},"",false); CHECK(server.status==403);
    server.defaultConfigCookie=adminCookie;
    server.request("/configure",HTTP_GET,{},"",false); CHECK(server.status==200);
    CHECK(server.body.find("action='/configure/password'")!=std::string::npos);
    CHECK(server.body.find("autocomplete='current-password'")!=std::string::npos);
    const auto adminCSRF=token(server.body);
    std::map<std::string,std::string> rotation={{"csrf",adminCSRF},{"current_password","ConfigFixture123"},{"new_password","ChangedFixture456"},{"confirm_password","ChangedFixture456"}};
    auto invalid=rotation; invalid["csrf"]="bad";
    server.request("/configure/password",HTTP_POST,invalid,"",false); CHECK(server.status==403);
    otaBusy=true; server.request("/configure/password",HTTP_POST,rotation,"",false); CHECK(server.status==409); otaBusy=false;
    rebootPending=true; server.request("/configure/password",HTTP_POST,rotation,"",false); CHECK(server.status==409); rebootPending=false;
    network.isBusy=true; server.request("/configure/password",HTTP_POST,rotation,"",false); CHECK(server.status==409); network.isBusy=false;
    testMillis=33000; invalid=rotation; invalid["current_password"]="WrongFixture123";
    server.request("/configure/password",HTTP_POST,invalid,"",false); CHECK(server.status==403);
    server.request("/configure/password",HTTP_POST,rotation,"",false); CHECK(server.status==429);
    testMillis=34000; invalid=rotation; invalid["confirm_password"]="DifferentFixture";
    server.request("/configure/password",HTTP_POST,invalid,"",false); CHECK(server.status==400);
    for(const auto& password:std::vector<std::string>{"", "short",std::string(129,'x'),"Bad\nPassword",std::string("Embedded\0Password",17)}) {
        testMillis+=1000; invalid=rotation; invalid["new_password"]=invalid["confirm_password"]=password;
        server.request("/configure/password",HTTP_POST,invalid,"",false); CHECK(server.status==400);
    }
    testMillis+=1000; invalid=rotation; invalid["new_password"]=invalid["confirm_password"]="ConfigFixture123";
    server.request("/configure/password",HTTP_POST,invalid,"",false); CHECK(server.status==400);
    uint8_t originalHash[32]; memcpy(originalHash,store.hash,32);
    const auto originalSSID=std::string(store.config.ssid),originalWiFi=std::string(store.config.wifiPassword),originalOTA=std::string(store.config.otaHash),originalRecovery=std::string(store.recoveryKey);
    testMillis+=1000; store.authWriteFails=true;
    server.request("/configure/password",HTTP_POST,rotation,"",false); CHECK(server.status==503); CHECK(!memcmp(originalHash,store.hash,32));
    server.request("/configure",HTTP_GET,{},"",false); CHECK(server.status==200);
    store.authWriteFails=false; testMillis+=1000;
    server.request("/configure/password",HTTP_POST,rotation,"",false); CHECK(server.status==200); CHECK(memcmp(originalHash,store.hash,32));
    CHECK(server.body.find("changed successfully")!=std::string::npos);
    CHECK(server.body.find("ChangedFixture456")==std::string::npos); CHECK(server.body.find("ConfigFixture123")==std::string::npos);
    CHECK(server.responseHeaders["Set-Cookie"].find("Max-Age=0")!=std::string::npos);
    CHECK(originalSSID==store.config.ssid); CHECK(originalWiFi==store.config.wifiPassword); CHECK(originalOTA==store.config.otaHash); CHECK(originalRecovery==store.recoveryKey);
    CHECK(!rebootPending); CHECK(!otaBusy);
    server.request("/configure",HTTP_GET,{},"",false); CHECK(server.status==303);
    server.request("/configure/password",HTTP_POST,rotation,"",false); CHECK(server.status==403);
    server.defaultConfigCookie="";
    testMillis+=1000; server.request("/configure/login",HTTP_POST,{{"csrf",signInCSRF},{"password","ConfigFixture123"}},"",false); CHECK(server.status==403);
    testMillis+=1000; server.request("/configure/login",HTTP_POST,{{"csrf",signInCSRF},{"password","ChangedFixture456"}},"",false); CHECK(server.status==303);
    const auto rotatedAdminCookie=cookie();
    server.request("/toggle",HTTP_POST,{},"",false); CHECK(server.status==200);
    server.defaultConfigCookie=rotatedAdminCookie;
    server.request("/configure",HTTP_GET,{},"",false); CHECK(server.status==200); const auto delayCSRF=token(server.body);
    CHECK(server.body.find("action='/configure/power-delay'")!=std::string::npos); CHECK(server.body.find("max='4294967'")!=std::string::npos);
    const std::map<std::string,std::string> delayValues={{"csrf",delayCSRF},{"startup_delay_seconds","120"}};
    auto badDelay=delayValues; badDelay["csrf"]="bad";
    server.request("/configure/power-delay",HTTP_POST,badDelay,"",false); CHECK(server.status==403); CHECK(power.saved.delaySeconds==60);
    network.isBusy=true; server.request("/configure/power-delay",HTTP_POST,delayValues,"",false); CHECK(server.status==409); network.isBusy=false;
    otaBusy=true; server.request("/configure/power-delay",HTTP_POST,delayValues,"",false); CHECK(server.status==409); otaBusy=false;
    rebootPending=true; server.request("/configure/power-delay",HTTP_POST,delayValues,"",false); CHECK(server.status==409); rebootPending=false;
    for(const auto& invalidDelay:std::vector<std::string>{"","0","-1","1.5","4294968","999999999999","1second",std::string("12\0",3)}) {
        badDelay=delayValues; badDelay["startup_delay_seconds"]=invalidDelay;
        server.request("/configure/power-delay",HTTP_POST,badDelay,"",false); CHECK(server.status==400);
    }
    power.saveFails=true; server.request("/configure/power-delay",HTTP_POST,delayValues,"",false); CHECK(server.status==503); CHECK(power.saved.delaySeconds==60);
    power.saveFails=false; server.request("/configure/power-delay",HTTP_POST,delayValues,"",false); CHECK(server.status==200); CHECK(power.saved.delaySeconds==120); CHECK(!rebootPending);
    CHECK(originalSSID==store.config.ssid); CHECK(originalWiFi==store.config.wifiPassword); CHECK(originalOTA==store.config.otaHash); CHECK(originalRecovery==store.recoveryKey);
    server.request("/",HTTP_GET,{},"",false); CHECK(server.status==200); CHECK(server.body.find("Configured power-on delay: 120 seconds")!=std::string::npos);
    CHECK(server.body.find("setTimeout(poll,1000)")!=std::string::npos); CHECK(server.body.find("fetch('/status'")!=std::string::npos);
    power.running=true; power.left=42; server.request("/",HTTP_GET,{},"",false); CHECK(server.body.find("Turning ON in: 42 seconds")!=std::string::npos);
    server.defaultConfigCookie=""; server.request("/configure/power-delay",HTTP_POST,delayValues,"",false); CHECK(server.status==403);
    server.request("/schedules",HTTP_GET,{},"",false); CHECK(server.status==303); CHECK(!server.responseHeaders.count("WWW-Authenticate"));
    server.request("/clock",HTTP_GET,{},"",false); CHECK(server.status==303);
    server.request("/schedules/save",HTTP_POST,{},"",false); CHECK(server.status==403);
    server.defaultConfigCookie=rotatedAdminCookie;
    server.request("/schedules",HTTP_GET,{},"",false); CHECK(server.status==200);
    CHECK(server.body.find("battery-backed real-time clock (RTC)")!=std::string::npos);
    CHECK(server.body.find("America/Chicago")!=std::string::npos); CHECK(server.body.find("Asia/Kathmandu")!=std::string::npos);
    CHECK(server.body.find("New schedule")!=std::string::npos); CHECK(server.body.find("Selecting ALL or NONE reboots every day")!=std::string::npos);
    CHECK(server.body.find("fetch('/clock'")!=std::string::npos);
    const auto scheduleToken=token(server.body); CHECK(scheduleToken==delayCSRF);
    CHECK(server.responseHeaders["Cache-Control"]=="no-store");
    server.request("/clock",HTTP_GET,{},"",false); CHECK(server.status==200); CHECK(server.media=="text/plain"); CHECK(server.body.find("Waiting for NTP")!=std::string::npos);
    std::map<std::string,std::string> timeValues={{"csrf",scheduleToken},{"ntpServer","time.example"},{"syncHours","3"},{"timeZone","America/Chicago"}};
    auto badTime=timeValues; badTime["csrf"]="wrong";
    server.request("/schedules/time",HTTP_POST,badTime,"",false); CHECK(server.status==403);
    for(const auto& invalidHost:std::vector<std::string>{"","https://ntp.example","a..b",std::string(64,'a'),std::string("host\0.evil",10)}) {
        badTime=timeValues; badTime["ntpServer"]=invalidHost;
        server.request("/schedules/time",HTTP_POST,badTime,"",false); CHECK(server.status==400);
    }
    for(const char* badHours:{"0","7","1.5","999999999999999"}) {
        badTime=timeValues; badTime["syncHours"]=badHours; server.request("/schedules/time",HTTP_POST,badTime,"",false); CHECK(server.status==400);
    }
    badTime=timeValues; badTime["timeZone"]="Invalid/Zone"; server.request("/schedules/time",HTTP_POST,badTime,"",false); CHECK(server.status==400);
    scheduler.saveFails=true; server.request("/schedules/time",HTTP_POST,timeValues,"",false); CHECK(server.status==503); CHECK(!strcmp(scheduler.saved.ntpServer,"pool.ntp.org"));
    scheduler.saveFails=false; server.request("/schedules/time",HTTP_POST,timeValues,"",false); CHECK(server.status==303); CHECK(scheduler.saved.syncHours==3); CHECK(!strcmp(scheduler.saved.timeZone,"America/Chicago"));
    std::map<std::string,std::string> scheduleValues={{"csrf",scheduleToken},{"id","new"},{"hour","6"},{"minute","5"},{"delaySeconds","10"},{"day1","1"}};
    auto badSchedule=scheduleValues; badSchedule["csrf"]="wrong"; server.request("/schedules/save",HTTP_POST,badSchedule,"",false); CHECK(server.status==403);
    for(const auto& field:std::vector<std::pair<std::string,std::string>>{{"id","-1"},{"hour","24"},{"minute","1"},{"minute","60"},{"delaySeconds","20"},{"day1","0"}}) {
        badSchedule=scheduleValues; badSchedule[field.first]=field.second; server.request("/schedules/save",HTTP_POST,badSchedule,"",false); CHECK(server.status==400);
    }
    otaBusy=true; server.request("/schedules/save",HTTP_POST,scheduleValues,"",false); CHECK(server.status==409); otaBusy=false;
    rebootPending=true; server.request("/schedules/time",HTTP_POST,timeValues,"",false); CHECK(server.status==409); rebootPending=false;
    network.isBusy=true; server.request("/schedules/delete",HTTP_POST,{{"csrf",scheduleToken},{"id","0"}},"",false); CHECK(server.status==409); network.isBusy=false;
    scheduler.saveFails=true; server.request("/schedules/save",HTTP_POST,scheduleValues,"",false); CHECK(server.status==503); CHECK(!scheduler.saved.count); scheduler.saveFails=false;
    server.request("/schedules/save",HTTP_POST,scheduleValues,"",false); CHECK(server.status==303); CHECK(scheduler.saved.count==1); CHECK(scheduler.saved.entries[0].weekdays==2);
    server.request("/schedules/save",HTTP_POST,scheduleValues,"",false); CHECK(server.status==409); CHECK(scheduler.saved.count==1);
    auto tuesday=scheduleValues; tuesday.erase("day1"); tuesday["day2"]="1";
    server.request("/schedules/save",HTTP_POST,tuesday,"",false); CHECK(server.status==303); CHECK(scheduler.saved.count==2);
    server.request("/schedules",HTTP_GET,{{"edit","0"}},"",false); CHECK(server.status==200); CHECK(server.body.find("Edit schedule")!=std::string::npos);
    CHECK(server.body.find("name='day1' value='1' checked")!=std::string::npos);
    server.request("/schedules",HTTP_GET,{{"edit","99"}},"",false); CHECK(server.status==404);
    server.request("/schedules/delete",HTTP_POST,{{"csrf","wrong"},{"id","0"}},"",false); CHECK(server.status==403);
    scheduler.saveFails=true; server.request("/schedules/delete",HTTP_POST,{{"csrf",scheduleToken},{"id","0"}},"",false); CHECK(server.status==503); CHECK(scheduler.saved.count==2); scheduler.saveFails=false;
    server.request("/schedules/delete",HTTP_POST,{{"csrf",scheduleToken},{"id","0"}},"",false); CHECK(server.status==303); CHECK(scheduler.saved.count==1); CHECK(scheduler.saved.entries[0].weekdays==4);
    server.request("/schedules/delete",HTTP_POST,{{"csrf",scheduleToken},{"id","31"}},"",false); CHECK(server.status==404);
    store.mounted=false; server.request("/schedules",HTTP_GET,{},"",false); CHECK(server.status==503); store.mounted=true;
    server.defaultConfigCookie=""; server.request("/on",HTTP_POST,{},"",false); CHECK(server.status==200); CHECK(powerState);
    std::cout<<checks<<" production portal handler checks passed\n";
}
