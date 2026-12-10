#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace plug {
constexpr uint16_t SCHEMA = 2;
constexpr uint8_t IDENTITY_SCHEMA = 1;
constexpr uint32_t DEBOUNCE_MS = 50, CONFIG_MS = 5000, RESET_MS = 15000;
inline uint32_t elapsed(uint32_t now, uint32_t then) { return now - then; }

struct Config {
    char ssid[33] = {};
    char wifiPassword[65] = {};
    char hostname[64] = "mpuw1801";
    char otaHash[33] = {};
    uint32_t connectTimeout = 30; // seconds
    uint32_t apLifetime = 600;    // configured devices, seconds
    bool automaticAP = true;
    char displayName[65] = "MPUW1801";
    uint32_t startupDelaySeconds = 60;
    bool configured() const { return ssid[0] != 0; }
};
inline bool bounded(const char* s, size_t n) { return memchr(s, 0, n) != nullptr; }
inline bool printable(const char* s) {
    for (; *s; ++s) if (uint8_t(*s) < 32 || uint8_t(*s) > 126) return false;
    return true;
}
inline bool hex(const char* s, size_t length, bool allowUpper=false) {
    if (strlen(s) != length) return false;
    for (; *s; ++s) if (!((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (allowUpper && *s >= 'A' && *s <= 'F'))) return false;
    return true;
}
inline bool validHostname(const char* s) {
    const size_t n = strlen(s);
    if (!n || n > 63 || s[0] == '-' || s[n-1] == '-') return false;
    for (; *s; ++s) if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '-')) return false;
    return true;
}
inline bool validDisplayName(const char* s) {
    const size_t n=strlen(s);
    if(!n || n>64) return false;
    for(size_t i=0;i<n;++i) if(uint8_t(s[i])<32 || uint8_t(s[i])==127) return false;
    return true;
}
constexpr bool validRecoveryKey(const char* s) {
    size_t n=0;
    for(;s[n];++n) if(n>=63 || uint8_t(s[n])<32 || uint8_t(s[n])>126) return false;
    if(n<12) return false;
    const char* example="REPLACE_WITH_PRIVATE_RANDOM_KEY";
    size_t i=0;
    while(s[i] && example[i] && s[i]==example[i]) ++i;
    return s[i]!=example[i];
}
inline bool secretEqual(const char* first,const char* second) {
    const size_t a=strlen(first),b=strlen(second);
    uint32_t difference=uint32_t(a^b);
    for(size_t i=0;i<63;++i) difference|=uint8_t(i<a?first[i]:0)^uint8_t(i<b?second[i]:0);
    return difference==0;
}
inline bool validConfig(const Config& c) {
    if (!bounded(c.ssid, sizeof(c.ssid)) || !bounded(c.wifiPassword, sizeof(c.wifiPassword)) ||
        !bounded(c.hostname, sizeof(c.hostname)) || !bounded(c.otaHash, sizeof(c.otaHash)) || !bounded(c.displayName,sizeof(c.displayName))) return false;
    if (!validHostname(c.hostname) || c.connectTimeout < 5 || c.connectTimeout > 300 ||
        c.apLifetime < 60 || c.apLifetime > 3600 || !validDisplayName(c.displayName) ||
        c.startupDelaySeconds<1 || c.startupDelaySeconds>4294967) return false;
    if (c.otaHash[0] && !hex(c.otaHash, 32)) return false;
    const size_t n = strlen(c.wifiPassword);
    if (!c.configured()) return n == 0;
    return n == 0 || (n >= 8 && n <= 63 && printable(c.wifiPassword)) || hex(c.wifiPassword, 64, true);
}
inline bool validField(const char* bytes, size_t length, size_t limit, bool allowEmpty=true) {
    return (allowEmpty || length>0) && length<=limit && memchr(bytes,0,length)==nullptr;
}
inline uint32_t checksum(const uint8_t* bytes, size_t n) {
    uint32_t crc = 0xffffffff;
    for (size_t i = 0; i < n; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1)));
    }
    return ~crc;
}
inline void put32(uint8_t* out, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) out[i] = uint8_t(v >> (8*i));
}
inline uint32_t get32(const uint8_t* in) {
    uint32_t v = 0; for (unsigned i = 0; i < 4; ++i) v |= uint32_t(in[i]) << (8*i); return v;
}
constexpr size_t LEGACY_CONFIG_SIZE = 4 + 33 + 65 + 64 + 33 + 4 + 4 + 1 + 4;
constexpr size_t CONFIG_SIZE = LEGACY_CONFIG_SIZE+65+4;
inline bool encodeConfig(const Config& c, uint8_t* out) {
    if (!validConfig(c)) return false;
    memset(out, 0, CONFIG_SIZE);
    out[0] = 'M'; out[1] = 'P'; out[2] = SCHEMA; out[3] = 0;
    size_t pos = 4;
    const char* fields[] = {c.ssid, c.wifiPassword, c.hostname, c.otaHash};
    const size_t sizes[] = {33,65,64,33};
    for (unsigned i = 0; i < 4; ++i) { memcpy(out+pos, fields[i], strlen(fields[i])); pos += sizes[i]; }
    put32(out+pos, c.connectTimeout); pos += 4;
    put32(out+pos, c.apLifetime); pos += 4;
    out[pos++] = c.automaticAP ? 1 : 0;
    memcpy(out+pos,c.displayName,strlen(c.displayName)); pos+=65;
    put32(out+pos,c.startupDelaySeconds); pos+=4;
    put32(out+pos, checksum(out, pos));
    return true;
}
inline bool decodeConfig(const uint8_t* in, size_t n, Config& result) {
    if (!((n==CONFIG_SIZE && in[2]==SCHEMA) || (n==LEGACY_CONFIG_SIZE && in[2]==1)) || in[0] != 'M' || in[1] != 'P' || in[3] != 0 ||
        get32(in+n-4) != checksum(in, n-4)) return false;
    Config c;
    size_t pos = 4;
    char* fields[] = {c.ssid, c.wifiPassword, c.hostname, c.otaHash};
    const size_t sizes[] = {33,65,64,33};
    for (unsigned i = 0; i < 4; ++i) { memcpy(fields[i], in+pos, sizes[i]); pos += sizes[i]; }
    c.connectTimeout = get32(in+pos); pos += 4;
    c.apLifetime = get32(in+pos); pos += 4;
    if (in[pos] > 1) return false;
    c.automaticAP = in[pos++] != 0;
    if(in[2]==SCHEMA) { memcpy(c.displayName,in+pos,65); pos+=65; c.startupDelaySeconds=get32(in+pos); }
    if (!validConfig(c)) return false;
    result = c; return true;
}

enum class ButtonEvent { None, Toggle, Configure, ResetArmed, Reset };
class Button {
    bool rawHigh = true, stableHigh = true, armed = false, held = false, longSent = false, resetSent = false;
    uint32_t changedAt = 0, pressedAt = 0;
public:
    void begin(bool high, uint32_t now) {
        rawHigh = stableHigh = high; changedAt = now; armed = false;
        held = longSent = resetSent = false;
    }
    bool released(uint32_t now) const { return rawHigh && stableHigh && elapsed(now, changedAt) >= DEBOUNCE_MS; }
    bool resetArmed() const { return resetSent; }
    ButtonEvent tick(bool high, uint32_t now) {
        if (high != rawHigh) { rawHigh = high; changedAt = now; }
        if (!armed) {
            if (elapsed(now, changedAt) >= DEBOUNCE_MS) stableHigh = rawHigh;
            if (released(now)) armed = true;
            return ButtonEvent::None;
        }
        if (rawHigh != stableHigh && elapsed(now, changedAt) >= DEBOUNCE_MS) {
            stableHigh = rawHigh;
            if (!stableHigh) { held = true; longSent = resetSent = false; pressedAt = changedAt; }
            else if (held) {
                held = false;
                const uint32_t duration = elapsed(changedAt, pressedAt);
                if (duration >= RESET_MS) return ButtonEvent::Reset;
                if (duration >= CONFIG_MS) { if (!longSent) return ButtonEvent::Configure; }
                else return ButtonEvent::Toggle;
            }
        }
        // Use the physical release edge for durations; debounce must not turn a 4.99s hold into a long press.
        if (held && !rawHigh) {
            const uint32_t duration = elapsed(now, pressedAt);
            if (duration >= RESET_MS && !resetSent) { resetSent = true; return ButtonEvent::ResetArmed; }
            if (duration >= CONFIG_MS && !longSent) { longSent = true; return ButtonEvent::Configure; }
        }
        return ButtonEvent::None;
    }
};

enum class APReason { None, Unconfigured, Automatic, Manual };
class RecoveryPolicy {
    uint32_t openedAt = 0, outageAt = 0;
    bool usedAutomatic = false;
public:
    APReason reason = APReason::None;
    void outage(uint32_t now) { outageAt = now; usedAutomatic = false; }
    void open(APReason why, uint32_t now) {
        reason = why; openedAt = now;
        if (why == APReason::Automatic || why == APReason::Manual) usedAutomatic = true;
    }
    void close() { reason = APReason::None; }
    bool shouldOpen(const Config& c, uint32_t now) const {
        return reason == APReason::None && c.configured() && c.automaticAP && !usedAutomatic &&
            elapsed(now, outageAt) >= c.connectTimeout*1000;
    }
    bool expired(const Config& c, uint32_t now) const {
        return c.configured() && reason != APReason::None && reason != APReason::Unconfigured &&
            elapsed(now, openedAt) >= c.apLifetime*1000;
    }
};
inline bool maySeed(bool mounted, bool identityPresent, bool anyConfigPresent, bool resetPresent) {
    return mounted && !identityPresent && !anyConfigPresent && !resetPresent;
}
inline bool migrationConfig(const char* ssid, const char* password, const char* otaHash, Config& out) {
    if (!ssid[0] || strlen(ssid)>32 || strlen(password)>64 || !hex(otaHash,32)) return false;
    Config candidate;
    memcpy(candidate.ssid,ssid,strlen(ssid)); memcpy(candidate.wifiPassword,password,strlen(password));
    memcpy(candidate.otaHash,otaHash,32);
    if (!validConfig(candidate)) return false;
    out=candidate; return true;
}
} // namespace plug
