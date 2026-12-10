#pragma once
#include "core.h"

namespace plug {
constexpr uint32_t PORTAL_SESSION_MS=600000;
struct PortalSession {
    char token[33]={},csrf[33]={};
    uint32_t issued=0,generation=0;
};
class PortalSessions {
    PortalSession sessions[2];
    unsigned next=0;
    bool attemptMade=false;
    uint32_t attemptAt=0;
public:
    bool attempt(uint32_t now) {
        if(attemptMade && elapsed(now,attemptAt)<1000) return false;
        attemptMade=true; attemptAt=now; return true;
    }
    PortalSession* find(const char* token,bool apInterface,bool apActive,uint32_t generation,uint32_t now) {
        if(!apInterface || !apActive || !hex(token,32)) return nullptr;
        for(auto& session:sessions) if(session.token[0] && session.generation==generation &&
            elapsed(now,session.issued)<PORTAL_SESSION_MS && secretEqual(token,session.token)) return &session;
        return nullptr;
    }
    void issue(const char* token,const char* csrf,uint32_t generation,uint32_t now) {
        if(!hex(token,32) || !hex(csrf,32)) return;
        auto& session=sessions[next++%2];
        strcpy(session.token,token); strcpy(session.csrf,csrf); session.generation=generation; session.issued=now;
    }
    void clear() { for(auto& session:sessions) session=PortalSession(); }
    void remove(const char* token) { for(auto& session:sessions) if(secretEqual(token,session.token)) session=PortalSession(); }
};
// Parse one host-only cookie. Duplicate or malformed session cookies are rejected.
inline bool sessionCookie(const char* header,char (&out)[33],const char* name="mpuw_session") {
    out[0]=0; bool found=false;
    if(strlen(header)>512) return false;
    const char* p=header;
    while(*p) {
        while(*p==' ' || *p==';') ++p;
        const char* end=strchr(p,';'); if(!end) end=p+strlen(p);
        const char* equal=static_cast<const char*>(memchr(p,'=',end-p));
        if(equal && size_t(equal-p)==strlen(name) && !memcmp(p,name,strlen(name))) {
            if(found || end-equal-1!=32) return false;
            memcpy(out,equal+1,32); out[32]=0; if(!hex(out,32)) { out[0]=0; return false; } found=true;
        }
        p=*end?end+1:end;
    }
    return found;
}
inline bool captiveProbe(const char* path) {
    const char* paths[]={"/hotspot-detect.html","/library/test/success.html","/generate_204","/gen_204",
        "/connecttest.txt","/ncsi.txt","/redirect","/canonical.html","/success.txt"};
    for(const auto* probe:paths) if(!strcmp(path,probe)) return true;
    return false;
}
}
