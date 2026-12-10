#include "storage.h"
#include "diagnostics.h"
#include <LittleFS.h>

namespace {
constexpr size_t IDENTITY_SIZE = 72;
const char* CURRENT = "/config.dat";
const char* BACKUP = "/config.bak";
const char* IDENTITY = "/identity.dat";
const char* RESET = "/reset.flag";
// Storage transactions are serialized (including /write.tmp). Keep the largest
// encoded record off ESP8266's 4 KiB continuation stack, even in API callbacks.
uint8_t keyBytes[API_KEY_RECORD_SIZE];
}
bool ConfigStore::resetPending() const { return mounted && LittleFS.exists(RESET); }
int ConfigStore::loadApiKeyStorage(StoredApiKeys& keys) {
    keys=StoredApiKeys();
    if(!mounted || !identityValid) return -1;
    if(resetPending() || !LittleFS.exists("/api-keys.dat")) return 0;
    File file=LittleFS.open("/api-keys.dat","r");
    return file && file.size()==sizeof(keyBytes) && file.read(keyBytes,sizeof(keyBytes))==sizeof(keyBytes) && decodeApiKeys(keyBytes,sizeof(keyBytes),keys)?1:-1;
}
bool ConfigStore::saveApiKeyStorage(const StoredApiKeys& keys) {
    if(!mounted || !identityValid || resetPending()) return false;
    return encodeApiKeys(keys,keyBytes) && atomicWrite("/api-keys.dat",keyBytes,sizeof(keyBytes));
}
bool ConfigStore::clearApiKeys() {
    memset(keyBytes,0,sizeof(keyBytes)); memcpy(keyBytes,"AK01",4); plug::put32(keyBytes+804,plug::checksum(keyBytes,804));
    return atomicWrite("/api-keys.dat",keyBytes,sizeof(keyBytes));
}
int ConfigStore::loadSchedules(plug::ScheduleSettings& settings) {
    settings=plug::ScheduleSettings();
    if(!mounted || !identityValid) return -1;
    if(LittleFS.exists(RESET) || !LittleFS.exists("/schedules.dat")) return 0;
    File file=LittleFS.open("/schedules.dat","r"); uint8_t bytes[plug::SCHEDULE_RECORD_SIZE];
    if(!file || file.size()!=sizeof(bytes) || file.read(bytes,sizeof(bytes))!=sizeof(bytes) || !plug::decodeSchedules(bytes,sizeof(bytes),settings)) return -1;
    return 1;
}
bool ConfigStore::saveSchedules(const plug::ScheduleSettings& settings) {
    if(!mounted || !identityValid || LittleFS.exists(RESET)) return false;
    uint8_t bytes[plug::SCHEDULE_RECORD_SIZE];
    return plug::encodeSchedules(settings,bytes) && atomicWrite("/schedules.dat",bytes,sizeof(bytes));
}
bool ConfigStore::clearSchedules() {
    plug::ScheduleSettings empty; uint8_t bytes[plug::SCHEDULE_RECORD_SIZE];
    return plug::encodeSchedules(empty,bytes) && atomicWrite("/schedules.dat",bytes,sizeof(bytes));
}
int ConfigStore::loadPowerSettings(plug::PowerSettings& settings) {
    settings=plug::PowerSettings();
    if(!mounted || !identityValid) return -1;
    if(!LittleFS.exists("/power.dat")) return 0;
    File file=LittleFS.open("/power.dat","r"); uint8_t bytes[13];
    if(!file || file.size()!=sizeof(bytes) || file.read(bytes,sizeof(bytes))!=sizeof(bytes) ||
        memcmp(bytes,"PD01",4) || bytes[8]>1 || plug::get32(bytes+9)!=plug::checksum(bytes,9)) return -1;
    plug::PowerSettings candidate; candidate.delaySeconds=plug::get32(bytes+4); candidate.lastOn=bytes[8]!=0;
    if(!plug::validPowerSettings(candidate)) return -1;
    // A reset always suppresses ON, including after an interrupted deletion.
    // Delay edits made during provisioning remain useful after Wi-Fi is saved.
    if(LittleFS.exists(RESET)) candidate.lastOn=false;
    settings=candidate; return 1;
}
bool ConfigStore::savePowerSettings(const plug::PowerSettings& settings) {
    if(!mounted || !identityValid || !plug::validPowerSettings(settings)) return false;
    plug::PowerSettings previous;
    if(!LittleFS.exists(RESET) && loadPowerSettings(previous)==1 && previous.delaySeconds==settings.delaySeconds && previous.lastOn==settings.lastOn) return true;
    uint8_t bytes[13]={'P','D','0','1'};
    plug::put32(bytes+4,settings.delaySeconds); bytes[8]=settings.lastOn?1:0;
    plug::put32(bytes+9,plug::checksum(bytes,9)); return atomicWrite("/power.dat",bytes,sizeof(bytes));
}
int ConfigStore::loadWebAuth(uint8_t salt[16],uint8_t hash[32]) {
    if(!mounted) return -1;
    if(!LittleFS.exists("/web-auth.dat")) return 0;
    File file=LittleFS.open("/web-auth.dat","r"); uint8_t bytes[56];
    if(!file || file.size()!=56 || file.read(bytes,56)!=56 || memcmp(bytes,"WA01",4) || plug::get32(bytes+52)!=plug::checksum(bytes,52)) return -1;
    memcpy(salt,bytes+4,16); memcpy(hash,bytes+20,32); return 1;
}
bool ConfigStore::saveWebAuth(const uint8_t salt[16],const uint8_t hash[32],bool replaceExisting) {
    if(!mounted || !identityValid) return false;
    if(replaceExisting) {
        uint8_t oldSalt[16],oldHash[32];
        if(loadWebAuth(oldSalt,oldHash)!=1) return false;
    } else if(LittleFS.exists("/web-auth.dat")) return false;
    uint8_t bytes[56]={'W','A','0','1'}; memcpy(bytes+4,salt,16); memcpy(bytes+20,hash,32);
    plug::put32(bytes+52,plug::checksum(bytes,52)); return atomicWrite("/web-auth.dat",bytes,56);
}
bool ConfigStore::atomicWrite(const char* path, const uint8_t* bytes, size_t size) {
    File file = LittleFS.open("/write.tmp", "w");
    if (!file) return false;
    const bool written = file.write(bytes, size) == size;
    file.flush(); file.close();
    if (!written) return false;
    file = LittleFS.open("/write.tmp", "r");
    if (!file || file.size() != size) return false;
    // Read back without allocating another record on the heap.
    for (size_t i = 0; i < size; ++i) if (file.read() != bytes[i]) { file.close(); return false; }
    file.close();
    return LittleFS.rename("/write.tmp", path);
}
bool ConfigStore::readConfig(const char* path, plug::Config& out) {
    File file = LittleFS.open(path, "r");
    if (file && file.size()>=4) {
        uint8_t header[4];
        if (file.read(header,4)==4 && header[0]=='M' && header[1]=='P' && ((header[2]!=plug::SCHEMA && header[2]!=1) || header[3]!=0)) {
            unsupportedSchema=true; return false;
        }
        file.close(); file=LittleFS.open(path,"r");
    }
    if (!file || (file.size() != plug::CONFIG_SIZE && file.size()!=plug::LEGACY_CONFIG_SIZE)) return false;
    uint8_t bytes[plug::CONFIG_SIZE];
    const size_t size=file.size();
    if(size_t(file.read(bytes,size))!=size || !plug::decodeConfig(bytes,size,out)) return false;
    if(bytes[2]==1) { plug::PowerSettings p; if(loadPowerSettings(p)==1) out.startupDelaySeconds=p.delaySeconds; }
    return true;
}
bool ConfigStore::readIdentity() {
    File file = LittleFS.open(IDENTITY, "r");
    uint8_t bytes[IDENTITY_SIZE];
    if (!file || file.size() != sizeof(bytes) || file.read(bytes, sizeof(bytes)) != sizeof(bytes) ||
        bytes[0] != 'I' || bytes[1] != 'D' || bytes[2] != plug::IDENTITY_SCHEMA || bytes[3] != 0 ||
        plug::get32(bytes+68) != plug::checksum(bytes, 68) || !memchr(bytes+4, 0, 64)) return false;
    if (!plug::validRecoveryKey(reinterpret_cast<char*>(bytes+4))) return false;
    memcpy(recoveryKey, bytes+4, 64); return true;
}
bool ConfigStore::begin() {
    diagnostic("[storage] Mounting LittleFS with automatic formatting DISABLED.");
    LittleFS.setConfig(LittleFSConfig(false)); // Never format on mount failure.
    mounted = LittleFS.begin();
    config = plug::Config(); loaded = identityValid = backupUsed = unsupportedSchema = false;
    memset(recoveryKey, 0, sizeof(recoveryKey));
    if (!mounted) {
        health = "mount_failed";
        diagnostic("[storage] Mount failed: partition may be erased or damaged; no format was attempted. Explicit initialization is required.");
        return false;
    }
    identityValid = readIdentity();
    if (!identityValid) { health = "identity_missing_or_invalid"; return false; }
    // Marker presence is deliberately fail-safe even if its contents are damaged.
    if (LittleFS.exists(RESET)) { plug::PowerSettings p; if(loadPowerSettings(p)==1) config.startupDelaySeconds=p.delaySeconds; health = "reset"; loaded = true; return true; }
    if (readConfig(CURRENT, config)) { loaded = true; health = "ok"; return true; }
    if (unsupportedSchema) { health="schema_unsupported"; return false; }
    if (readConfig(BACKUP, config)) { loaded = backupUsed = true; health = "backup_recovered"; return true; }
    health = unsupportedSchema ? "schema_unsupported" : (LittleFS.exists(CURRENT) || LittleFS.exists(BACKUP) ? "config_invalid" : "config_missing");
    return false;
}
bool ConfigStore::pristine() const {
    return plug::maySeed(mounted, LittleFS.exists(IDENTITY),
        LittleFS.exists(CURRENT) || LittleFS.exists(BACKUP), LittleFS.exists(RESET));
}
bool ConfigStore::writeIdentity(const char* key) {
    uint8_t bytes[IDENTITY_SIZE] = {'I','D',plug::IDENTITY_SCHEMA,0};
    memcpy(bytes+4,key,strlen(key));
    plug::put32(bytes+68,plug::checksum(bytes,68));
    if(!atomicWrite(IDENTITY,bytes,sizeof(bytes))) return false;
    memcpy(recoveryKey,bytes+4,sizeof(recoveryKey)); identityValid=true;
    return true;
}
ConfigStore::Rotation ConfigStore::rotateRecoveryKey(const char* current,const char* replacement,const char* confirmation) {
    if(!mounted || !identityValid) return Rotation::Unavailable;
    if(!plug::secretEqual(current,recoveryKey)) return Rotation::Unauthorized;
    if(!plug::validRecoveryKey(replacement)) return Rotation::Invalid;
    if(strcmp(replacement,confirmation)) return Rotation::Mismatch;
    if(plug::secretEqual(replacement,recoveryKey)) return Rotation::Unchanged;
    if(!writeIdentity(replacement)) {
        diagnostic("[storage] Recovery password save failed; existing identity retained.");
        return Rotation::Failed;
    }
    // Only identity is replaced. Wi-Fi/OTA config and reset markers are untouched.
    return Rotation::Saved;
}
bool ConfigStore::initialize(const char* key, bool forceFormat) {
    if (!plug::validRecoveryKey(key)) { diagnostic("[storage] Initialization refused: recovery key does not satisfy policy."); return false; }
    if (forceFormat) {
        diagnostic("[storage] Explicit initialization: formatting the LittleFS partition only.");
        LittleFS.end(); mounted = false;
        if (!LittleFS.format() || !LittleFS.begin()) { health = "format_failed"; diagnostic("[storage] Explicit format or remount failed; use local serial recovery."); return false; }
        mounted = true;
        diagnostic("[storage] Explicit format and remount succeeded.");
    } else if (!pristine()) { diagnostic("[storage] Initialization refused: existing data or an unmounted filesystem is protected."); return false; }
    if (!writeIdentity(key)) { health = "write_failed"; return false; }
    // Identity is also the migration latch. An interrupted seed is recovered via the portal, never reimported.
    config = plug::Config(); loaded=false; health="initialized";
    const bool saved=save(config);
    if(saved) diagnostic("[storage] Recovery identity and initial configuration persisted.");
    else diagnostic("[storage] Identity/configuration write failed; recover through protected setup or serial maintenance.");
    return saved;
}
bool ConfigStore::save(const plug::Config& candidate) {
    if (!mounted || !identityValid) return false;
    uint8_t bytes[plug::CONFIG_SIZE];
    if (!plug::encodeConfig(candidate, bytes)) return false;
    uint8_t existing[plug::CONFIG_SIZE];
    if (loaded && !strcmp(health,"ok") && !LittleFS.exists(RESET) &&
        plug::encodeConfig(config,existing) && !memcmp(bytes,existing,sizeof(bytes))) return true;
    // While resetting, the marker remains authoritative until both records are replaced.
    // During an ordinary save, failure before rename preserves the existing primary.
    if (!atomicWrite(BACKUP, bytes, sizeof(bytes)) || !atomicWrite(CURRENT, bytes, sizeof(bytes))) {
        health = "write_failed"; return false;
    }
    // Commit the reset's OFF state before releasing the marker; retain any delay
    // explicitly configured during provisioning. Failed/corrupt reads use defaults.
    if (LittleFS.exists(RESET)) {
        plug::PowerSettings resetPower; loadPowerSettings(resetPower); resetPower.lastOn=false; resetPower.delaySeconds=candidate.startupDelaySeconds;
        if(!savePowerSettings(resetPower) || !clearSchedules() || !clearApiKeys() || !LittleFS.remove(RESET)) { health = "reset_marker_remove_failed"; return false; }
    }
    config = candidate; loaded = true; backupUsed = false; health = "ok"; return true;
}
bool ConfigStore::reset() {
    if (!mounted || !identityValid) return false;
    const uint8_t marker[] = {'R','S','T',1};
    if (!atomicWrite(RESET, marker, sizeof(marker))) { health = "reset_write_failed"; return false; }
    config = plug::Config(); loaded = true; health = "reset";
    // Do not remove the marker here, even if old records cannot be deleted.
    LittleFS.remove(CURRENT); LittleFS.remove(BACKUP); LittleFS.remove("/power.dat"); LittleFS.remove("/schedules.dat"); LittleFS.remove("/api-keys.dat");
    return true;
}
