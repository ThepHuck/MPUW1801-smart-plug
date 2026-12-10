#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESP8266mDNS.h>
#include <MD5Builder.h>
#include <Updater.h>
#include "app.h"
#include "diagnostics.h"
#include "api_keys.h"
#include "device_services.h"

#ifdef MPUW_MIGRATION
#include "secrets.h" // Only this environment imports legacy credentials.
#include "migration_secrets.h"
static_assert(plug::validRecoveryKey(MIGRATION_RECOVERY_AP_KEY), "Supply a private recovery AP key of 12-63 printable characters; 16 random alphanumeric recommended.");
const char* firmwareVersion = "0.5.0+migration";
#else
const char* firmwareVersion = "0.5.0";
#endif

constexpr uint8_t PIN_BUTTON = 2, PIN_BLUE_LED = 12, PIN_POWER = 13;
ConfigStore store;
void drivePower(bool on);
PowerManager power(store,drivePower);
ScheduleManager scheduler(store,power);
NetworkManager network(store);
EventLog events;
HTTPServer server(80);
plug::Button button;
ArduinoOTAClass ota;
bool powerState = false, otaBusy = false, rebootPending = false;
bool otaStarted = false, mdnsStarted = false, lastConnected = false, lastAP = false;
const char* lastNetworkResult = "idle";
uint32_t rebootAt = 0, heartbeatAt = 0;
const char* migrationState = "not_applicable";

void emitDiagnostic(const __FlashStringHelper* message) { Serial.println(message); }

void drivePower(bool on) {
    powerState = on && !otaBusy && !rebootPending;
    digitalWrite(PIN_POWER, powerState ? LOW : HIGH);
}
void setPower(bool on) { power.command(on,otaBusy || rebootPending); }
void queueReboot() {
    if (!rebootPending) { rebootPending = true; rebootAt = millis(); power.stop(); events.add(Event::RebootQueued); }
}
static String escapedJSON(const String& input) {
    String out; out.reserve(input.length()+8);
    for (size_t i=0; i<input.length(); ++i) {
        const uint8_t c = input[i];
        if (c == '"' || c == '\\') { out += '\\'; out += char(c); }
        else if (c < 32) { char code[7]; snprintf(code,sizeof(code),"\\u%04x",c); out += code; }
        else out += char(c);
    }
    return out;
}
String statusJSON() {
    const bool stationConnected=WiFi.status()==WL_CONNECTED;
    char rssi[16]; plug::formatRSSI(stationConnected,stationConnected?WiFi.RSSI():0,rssi);
    char numeric[640];
    snprintf(numeric,sizeof(numeric),
        "\",\"rssi\":%s,\"uptime\":%lu,\"free_heap\":%u,\"reconnection_count\":%lu,"
        "\"config_schema_version\":%u,\"heap_fragmentation\":%u,\"max_free_block\":%u,"
        "\"ota_available\":%s,\"ota_busy\":%s,\"reboot_pending\":%s,\"connect_timeout_seconds\":%lu,"
        "\"automatic_fallback_ap\":%s,\"ap_lifetime_seconds\":%lu,\"sketch_size\":%u,\"free_sketch_space\":%u",
        rssi, millis()/1000, ESP.getFreeHeap(), static_cast<unsigned long>(network.reconnections),
        unsigned(plug::SCHEMA), unsigned(ESP.getHeapFragmentation()), ESP.getMaxFreeBlockSize(),
        otaStarted && (network.apActive || WiFi.status()==WL_CONNECTED) && !rebootPending ? "true":"false",
        otaBusy?"true":"false",rebootPending?"true":"false",static_cast<unsigned long>(store.config.connectTimeout),
        store.config.automaticAP?"true":"false",static_cast<unsigned long>(store.config.apLifetime),ESP.getSketchSize(),ESP.getFreeSketchSpace());
    String json; json.reserve(1536);
    json = F("{\"device\":\"MPUW1801\",\"firmware\":\""); json += firmwareVersion;
    json += F("\",\"power\":\""); json += powerState ? "on":"off";
    json += F("\",\"ip\":\""); json += WiFi.localIP().toString(); json += numeric;
    char powerNumbers[256];
    snprintf(powerNumbers,sizeof(powerNumbers),",\"startup_delay_seconds\":%lu,\"timer_active\":%s,\"timer_remaining_seconds\":%lu,\"last_power_state\":\"%s\",\"power_storage_health\":\"%s\",\"power_state_persisted\":%s",
        static_cast<unsigned long>(power.settings().delaySeconds),power.active()?"true":"false",static_cast<unsigned long>(power.remaining(millis())),
        power.settings().lastOn?"on":"off",power.storageHealthy()?"ok":"unavailable_or_corrupt",power.statePersisted()?"true":"false");
    json+=powerNumbers;
    json+=F(",\"clock_synced\":"); json+=scheduler.clockSynced()?"true":"false";
    json+=F(",\"schedule_count\":"); json+=unsigned(scheduler.settings().count);
    json+=F(",\"schedule_storage_health\":\""); json+=scheduler.storageHealthy()?"ok":"unavailable_or_corrupt";
    json+=F("\",\"time_zone\":\""); json+=scheduler.settings().timeZone; json+='"';
    json += F(",\"hostname\":\""); json += store.config.hostname;
    json += F("\",\"build_environment\":\""); json += MPUW_BUILD_ENV;
    json += F("\",\"migration_state\":\""); json += migrationState;
    json += F("\",\"wifi_state\":\""); json += network.state();
    json += F("\",\"provisioning_state\":\""); json += network.provisioning();
    json += F("\",\"filesystem_health\":\""); json += store.health;
    json += F("\",\"reset_reason\":\""); json += escapedJSON(ESP.getResetReason());
    json += F("\"}"); return json;
}

#ifdef MPUW_MIGRATION
static bool seedLegacy() {
    plug::Config c;
    diagnostic("[migration] Validating compiled legacy configuration; credentials are not logged.");
    if (!OTA_PASSWORD[0]) { migrationState="seed_invalid"; diagnostic("[migration] Seed refused: OTA credential is empty."); return false; }
    MD5Builder md5; md5.begin(); md5.add(OTA_PASSWORD); md5.calculate();
    if (!plug::migrationConfig(WIFI_SSID,WIFI_PASSWORD,md5.toString().c_str(),c)) {
        migrationState="seed_invalid"; diagnostic("[migration] Seed refused: invalid compiled configuration."); return false;
    }
    if (!store.save(c)) { migrationState="seed_write_failed"; diagnostic("[migration] Seed persistence failed; recover through protected setup."); return false; }
    migrationState="seeded";
    diagnostic("[migration] Legacy station settings and OTA digest saved; hostname mpuw1801 retained.");
    return true;
}
#endif
bool initializeStorage(bool forceFormat, const char* key) {
    diagnostic("[bootstrap] Explicit storage initialization requested.");
    if (!store.initialize(key,forceFormat)) { diagnostic("[bootstrap] Initialization failed or was refused; no key is logged."); return false; }
#ifdef MPUW_MIGRATION
    // Only the deliberate fresh initialization path imports legacy credentials.
    if (!seedLegacy()) return false;
#else
    diagnostic("[bootstrap] Normal image: recovery identity saved. Enter station and OTA settings through protected setup.");
#endif
    events.add(Event::StorageReady); queueReboot(); return true;
}
static void startOTA() {
    if (otaStarted || rebootPending || !store.config.otaHash[0] || (!network.apActive && WiFi.status()!=WL_CONNECTED)) return;
    ota.setHostname(store.config.hostname); ota.setPasswordHash(store.config.otaHash);
    ota.setRebootOnSuccess(false);
    ota.onStart([]() {
        otaBusy = true; power.stop(); events.add(Event::OTAStart);
        // ESP8266 3.1.2 has no abort(); end an empty update before it can write any flash.
        if (ota.getCommand()!=U_FLASH) Update.end();
    });
    ota.onEnd([]() { events.add(Event::OTAEnd); queueReboot(); });
    ota.onError([](ota_error_t) {
        if (Update.isRunning()) Update.end();
        otaBusy = false; power.stop(); events.add(Event::OTAError);
    });
    ota.begin(false); otaStarted = true;
}

void setup() {
    const uint32_t bootTime=millis();
    // Actual AC relay behavior is unverified. Keep GPIO13 inactive before enabling output.
    digitalWrite(PIN_POWER,HIGH); pinMode(PIN_POWER,OUTPUT);
    digitalWrite(PIN_BLUE_LED,HIGH); pinMode(PIN_BLUE_LED,OUTPUT);
    pinMode(PIN_BUTTON,INPUT_PULLUP);
    pinMode(4,INPUT); pinMode(14,INPUT); pinMode(15,INPUT);
    button.begin(digitalRead(PIN_BUTTON)==HIGH,millis());
    Serial.begin(115200);
    Serial.printf("\nMPUW1801 %s\n",firmwareVersion);
    Serial.printf("[boot] PlatformIO environment: %s\n",MPUW_BUILD_ENV);
    events.add(Event::Boot);
    store.begin();
    Serial.printf("[storage] State: %s; mounted=%s; saved_identity=%s\n",store.health,store.mounted?"yes":"no",store.identityValid?"yes":"no");
#ifdef MPUW_MIGRATION
    diagnostic("[migration] Migration image: private legacy seed is compiled in; existing identity/configuration/reset markers are preserved.");
    migrationState=store.config.configured()?"existing_configuration":store.identityValid?"manual_configuration_required":"seed_not_applied";
    if (store.pristine() && plug::validRecoveryKey(MIGRATION_RECOVERY_AP_KEY)) {
        if (store.initialize(MIGRATION_RECOVERY_AP_KEY,false)) seedLegacy();
    }
    // Mount failure requires explicit initialization. Bootstrap is AP-only, never legacy station Wi-Fi.
    if (!store.mounted && plug::validRecoveryKey(MIGRATION_RECOVERY_AP_KEY)) {
        strlcpy(store.recoveryKey,MIGRATION_RECOVERY_AP_KEY,sizeof(store.recoveryKey)); store.identityValid = true;
        MD5Builder md5; md5.begin(); md5.add(OTA_PASSWORD); md5.calculate();
        md5.toString().toCharArray(store.config.otaHash,sizeof(store.config.otaHash));
        migrationState="awaiting_initialization";
        diagnostic("[migration] Filesystem unavailable: protected AP bootstrap enabled from private seed; no legacy station attempt or automatic format.");
        diagnostic("[migration] Initialize explicitly through /config on the AP, or runtime 5-second hold then serial INITIALIZE.");
    }
#else
    diagnostic("[boot] Normal image: no compiled station credentials or recovery key; migration seeding is unavailable.");
    if (!store.identityValid) {
        diagnostic("[bootstrap] No usable recovery identity: protected provisioning cannot start; unsecured AP fallback is forbidden.");
        diagnostic("[bootstrap] After boot hold the button for 5 seconds and release, then send INITIALIZE with a privately supplied key over serial.");
        diagnostic("[bootstrap] To import old compiled credentials instead, explicitly upload the mpuw1801_migration environment over serial.");
    }
#endif
    events.add(store.mounted && store.identityValid ? Event::StorageReady : Event::StorageFault);
    power.begin(bootTime);
    scheduler.begin(); loadApiKeys();
    network.begin(); beginScheduleClock(); setupPortal();
}
void serviceControlTasks() {
    const uint32_t now = millis();
    const plug::ButtonEvent action = button.tick(digitalRead(PIN_BUTTON)==HIGH,now);
    if (!otaBusy && !rebootPending) {
        if (action==plug::ButtonEvent::Toggle) setPower(!powerState);
        else if (action==plug::ButtonEvent::Configure) { setMaintenanceWindow(); network.startAP(plug::APReason::Manual); }
        else if (action==plug::ButtonEvent::ResetArmed) events.add(Event::ResetArmed);
        else if (action==plug::ButtonEvent::Reset) {
            power.stop();
            if (store.reset()) { scheduler.begin(); loadApiKeys(); events.add(Event::ResetDone); network.afterReset(); queueReboot(); }
            else events.add(Event::ResetFailed);
        }
    }
    power.tick(millis(),otaBusy || rebootPending);
    updateSchedules();
    if (!rebootPending) network.tick(millis());
    if (network.requestReboot) { network.requestReboot=false; events.add(Event::ConfigSaved); queueReboot(); }
    if (lastNetworkResult!=network.result) {
        lastNetworkResult=network.result;
        power.applyConfiguredDelay();
        if (!strcmp(network.result,"connection_failed") || !strcmp(network.result,"save_failed")) events.add(Event::ConfigFailed);
    }
}
void loop() {
    const uint32_t now=millis();
    serviceControlTasks(); updateApiKeys();
    const bool connected = WiFi.status()==WL_CONNECTED;
    if (connected!=lastConnected) {
        events.add(connected?Event::Connected:Event::Disconnected); lastConnected=connected;
        if(connected) syncScheduleClock();
        if (mdnsStarted) { MDNS.close(); mdnsStarted=false; }
    }
    if (network.apActive!=lastAP) { events.add(network.apActive?Event::APStarted:Event::APStopped); lastAP=network.apActive; }
    startOTA();
    if (connected && !mdnsStarted) {
        mdnsStarted=MDNS.begin(store.config.hostname);
        if (mdnsStarted) { MDNS.addService("http","tcp",80); if (otaStarted) MDNS.enableArduino(8266,true); }
    }
    if (mdnsStarted) MDNS.update();
    server.handleClient();
    if (otaStarted && !network.busy() && !rebootPending) ota.handle();
    handleMaintenance();
    const uint32_t blink = button.resetArmed()?80:network.apActive?150:500;
    digitalWrite(PIN_BLUE_LED, !button.resetArmed() && !network.apActive && connected ? LOW : (now/blink)%2 ? LOW:HIGH);
    if (plug::elapsed(now,heartbeatAt)>=15000) { heartbeatAt=now; Serial.println(statusJSON()); }
    const uint32_t rebootNow=millis(); // HTTP/flash callbacks may have queued a reboot after the loop's initial sample.
    if (rebootPending && !otaBusy && plug::elapsed(rebootNow,rebootAt)>=1000 && button.released(rebootNow) && digitalRead(PIN_BUTTON)==HIGH) ESP.restart();
    // onEnd keeps outputs locked until the transfer routine has returned.
    if (rebootPending) otaBusy=false;
    delay(1);
}
