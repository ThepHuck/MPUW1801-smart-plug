#pragma once
#include <Arduino.h>
#include "core.h"
#include "power_policy.h"
#include "schedule_policy.h"
#include "api_key_storage.h"

class ConfigStore {
    bool readConfig(const char* path, plug::Config& out);
    bool unsupportedSchema = false;
    bool atomicWrite(const char* path, const uint8_t* bytes, size_t size);
    bool readIdentity();
    bool writeIdentity(const char* key);
    bool clearSchedules();
    bool clearApiKeys();
public:
    enum class Rotation { Saved, Unchanged, Unauthorized, Invalid, Mismatch, Unavailable, Failed };
    plug::Config config;
    char recoveryKey[64] = {};
    bool mounted = false, identityValid = false, loaded = false, backupUsed = false;
    const char* health = "unmounted";
    bool begin();
    bool pristine() const;
    bool initialize(const char* key, bool forceFormat);
    bool save(const plug::Config& candidate);
    bool reset();
    bool resetPending() const;
    int loadApiKeyStorage(StoredApiKeys& keys);
    bool saveApiKeyStorage(const StoredApiKeys& keys);
    int loadSchedules(plug::ScheduleSettings& settings);
    bool saveSchedules(const plug::ScheduleSettings& settings);
    // 0 absent (safe defaults), 1 valid (reset marker forces OFF), -1 unavailable/corrupt.
    int loadPowerSettings(plug::PowerSettings& settings);
    bool savePowerSettings(const plug::PowerSettings& settings);
    // 0 absent, 1 valid, -1 invalid/unavailable. An invalid record never enables first-use setup.
    int loadWebAuth(uint8_t salt[16],uint8_t hash[32]);
    // Replacement requires a valid existing record; caller authorizes the change.
    bool saveWebAuth(const uint8_t salt[16],const uint8_t hash[32],bool replaceExisting=false);
    Rotation rotateRecoveryKey(const char* current,const char* replacement,const char* confirmation);
};
