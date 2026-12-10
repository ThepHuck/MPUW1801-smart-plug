#include "network.h"
#include "diagnostics.h"
#include <ESP8266WiFi.h>

void NetworkManager::connect(const plug::Config& c, uint32_t now) {
    if (everAttempted) ++reconnections;
    everAttempted = true; attemptAt = now;
    WiFi.disconnect(false);
    WiFi.begin(c.ssid, c.wifiPassword);
}
void NetworkManager::begin() {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true); // Match relay: SDK retries without repeatedly tearing down STA from the loop.
    WiFi.hostname(store.config.hostname);
    WiFi.disconnect(false);
    policy.outage(millis());
    if (store.config.configured()) connect(store.config, millis());
    else { diagnostic("[network] No station configuration; no station connection attempted."); startAP(plug::APReason::Unconfigured); }
}
bool NetworkManager::startAP(plug::APReason reason) {
    if (!store.identityValid || !plug::validRecoveryKey(store.recoveryKey)) {
        result = "recovery_key_unavailable";
        diagnostic("[network] Provisioning cannot start: valid recovery identity unavailable; unsecured AP creation refused. Use physical serial bootstrap.");
        return false;
    }
    if (apActive) { policy.open(reason, millis()); return true; }
    char name[32]; snprintf(name, sizeof(name), "MPUW1801-Setup-%06X", ESP.getChipId());
    const IPAddress ip(192,168,4,1);
    WiFi.mode(WIFI_AP_STA);
    if (!WiFi.softAPConfig(ip, ip, IPAddress(255,255,255,0)) || !WiFi.softAP(name)) {
        WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); result = "ap_start_failed";
        diagnostic("[network] Protected AP startup failed; retry through a runtime long press or serial maintenance.");
        // Do not hammer the radio every loop after failure. A manual request can retry.
        policy.open(reason,millis()); policy.close(); return false;
    }
    apActive = true; ++apGeneration; connectedAt=millis(); grace=WiFi.status()==WL_CONNECTED; policy.open(reason, millis());
    diagnostic("[network] Protected setup AP started: open http://192.168.4.1/config; the recovery key is never printed.");
    dns.start(53, "*", ip);
    return true;
}
bool NetworkManager::stopAP() {
    if (!store.config.configured() || busy()) return false;
    dns.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA);
    apActive = false; ++apGeneration; policy.close(); grace = false; return true;
}
void NetworkManager::scheduleRecoveryRestart() {
    recoveryRestartPending=true; recoveryRestartAt=millis();
}
bool NetworkManager::queue(const plug::Config& c) {
    if (busy() || !store.mounted || !store.identityValid || !c.configured() || !plug::validConfig(c)) return false;
    candidate = c; pendingTest = true; queueAt = millis(); grace = false; result = "queued";
    if(!++operationId) ++operationId;
    return true;
}
void NetworkManager::tick(uint32_t now) {
    if (apActive) dns.processNextRequest();
    if(recoveryRestartPending && plug::elapsed(now,recoveryRestartAt)>=1000) {
        recoveryRestartPending=false;
        dns.stop(); WiFi.softAPdisconnect(true); apActive=false; ++apGeneration;
        // Persisted key is now applied to WPA2, after allowing the notice to be sent.
        startAP(plug::APReason::Manual);
    }
    // Return HTTP response before switching networks.
    if (pendingTest && plug::elapsed(now, queueAt) >= 500) {
        pendingTest = false; testing = true; result = "connecting"; connect(candidate, now);
    }
    const bool connected = WiFi.status() == WL_CONNECTED;
    if (connected != wasConnected) {
        if (connected) { connectedAt = now; grace = apActive; }
        else { policy.outage(now); attemptAt = now; grace = false; }
        wasConnected = connected;
    }
    if (testing) {
        if (connected && WiFi.SSID()==candidate.ssid) {
            testing = false;
            const bool restart=strcmp(store.config.hostname,candidate.hostname) || strcmp(store.config.otaHash,candidate.otaHash);
            if (store.save(candidate)) {
                result = restart?"saved_reboot_pending":"saved"; requestReboot=restart;
                connectedAt=millis(); grace=true;
            }
            else { result = "save_failed"; grace = false; if (store.config.configured()) connect(store.config, now); else WiFi.disconnect(false); }
        } else if (plug::elapsed(now, attemptAt) >= candidate.connectTimeout*1000) {
            testing = false; result = "connection_failed"; grace = false;
            if (store.config.configured()) connect(store.config, now); else WiFi.disconnect(false);
        }
    } else if (!pendingTest && !connected && !apActive && store.config.configured() &&
        plug::elapsed(now, attemptAt) >= store.config.connectTimeout*1000) connect(store.config, now);

    if (!connected && !busy() && policy.shouldOpen(store.config, now)) startAP(plug::APReason::Automatic);
    if (apActive && !busy() && !requestReboot) {
        // Radio calls can advance millis(); do not compare an older sample with a newly opened AP timestamp.
        const uint32_t current=millis();
        // Like the relay, leave setup available while offline or after a failed save/test.
        if (connected && grace && strcmp(result,"save_failed") && strcmp(result,"connection_failed") &&
            plug::elapsed(current,connectedAt)>=30000) stopAP();
    }
}
void NetworkManager::afterReset() {
    pendingTest = testing = recoveryRestartPending = false; requestReboot = false; grace = false; result = "reset";
    WiFi.disconnect(false); policy.outage(millis()); startAP(plug::APReason::Unconfigured);
}
const char* NetworkManager::state() const {
    if (testing || pendingTest) return "testing";
    if (WiFi.status() == WL_CONNECTED) return "connected";
    return store.config.configured() ? "reconnecting" : "unconfigured";
}
const char* NetworkManager::provisioning() const {
    if (!apActive) return "inactive";
    switch (policy.reason) {
        case plug::APReason::Unconfigured: return "unconfigured";
        case plug::APReason::Manual: return "manual";
        case plug::APReason::Automatic: return "automatic";
        default: return "inactive";
    }
}
