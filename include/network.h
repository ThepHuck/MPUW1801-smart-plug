#pragma once
#include <DNSServer.h>
#include "storage.h"

class NetworkManager {
    ConfigStore& store;
    DNSServer dns;
    plug::RecoveryPolicy policy;
    plug::Config candidate;
    bool wasConnected = false, everAttempted = false, pendingTest = false, testing = false;
    bool grace = false;
    bool recoveryRestartPending = false;
    uint32_t recoveryRestartAt = 0;
    uint32_t attemptAt = 0, queueAt = 0, connectedAt = 0;
    void connect(const plug::Config& c, uint32_t now);
public:
    explicit NetworkManager(ConfigStore& s) : store(s) {}
    bool apActive = false, requestReboot = false;
    uint32_t reconnections = 0;
    uint32_t apGeneration = 0;
    uint32_t operationId = 0;
    const char* result = "idle";
    void begin();
    void tick(uint32_t now);
    bool startAP(plug::APReason reason);
    bool stopAP();
    bool queue(const plug::Config& c);
    bool busy() const { return pendingTest || testing || recoveryRestartPending; }
    void scheduleRecoveryRestart();
    const char* state() const;
    const char* provisioning() const;
    void afterReset();
};
