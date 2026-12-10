#pragma once
#include <Arduino.h>
#include "core.h"

class ConfigStore {
    bool readConfig(const char* path, plug::Config& out);
    bool unsupportedSchema = false;
    bool atomicWrite(const char* path, const uint8_t* bytes, size_t size);
    bool readIdentity();
    bool writeIdentity(const char* key);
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
    Rotation rotateRecoveryKey(const char* current,const char* replacement,const char* confirmation);
};
