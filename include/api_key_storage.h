#pragma once
#include "core.h"
#include "api_key_policy.h"
struct StoredApiKey {
    char id[17]={},label[33]={};
    uint8_t digest[32]={};
    uint64_t createdAt=0,expiresAt=0;
    char expirationDate[11]={},expirationZone[49]={};
    ApiKeyExpiration mode=ApiKeyExpiration::None;
    uint8_t expired=0;
};
struct StoredApiKeys { StoredApiKey entries[MAX_API_KEYS]; };
constexpr size_t API_KEY_RECORD_SIZE=808;
inline void keyPut64(uint8_t* p,uint64_t v) { for(unsigned i=0;i<8;++i) p[i]=uint8_t(v>>(8*i)); }
inline uint64_t keyGet64(const uint8_t* p) { uint64_t v=0; for(unsigned i=0;i<8;++i) v|=uint64_t(p[i])<<(8*i); return v; }
inline bool validStoredKey(const StoredApiKey& e) {
    if(!e.id[0]) return true;
    if(!plug::bounded(e.id,sizeof(e.id)) || !plug::hex(e.id,16) || !plug::bounded(e.label,sizeof(e.label)) || !e.label[0] ||
       !plug::bounded(e.expirationDate,sizeof(e.expirationDate)) || !plug::bounded(e.expirationZone,sizeof(e.expirationZone)) ||
       unsigned(e.mode)>2 || e.expired>1 || (e.mode==ApiKeyExpiration::None ? e.expiresAt!=0 : e.expiresAt==0)) return false;
    for(const char* p=e.label;*p;++p) if(uint8_t(*p)<32 || *p==127) return false;
    int year,month,day;
    return e.mode!=ApiKeyExpiration::Date || (strlen(e.expirationDate)==10 && parseApiDate(e.expirationDate,year,month,day) && e.expirationZone[0]);
}
inline bool encodeApiKeys(const StoredApiKeys& s,uint8_t* out) {
    memset(out,0,API_KEY_RECORD_SIZE); memcpy(out,"AK01",4);
    for(unsigned i=0;i<MAX_API_KEYS;++i) {
        const auto& e=s.entries[i]; if(!validStoredKey(e)) return false;
        for(unsigned j=0;j<i;++j) if(e.id[0] && !strcmp(e.id,s.entries[j].id)) return false;
        if(!e.id[0]) continue;
        uint8_t* p=out+4+160*i;
        memcpy(p,e.id,17); memcpy(p+17,e.label,33); memcpy(p+50,e.digest,32);
        keyPut64(p+82,e.createdAt); keyPut64(p+90,e.expiresAt);
        memcpy(p+98,e.expirationDate,11); memcpy(p+109,e.expirationZone,49); p[158]=uint8_t(e.mode); p[159]=e.expired;
    }
    plug::put32(out+804,plug::checksum(out,804)); return true;
}
inline bool decodeApiKeys(const uint8_t* in,size_t n,StoredApiKeys& s) {
    if(n!=API_KEY_RECORD_SIZE || memcmp(in,"AK01",4) || plug::get32(in+804)!=plug::checksum(in,804)) return false;
    StoredApiKeys candidate;
    for(unsigned i=0;i<MAX_API_KEYS;++i) {
        const uint8_t* p=in+4+160*i; auto& e=candidate.entries[i];
        memcpy(e.id,p,17); memcpy(e.label,p+17,33); memcpy(e.digest,p+50,32);
        e.createdAt=keyGet64(p+82); e.expiresAt=keyGet64(p+90);
        memcpy(e.expirationDate,p+98,11); memcpy(e.expirationZone,p+109,49); e.mode=ApiKeyExpiration(p[158]); e.expired=p[159];
        if(!validStoredKey(e)) return false;
        for(unsigned j=0;j<i;++j) if(e.id[0] && !strcmp(e.id,candidate.entries[j].id)) return false;
    }
    s=candidate; return true;
}
