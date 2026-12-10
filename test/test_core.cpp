#include "core.h"
#include "storage.h"
#include "network.h"
#include "http_guard.h"
#include "diagnostics.h"
#include "portal_policy.h"
#include "power.h"
#include <LittleFS.h>
#include <ESP8266WiFi.h>
#include <cassert>
#include <iostream>
#include <functional>
#include <random>

uint32_t testMillis=0;
FakeDisk disk;
FakeLittleFS LittleFS;
FakeWiFi WiFi;
FakeESP ESP;
std::vector<std::string> diagnosticMessages;
void emitDiagnostic(const char* message) { diagnosticMessages.emplace_back(message); }
static unsigned checks=0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { std::cerr<<"Failure at line "<<__LINE__<<": "<<#__VA_ARGS__<<'\n'; std::abort(); } } while(0)
const char* key="test-only-recovery-key-32-characters";
const char* hash="0123456789abcdef0123456789abcdef";
plug::Config configured(const char* ssid="test-network") {
    plug::Config c; strcpy(c.ssid,ssid); strcpy(c.wifiPassword,"test-only-password"); strcpy(c.otaHash,hash); return c;
}
void fresh() { disk=FakeDisk(); LittleFS=FakeLittleFS(); WiFi=FakeWiFi(); testMillis=0; diagnosticMessages.clear(); }
void advance(NetworkManager& n,uint32_t value) { testMillis=value; n.tick(value); }
void validation() {
    plug::Config c;
    CHECK(plug::validConfig(c)); CHECK(c.connectTimeout==30); CHECK(c.apLifetime==600); CHECK(c.automaticAP);
    CHECK(!plug::validRecoveryKey("")); CHECK(!plug::validRecoveryKey("short")); CHECK(plug::validRecoveryKey(key));
    CHECK(!plug::validRecoveryKey("REPLACE_WITH_PRIVATE_RANDOM_KEY"));
    CHECK(plug::validField("valid",5,32,false)); CHECK(!plug::validField("a\0b",3,32)); CHECK(!plug::validField("",0,32,false));
    CHECK(!plug::validHostname("-bad")); CHECK(!plug::validHostname("bad.local")); CHECK(!plug::validHostname("Bad"));
    CHECK(plug::validHostname("plug-2"));
    c=configured(); uint8_t bytes[plug::CONFIG_SIZE]; CHECK(plug::encodeConfig(c,bytes));
    plug::Config result; CHECK(plug::decodeConfig(bytes,sizeof(bytes),result)); CHECK(strcmp(c.ssid,result.ssid)==0); CHECK(strcmp(c.otaHash,result.otaHash)==0);
    for (size_t i=0;i<sizeof(bytes);++i) { bytes[i]^=1; CHECK(!plug::decodeConfig(bytes,sizeof(bytes),result)); bytes[i]^=1; }
    for (size_t n=0;n<sizeof(bytes);++n) CHECK(!plug::decodeConfig(bytes,n,result));
    c.connectTimeout=4; CHECK(!plug::validConfig(c)); c.connectTimeout=301; CHECK(!plug::validConfig(c));
    c=configured(); c.apLifetime=59; CHECK(!plug::validConfig(c)); c.apLifetime=3601; CHECK(!plug::validConfig(c));
    c=configured(); memset(c.ssid,'a',sizeof(c.ssid)); CHECK(!plug::validConfig(c));
    c=configured(); strcpy(c.wifiPassword,"short"); CHECK(!plug::validConfig(c)); c.wifiPassword[0]=0; CHECK(plug::validConfig(c));
    c=configured(); c.otaHash[0]='g'; CHECK(!plug::validConfig(c));
    c=configured(); memset(c.wifiPassword,'A',64); c.wifiPassword[64]=0; CHECK(plug::validConfig(c));
    for (unsigned bits=0;bits<16;++bits) CHECK(plug::maySeed(bits&1,bits&2,bits&4,bits&8)==(bits==1));
    CHECK(plug::migrationConfig("legacy","legacy-test-password",hash,result));
    CHECK(strcmp(result.hostname,"mpuw1801")==0); CHECK(strcmp(result.otaHash,hash)==0);
    CHECK(!plug::migrationConfig("","legacy-test-password",hash,result)); CHECK(!plug::migrationConfig("legacy","short",hash,result));
    CHECK(!plug::migrationConfig("legacy","legacy-test-password","bad",result));
    char rssi[16]; plug::formatRSSI(false,31,rssi); CHECK(!strcmp(rssi,"null"));
    plug::formatRSSI(false,-70,rssi); CHECK(!strcmp(rssi,"null"));
    plug::formatRSSI(true,-72,rssi); CHECK(!strcmp(rssi,"-72"));
}
void buttons() {
    using E=plug::ButtonEvent;
    for (uint32_t start : {0U,0xfffff000U}) {
        for (uint32_t duration : {49U,100U,4999U,5000U,14999U,15000U,20000U}) {
            plug::Button b; b.begin(true,start); CHECK(b.tick(true,start+50)==E::None);
            CHECK(b.tick(false,start+100)==E::None);
            if (duration>=50) CHECK(b.tick(false,start+150)==E::None);
            E during=E::None;
            if (duration>=5000) { during=b.tick(false,start+5100); CHECK(during==E::Configure); CHECK(b.tick(false,start+5101)==E::None); }
            if (duration>=15000) CHECK(b.tick(false,start+15100)==E::ResetArmed);
            b.tick(true,start+100+duration);
            E event=b.tick(true,start+150+duration);
            CHECK(event==(duration<50?E::None:duration<5000?E::Toggle:duration<15000?E::None:E::Reset));
            CHECK(b.released(start+150+duration)); CHECK(b.tick(true,start+200+duration)==E::None);
        }
    }
    plug::Button b; b.begin(false,0); CHECK(b.tick(false,20000)==E::None); CHECK(b.tick(true,20001)==E::None);
    CHECK(b.tick(true,20051)==E::None); CHECK(b.tick(false,20100)==E::None); CHECK(b.tick(false,20150)==E::None);
    CHECK(b.tick(true,20200)==E::None); CHECK(b.tick(true,20250)==E::Toggle);
    // A release bounce must not create another gesture or allow reboot.
    b.begin(true,0); b.tick(true,50); b.tick(false,100); b.tick(false,150); b.tick(true,300); CHECK(!b.released(320));
    b.tick(false,320); CHECK(b.tick(true,340)==E::None); CHECK(b.tick(true,390)==E::Toggle);
}
void storage() {
    fresh(); ConfigStore s; CHECK(!s.begin()); CHECK(!disk.formatted); CHECK(!s.pristine());
    CHECK(!s.initialize("short",true)); CHECK(!disk.formatted);
    CHECK(s.initialize(key,true)); CHECK(s.identityValid); CHECK(!s.config.configured()); CHECK(!s.pristine());
    CHECK(s.save(configured()));
    const int writesBefore=disk.operations; CHECK(s.save(configured())); CHECK(disk.operations==writesBefore);
    ConfigStore boot; CHECK(boot.begin()); CHECK(boot.config.configured()); CHECK(strcmp(boot.recoveryKey,key)==0);
    disk.files["/config.dat"][10]^=1; ConfigStore fallback; CHECK(fallback.begin()); CHECK(fallback.backupUsed);
    CHECK(fallback.reset()); CHECK(disk.files.count("/reset.flag"));
    ConfigStore resetBoot; CHECK(resetBoot.begin()); CHECK(!resetBoot.config.configured()); CHECK(!resetBoot.config.otaHash[0]); CHECK(strcmp(resetBoot.recoveryKey,key)==0); CHECK(!resetBoot.pristine());
    // Even a stale valid backup cannot undo the reset marker.
    uint8_t bytes[plug::CONFIG_SIZE]; plug::encodeConfig(configured(),bytes);
    disk.files["/config.bak"]={bytes,bytes+sizeof(bytes)};
    ConfigStore markerBoot; CHECK(markerBoot.begin()); CHECK(!markerBoot.config.configured());
    CHECK(markerBoot.save(configured("replacement"))); CHECK(!disk.files.count("/reset.flag"));
    // Every storage mutation boundary: interrupted save returns an old or fully validated new record.
    const FakeDisk saved=disk;
    int cases=0;
    for (int cut=0;cut<40;++cut) {
        disk=saved; disk.cut=cut; disk.operations=0;
        ConfigStore current; CHECK(current.begin());
        try { current.save(configured("new-network")); } catch(const PowerLoss&) { ++cases; }
        disk.cut=-1; ConfigStore recovered; CHECK(recovered.begin()); CHECK(plug::validConfig(recovered.config));
        CHECK(strcmp(recovered.config.ssid,"replacement")==0 || strcmp(recovered.config.ssid,"new-network")==0);
        CHECK(strcmp(recovered.recoveryKey,key)==0);
    }
    CHECK(cases>10);
    for (int cut=0;cut<35;++cut) {
        disk=saved; disk.cut=cut; disk.operations=0;
        ConfigStore current; CHECK(current.begin()); bool done=false;
        try { done=current.reset(); } catch(const PowerLoss&) {}
        const bool marker=disk.files.count("/reset.flag"); disk.cut=-1;
        ConfigStore recovered; CHECK(recovered.begin());
        if (marker || done) CHECK(!recovered.config.configured());
        CHECK(!recovered.pristine()); CHECK(strcmp(recovered.recoveryKey,key)==0);
    }
    disk=saved; ConfigStore failing; CHECK(failing.begin()); disk.failWrites=true;
    CHECK(!failing.save(configured("failed"))); CHECK(strcmp(failing.config.ssid,"replacement")==0);
    disk=saved; disk.files["/config.dat"][2]=3; ConfigStore future;
    CHECK(!future.begin()); CHECK(strcmp(future.health,"schema_unsupported")==0); CHECK(!future.pristine());
    disk=saved; ConfigStore intentionalReset; CHECK(intentionalReset.begin()); CHECK(intentionalReset.reset());
    // Deliberately leave an old backup behind: a reset marker must dominate it throughout re-provisioning.
    plug::encodeConfig(configured("must-not-return"),bytes);
    disk.files["/config.bak"]={bytes,bytes+sizeof(bytes)};
    const FakeDisk resetDisk=disk;
    for(int cut=0;cut<40;++cut) {
        disk=resetDisk; disk.cut=cut; disk.operations=0;
        ConfigStore current; CHECK(current.begin()); CHECK(!current.config.configured());
        try { current.save(configured("reprovisioned")); } catch(const PowerLoss&) {}
        disk.cut=-1; ConfigStore reboot; CHECK(reboot.begin());
        CHECK(!reboot.config.configured() || strcmp(reboot.config.ssid,"reprovisioned")==0);
    }
    // An interrupted fresh migration cannot overwrite an identity or reset latch on next boot.
    for (int cut=0;cut<65;++cut) {
        fresh(); disk.cut=cut;
        ConfigStore seed;
        try { if(seed.initialize(key,true)) seed.save(configured("legacy")); } catch(const PowerLoss&) {}
        disk.cut=-1; ConfigStore resumed; resumed.begin();
        if (disk.files.count("/identity.dat")) CHECK(!resumed.pristine());
        CHECK(!resumed.config.configured() || strcmp(resumed.config.ssid,"legacy")==0);
    }
}
void recovery() {
    plug::Config c=configured(); plug::RecoveryPolicy p; p.outage(0);
    CHECK(!p.shouldOpen(c,29999)); CHECK(p.shouldOpen(c,30000)); p.open(plug::APReason::Automatic,30000);
    CHECK(!p.expired(c,629999)); CHECK(p.expired(c,630000)); p.close(); CHECK(!p.shouldOpen(c,999999));
    p.open(plug::APReason::Manual,1000000); CHECK(!p.expired(c,1000001));
    c.automaticAP=false; p.close(); p.outage(0); CHECK(!p.shouldOpen(c,600000));
    c=configured(); p.outage(0); p.open(plug::APReason::Manual,0); p.close(); CHECK(!p.shouldOpen(c,700000));
    c=plug::Config(); p.open(plug::APReason::Unconfigured,0); CHECK(!p.expired(c,0xffffffff));
    c=configured(); p.outage(0xfffffff0); p.close(); CHECK(p.shouldOpen(c,uint32_t(0xfffffff0+30000U)));
}
void network() {
    fresh(); ConfigStore s; CHECK(s.initialize(key,true)); CHECK(s.save(configured()));
    NetworkManager n(s); n.begin(); CHECK(WiFi.attempts==1); CHECK(!n.apActive);
    advance(n,29999); CHECK(!n.apActive); advance(n,30000); CHECK(n.apActive); CHECK(n.reconnections==1);
    advance(n,630000); CHECK(n.apActive); advance(n,660000); CHECK(n.apActive); CHECK(n.reconnections==1);
    CHECK(n.startAP(plug::APReason::Manual)); CHECK(n.apActive);
    plug::Config candidate=configured("bad-network"); CHECK(n.queue(candidate)); CHECK(!n.queue(candidate));
    advance(n,660299); CHECK(WiFi.attemptedSSID!="bad-network"); advance(n,660500); CHECK(WiFi.attemptedSSID=="bad-network");
    advance(n,690500); CHECK(strcmp(n.result,"connection_failed")==0); CHECK(strcmp(s.config.ssid,"test-network")==0); CHECK(WiFi.attemptedSSID=="test-network");
    CHECK(n.queue(configured("new-network"))); advance(n,691000); WiFi.connection=WL_CONNECTED; advance(n,691001);
    CHECK(!n.requestReboot); CHECK(!strcmp(n.result,"saved")); CHECK(strcmp(s.config.ssid,"new-network")==0); advance(n,721001); CHECK(!n.apActive);
    fresh(); ConfigStore blank; CHECK(blank.initialize(key,true)); NetworkManager unconfigured(blank); unconfigured.begin();
    CHECK(unconfigured.apActive); advance(unconfigured,36000000); CHECK(unconfigured.apActive); CHECK(!unconfigured.stopAP());
    fresh(); ConfigStore noIdentity; noIdentity.begin(); NetworkManager secured(noIdentity); secured.begin(); CHECK(!secured.apActive); CHECK(!WiFi.accessPoint);
    fresh(); ConfigStore failedSave; CHECK(failedSave.initialize(key,true)); CHECK(failedSave.save(configured()));
    NetworkManager saveFailure(failedSave); saveFailure.begin(); CHECK(saveFailure.queue(configured("candidate"))); advance(saveFailure,500);
    disk.failWrites=true; WiFi.connection=WL_CONNECTED; advance(saveFailure,501); CHECK(!saveFailure.requestReboot); CHECK(strcmp(failedSave.config.ssid,"test-network")==0);
    fresh(); ConfigStore disabled; CHECK(disabled.initialize(key,true)); auto withoutAuto=configured(); withoutAuto.automaticAP=false;
    CHECK(disabled.save(withoutAuto)); NetworkManager manualOnly(disabled); manualOnly.begin(); advance(manualOnly,900000); CHECK(!manualOnly.apActive);
    CHECK(manualOnly.startAP(plug::APReason::Manual)); advance(manualOnly,1500000); CHECK(manualOnly.apActive); CHECK(WiFi.attempts>1);
    fresh(); ConfigStore radioDelay; CHECK(radioDelay.initialize(key,true)); CHECK(radioDelay.save(configured()));
    NetworkManager delayedAP(radioDelay); delayedAP.begin(); WiFi.apDelay=25; advance(delayedAP,30000);
    CHECK(delayedAP.apActive); CHECK(testMillis==30025); advance(delayedAP,30026); CHECK(delayedAP.apActive);
}
void httpGuard() {
    using S=plug::RequestState;
    auto inspect=[](const std::string& r) { return plug::inspectRequest(reinterpret_cast<const uint8_t*>(r.data()),r.size()); };
    const std::string get="GET /status HTTP/1.1\r\nHost: plug\r\n\r\n";
    for(size_t i=0;i<get.size();++i) CHECK(inspect(get.substr(0,i))==S::Incomplete);
    CHECK(inspect(get)==S::Ready);
    const std::string post="POST /config/save HTTP/1.1\r\nContent-Length: 3\r\nContent-Type: application/x-www-form-urlencoded\r\n\r\na=b";
    CHECK(inspect(post)==S::Ready); CHECK(inspect(post.substr(0,post.size()-1))==S::Incomplete);
    CHECK(inspect("POST /on HTTP/1.1\r\nContent-Length: 999999999999\r\n\r\n")==S::Reject);
    CHECK(inspect("POST /on HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n")==S::Reject);
    CHECK(inspect("POST /on HTTP/1.1\r\nContent-Length: 0\r\ncontent-length: 0\r\n\r\n")==S::Reject);
    CHECK(inspect("GET /status HTTP/1.1\n\n")==S::Reject);
    CHECK(inspect("GET /"+std::string(600,'a'))==S::Reject);
    CHECK(inspect(std::string(plug::MAX_REQUEST+1,'a'))==S::Reject);
    CHECK(inspect("POST /config/save HTTP/1.1\r\nContent-Type: multipart/form-data\r\n\r\n")==S::Reject);
    std::mt19937 random(1801);
    for(unsigned i=0;i<3000;++i) {
        std::vector<uint8_t> data(random()%2100);
        for(auto& byte:data) byte=uint8_t(random());
        plug::inspectRequest(data.data(),data.size());
        ++checks; // Sanitizers verify that arbitrary bounded byte streams cannot overrun the parser.
    }
}
void erasedBootstrap() {
    fresh();
    for(unsigned boot=0;boot<5;++boot) {
        ConfigStore normal; CHECK(!normal.begin()); CHECK(!LittleFS.autoFormat); CHECK(disk.formats==0); CHECK(disk.operations==0);
        CHECK(!normal.config.configured()); CHECK(!normal.identityValid);
    }
    ConfigStore migration; CHECK(!migration.begin());
    // Same RAM bootstrap policy as the migration setup path: protected identity only, never implicit station use/format.
    strcpy(migration.recoveryKey,key); migration.identityValid=true; strcpy(migration.config.otaHash,hash);
    NetworkManager bootstrap(migration); bootstrap.begin(); CHECK(bootstrap.apActive); CHECK(WiFi.attempts==0); CHECK(disk.formats==0);
    CHECK(migration.initialize(key,true)); CHECK(disk.formats==1);
    plug::Config legacy; CHECK(plug::migrationConfig("legacy","legacy-test-password",hash,legacy)); CHECK(migration.save(legacy));
    ConfigStore reboot; CHECK(reboot.begin()); CHECK(!strcmp(reboot.config.ssid,"legacy")); CHECK(!strcmp(reboot.config.hostname,"mpuw1801"));
    CHECK(!strcmp(reboot.config.otaHash,hash)); CHECK(!strcmp(reboot.recoveryKey,key));
    const int formats=disk.formats; CHECK(!reboot.pristine()); CHECK(!reboot.initialize(key,false)); CHECK(disk.formats==formats);
    CHECK(reboot.reset()); ConfigStore reset; CHECK(reset.begin()); CHECK(!reset.pristine()); CHECK(!reset.config.configured());
    for(const auto& message:diagnosticMessages) {
        CHECK(message.find(key)==std::string::npos); CHECK(message.find(hash)==std::string::npos);
        CHECK(message.find("legacy-test-password")==std::string::npos);
    }
}
void recoveryPasswords() {
    using R=ConfigStore::Rotation;
    fresh(); ConfigStore s; CHECK(s.initialize(key,true)); CHECK(s.save(configured()));
    const FakeDisk baseline=disk;
    const auto configRecord=disk.files.at("/config.dat"),backupRecord=disk.files.at("/config.bak");
    CHECK(s.rotateRecoveryKey("incorrect","NewPassword123456","NewPassword123456")==R::Unauthorized);
    CHECK(s.rotateRecoveryKey(key,"short","short")==R::Invalid);
    CHECK(s.rotateRecoveryKey(key,"NewPassword123456","different")==R::Mismatch);
    const int before=disk.operations; CHECK(s.rotateRecoveryKey(key,key,key)==R::Unchanged); CHECK(disk.operations==before);
    for(size_t length:{11U,12U,16U,63U,64U}) {
        disk=baseline; ConfigStore current; CHECK(current.begin()); std::string password(length,'A');
        CHECK(current.rotateRecoveryKey(key,password.c_str(),password.c_str())==(length>=12 && length<=63?R::Saved:R::Invalid));
    }
    disk=baseline; ConfigStore failed; CHECK(failed.begin()); disk.failWrites=true;
    CHECK(failed.rotateRecoveryKey(key,"NewPassword123456","NewPassword123456")==R::Failed); CHECK(!strcmp(failed.recoveryKey,key));
    disk.failWrites=false; ConfigStore afterFailure; CHECK(afterFailure.begin()); CHECK(!strcmp(afterFailure.recoveryKey,key));
    CHECK(afterFailure.rotateRecoveryKey(key,"NewPassword123456","NewPassword123456")==R::Saved);
    CHECK(!strcmp(afterFailure.config.wifiPassword,"test-only-password")); CHECK(!strcmp(afterFailure.config.otaHash,hash));
    CHECK(disk.files.at("/config.dat")==configRecord); CHECK(disk.files.at("/config.bak")==backupRecord);
    CHECK(afterFailure.reset()); ConfigStore reset; CHECK(reset.begin()); CHECK(!strcmp(reset.recoveryKey,"NewPassword123456"));
    CHECK(reset.rotateRecoveryKey("NewPassword123456","ChangedAfterReset","ChangedAfterReset")==R::Saved);
    CHECK(disk.files.count("/reset.flag")); ConfigStore resetAgain; CHECK(resetAgain.begin()); CHECK(!resetAgain.config.configured());
    CHECK(!strcmp(resetAgain.recoveryKey,"ChangedAfterReset"));
    for(int cut=0;cut<20;++cut) {
        disk=baseline; ConfigStore current; CHECK(current.begin()); disk.cut=cut; disk.operations=0;
        try { current.rotateRecoveryKey(key,"NewPassword123456","NewPassword123456"); } catch(const PowerLoss&) {}
        disk.cut=-1; ConfigStore reboot; CHECK(reboot.begin());
        CHECK(!strcmp(reboot.recoveryKey,key) || !strcmp(reboot.recoveryKey,"NewPassword123456"));
        CHECK(disk.files.at("/config.dat")==configRecord); CHECK(disk.files.at("/config.bak")==backupRecord);
    }
    fresh(); ConfigStore unavailable; CHECK(!unavailable.begin());
    CHECK(unavailable.rotateRecoveryKey(key,"NewPassword123456","NewPassword123456")==R::Unavailable); CHECK(!disk.formats);
    fresh(); ConfigStore radio; CHECK(radio.initialize(key,true)); CHECK(radio.save(configured()));
    NetworkManager n(radio); n.begin(); CHECK(n.startAP(plug::APReason::Manual)); const auto generation=n.apGeneration;
    CHECK(radio.rotateRecoveryKey(key,"NewPassword123456","NewPassword123456")==R::Saved);
    CHECK(WiFi.apPassword.empty());
    n.scheduleRecoveryRestart(); CHECK(n.busy()); advance(n,999); CHECK(n.apGeneration==generation);
    CHECK(WiFi.apPassword.empty());
    advance(n,1000); CHECK(n.apActive); CHECK(!n.busy()); CHECK(n.apGeneration>generation);
    CHECK(WiFi.apPassword.empty());
    CHECK(!strcmp(radio.config.ssid,"test-network")); CHECK(!strcmp(radio.config.otaHash,hash));
}
void portalAuthentication() {
    plug::PortalSessions sessions;
    const char* a="0123456789abcdef0123456789abcdef";
    const char* b="1123456789abcdef0123456789abcdef";
    const char* csrf="abcdef0123456789abcdef0123456789";
    CHECK(sessions.attempt(0)); CHECK(!sessions.attempt(999)); CHECK(sessions.attempt(1000));
    sessions.issue(a,csrf,1,0);
    CHECK(sessions.find(a,true,true,1,599999)); CHECK(!sessions.find(a,true,true,1,600000));
    CHECK(!sessions.find(a,false,true,1,1)); CHECK(!sessions.find(a,true,false,1,1)); CHECK(!sessions.find(a,true,true,2,1));
    CHECK(!sessions.find(b,true,true,1,1)); CHECK(!sessions.find("",true,true,1,1));
    CHECK(!strcmp(sessions.find(a,true,true,1,1)->csrf,csrf));
    sessions.remove(a); CHECK(!sessions.find(a,true,true,1,1));
    sessions.issue(a,csrf,1,0xfffffff0); CHECK(sessions.find(a,true,true,1,25));
    sessions.clear(); CHECK(!sessions.find(a,true,true,1,25));
    char token[33];
    CHECK(plug::sessionCookie((std::string("other=value; mpuw_session=")+a).c_str(),token)); CHECK(!strcmp(token,a));
    CHECK(!plug::sessionCookie((std::string("mpuw_session=")+a+"; mpuw_session="+b).c_str(),token));
    CHECK(!plug::sessionCookie("mpuw_session=bad",token)); CHECK(!plug::sessionCookie("other=value",token));
    CHECK(plug::captiveProbe("/hotspot-detect.html")); CHECK(plug::captiveProbe("/generate_204")); CHECK(!plug::captiveProbe("/config/save"));
}
void webAuthStorage() {
    fresh(); ConfigStore s; uint8_t salt[16]={1},hash[32]={2},readSalt[16],readHash[32];
    CHECK(s.loadWebAuth(readSalt,readHash)==-1); CHECK(s.initialize(key,true));
    CHECK(s.loadWebAuth(readSalt,readHash)==0); CHECK(s.saveWebAuth(salt,hash));
    ConfigStore reboot; CHECK(reboot.begin()); CHECK(reboot.loadWebAuth(readSalt,readHash)==1);
    CHECK(!memcmp(salt,readSalt,16)); CHECK(!memcmp(hash,readHash,32)); CHECK(!reboot.saveWebAuth(salt,hash));
    CHECK(reboot.reset()); CHECK(reboot.loadWebAuth(readSalt,readHash)==1);
    uint8_t nextSalt[16]={3},nextHash[32]={4};
    disk.failWrites=true; CHECK(!reboot.saveWebAuth(nextSalt,nextHash,true));
    CHECK(reboot.loadWebAuth(readSalt,readHash)==1); CHECK(!memcmp(hash,readHash,32)); CHECK(!memcmp(salt,readSalt,16));
    disk.failWrites=false; CHECK(reboot.saveWebAuth(nextSalt,nextHash,true));
    ConfigStore changed; CHECK(changed.begin()); CHECK(changed.loadWebAuth(readSalt,readHash)==1);
    CHECK(!memcmp(nextHash,readHash,32)); CHECK(!memcmp(nextSalt,readSalt,16));
    CHECK(changed.reset()); CHECK(changed.loadWebAuth(readSalt,readHash)==1); CHECK(!memcmp(nextHash,readHash,32));
    disk.files["/web-auth.dat"][20]^=1; CHECK(reboot.loadWebAuth(readSalt,readHash)==-1); CHECK(!reboot.saveWebAuth(salt,hash));
    CHECK(!reboot.saveWebAuth(salt,hash,true));
    fresh(); CHECK(s.initialize(key,true)); disk.failWrites=true; CHECK(!s.saveWebAuth(salt,hash)); CHECK(s.loadWebAuth(readSalt,readHash)==0);
    disk.failWrites=false; CHECK(!s.saveWebAuth(salt,hash,true));
}
bool commandedOutput=false;
void driveTestPower(bool on) { commandedOutput=on; }
void delayedPower() {
    fresh(); ConfigStore s; CHECK(s.initialize(key,true));
    PowerManager p(s,driveTestPower); const int noWrites=disk.operations;
    p.begin(0); CHECK(!commandedOutput); CHECK(!p.active()); CHECK(p.settings().delaySeconds==60); CHECK(disk.operations==noWrites);
    p.command(true,false); CHECK(commandedOutput); CHECK(p.settings().lastOn); CHECK(p.statePersisted());
    const int savedWrites=disk.operations; p.command(true,false); CHECK(disk.operations==savedWrites);
    ConfigStore reboot; CHECK(reboot.begin()); PowerManager restored(reboot,driveTestPower);
    restored.begin(100); CHECK(!commandedOutput); CHECK(restored.active()); CHECK(restored.remaining(100)==60);
    CHECK(restored.remaining(101)==60); CHECK(restored.remaining(1100)==59);
    CHECK(restored.saveDelay(120)); CHECK(restored.settings().lastOn); CHECK(restored.remaining(1100)==59);
    restored.tick(60099,false); CHECK(!commandedOutput); CHECK(restored.active());
    const int beforeExpiry=disk.operations; restored.tick(60100,false); CHECK(commandedOutput); CHECK(!restored.active()); CHECK(disk.operations==beforeExpiry);
    restored.begin(70000); CHECK(restored.remaining(70000)==120); restored.command(false,false); CHECK(!restored.active()); CHECK(!commandedOutput); CHECK(!restored.settings().lastOn);
    restored.begin(0); CHECK(!restored.active()); restored.tick(200000,false); CHECK(!commandedOutput);
    restored.command(true,false); restored.begin(0); CHECK(restored.active());
    restored.command(true,false); CHECK(commandedOutput); CHECK(!restored.active());
    restored.begin(0); restored.tick(1,true); CHECK(!commandedOutput); CHECK(!restored.active()); CHECK(restored.settings().lastOn);
    restored.command(true,true); CHECK(!commandedOutput); CHECK(restored.settings().lastOn);
    restored.begin(0); restored.stop(); restored.tick(200000,false); CHECK(!commandedOutput); CHECK(restored.settings().lastOn);
    disk.failWrites=true; CHECK(!restored.saveDelay(90)); CHECK(restored.settings().delaySeconds==120);
    restored.command(false,false); CHECK(!commandedOutput); CHECK(!restored.statePersisted()); CHECK(restored.settings().lastOn);
    disk.failWrites=false; CHECK(restored.saveDelay(90)); CHECK(!restored.settings().lastOn); // Retry saves the latest user intent.
    disk.files["/power.dat"][8]=2; restored.begin(0); CHECK(!restored.active()); CHECK(!restored.storageHealthy()); CHECK(!commandedOutput);
    restored.command(true,false); CHECK(restored.storageHealthy()); CHECK(commandedOutput);
    const auto stalePower=disk.files["/power.dat"];
    CHECK(reboot.reset()); disk.files["/power.dat"]=stalePower; // Interrupted deletion must never resurrect ON.
    restored.begin(0); CHECK(!restored.active()); CHECK(!restored.settings().lastOn);
    CHECK(reboot.save(configured())); restored.begin(0); CHECK(!restored.active()); CHECK(!restored.settings().lastOn);
    CHECK(restored.settings().delaySeconds==60);
    CHECK(reboot.reset()); restored.begin(0); CHECK(restored.saveDelay(180));
    restored.begin(0); CHECK(restored.settings().delaySeconds==180); CHECK(!restored.active());
    auto reprovision=configured(); reprovision.startupDelaySeconds=reboot.config.startupDelaySeconds;
    CHECK(reboot.save(reprovision)); restored.begin(0); CHECK(restored.settings().delaySeconds==180); CHECK(!restored.settings().lastOn);
    plug::PowerSettings settings; settings.lastOn=true; settings.delaySeconds=1;
    plug::StartupTimer timer; timer.begin(settings,true,0xfffffff0U); CHECK(timer.remaining(0xfffffff1U)==1);
    CHECK(!timer.tick(uint32_t(0xfffffff0U+999U))); CHECK(timer.tick(uint32_t(0xfffffff0U+1000U))); CHECK(!timer.tick(2000));
    settings.delaySeconds=plug::MAX_POWER_DELAY_SECONDS; timer.begin(settings,true,10); CHECK(timer.remaining(10)==plug::MAX_POWER_DELAY_SECONDS);
    CHECK(!timer.tick(uint32_t(10+settings.delaySeconds*1000U-1))); CHECK(timer.tick(uint32_t(10+settings.delaySeconds*1000U)));
    timer.begin(settings,true,10); CHECK(!timer.tick(uint32_t(10+0x80000000U)));
    CHECK(timer.tick(uint32_t(10+settings.delaySeconds*1000U+1000U))); // Service after the full counter wraps.
    timer.begin(settings,false,0); CHECK(!timer.active()); settings.lastOn=false; timer.begin(settings,true,0); CHECK(!timer.active());
    uint32_t parsed=0; CHECK(plug::parsePowerDelay("1",1,parsed)); CHECK(parsed==1);
    CHECK(plug::parsePowerDelay("4294967",7,parsed)); CHECK(parsed==4294967);
    for(const char* invalid:{"","0","-1","1.5","4294968","9999999999","12s"}) CHECK(!plug::parsePowerDelay(invalid,strlen(invalid),parsed));
    fresh(); ConfigStore unavailable; PowerManager offline(unavailable,driveTestPower); offline.begin(0); CHECK(!offline.active()); CHECK(!offline.storageHealthy());
    offline.command(true,false); CHECK(commandedOutput); CHECK(!offline.statePersisted());
    // Power-loss checkpoints around an atomic replacement preserve either valid record.
    fresh(); CHECK(s.initialize(key,true)); plug::PowerSettings before,after; after.delaySeconds=120; after.lastOn=true; CHECK(s.savePowerSettings(before));
    const auto snapshot=disk;
    for(int cut=0;cut<10;++cut) {
        disk=snapshot; disk.operations=0; disk.cut=cut;
        try { s.savePowerSettings(after); } catch(const PowerLoss&) {}
        disk.cut=-1; ConfigStore boot; CHECK(boot.begin()); plug::PowerSettings actual; CHECK(boot.loadPowerSettings(actual)==1);
        CHECK((actual.delaySeconds==60 && !actual.lastOn) || (actual.delaySeconds==120 && actual.lastOn));
    }
}
void schemaUpgradeAndKeys() {
    fresh(); ConfigStore s; CHECK(s.initialize(key,true)); auto original=configured();
    uint8_t current[plug::CONFIG_SIZE]; CHECK(plug::encodeConfig(original,current));
    uint8_t legacy[plug::LEGACY_CONFIG_SIZE]; memcpy(legacy,current,sizeof(legacy)-4); legacy[2]=1;
    plug::put32(legacy+sizeof(legacy)-4,plug::checksum(legacy,sizeof(legacy)-4));
    disk.files["/config.dat"]={legacy,legacy+sizeof(legacy)}; disk.files["/config.bak"]=disk.files["/config.dat"];
    plug::PowerSettings oldPower; oldPower.lastOn=true; oldPower.delaySeconds=123; CHECK(s.savePowerSettings(oldPower));
    const int writes=disk.operations; ConfigStore upgraded; CHECK(upgraded.begin()); CHECK(disk.operations==writes);
    CHECK(!strcmp(upgraded.config.ssid,original.ssid)); CHECK(!strcmp(upgraded.config.wifiPassword,original.wifiPassword)); CHECK(!strcmp(upgraded.config.otaHash,original.otaHash));
    CHECK(upgraded.config.startupDelaySeconds==123); CHECK(disk.files["/identity.dat"][2]==1); CHECK(disk.files["/config.dat"].size()==plug::LEGACY_CONFIG_SIZE);
    PowerManager p(upgraded,driveTestPower); p.begin(0); CHECK(p.active()); CHECK(p.remaining(0)==123);
    auto candidate=upgraded.config; strcpy(candidate.displayName,"Upgraded plug"); strcpy(candidate.hostname,"upgraded-plug"); candidate.startupDelaySeconds=456;
    CHECK(upgraded.save(candidate)); CHECK(disk.files["/config.dat"].size()==plug::CONFIG_SIZE); CHECK(disk.files["/config.dat"][2]==2);
    ConfigStore reboot; CHECK(reboot.begin()); CHECK(!strcmp(reboot.config.displayName,"Upgraded plug")); CHECK(reboot.config.startupDelaySeconds==456);
    PowerManager q(reboot,driveTestPower); q.begin(0); CHECK(q.remaining(0)==456); // Schema 2 overrides the old power-record delay.
    auto invalid=candidate; invalid.displayName[0]=0; CHECK(!plug::validConfig(invalid)); invalid=candidate; invalid.startupDelaySeconds=0; CHECK(!plug::validConfig(invalid));
    StoredApiKeys keys; CHECK(reboot.loadApiKeyStorage(keys)==0);
    strcpy(keys.entries[0].id,"0123456789abcdef"); strcpy(keys.entries[0].label,"Fixture key"); keys.entries[0].digest[0]=42;
    CHECK(reboot.saveApiKeyStorage(keys)); StoredApiKeys read; CHECK(reboot.loadApiKeyStorage(read)==1); CHECK(read.entries[0].digest[0]==42);
    const auto bytes=disk.files["/api-keys.dat"]; CHECK(bytes.size()==API_KEY_RECORD_SIZE);
    for(size_t i=0;i<bytes.size();++i) { auto damaged=bytes; damaged[i]^=1; CHECK(!decodeApiKeys(damaged.data(),damaged.size(),read)); }
    disk.failWrites=true; auto rejected=keys; strcpy(rejected.entries[0].label,"Rejected"); CHECK(!reboot.saveApiKeyStorage(rejected));
    CHECK(reboot.loadApiKeyStorage(read)==1); CHECK(!strcmp(read.entries[0].label,"Fixture key")); disk.failWrites=false;
    CHECK(reboot.reset()); disk.files["/api-keys.dat"]=bytes; CHECK(reboot.loadApiKeyStorage(read)==0); CHECK(!read.entries[0].id[0]); CHECK(!reboot.saveApiKeyStorage(keys));
    CHECK(reboot.save(configured())); CHECK(reboot.loadApiKeyStorage(read)==1); CHECK(!read.entries[0].id[0]);
}
int main() { validation(); buttons(); storage(); recovery(); network(); httpGuard(); erasedBootstrap(); recoveryPasswords(); portalAuthentication(); webAuthStorage(); delayedPower(); schemaUpgradeAndKeys(); std::cout<<checks<<" behavioral checks passed\n"; }
