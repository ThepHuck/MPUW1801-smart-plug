#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace plug {
enum class RequestState { Incomplete, Ready, Reject };
// Three 128-character percent-encoded password fields plus browser headers.
constexpr size_t MAX_REQUEST = 4096;
inline bool headerEquals(const uint8_t* text,size_t n,const char* expected) {
    if(n!=strlen(expected)) return false;
    for(size_t i=0;i<n;++i) {
        const uint8_t c=text[i]>='A' && text[i]<='Z' ? text[i]+32:text[i];
        if(c!=uint8_t(expected[i])) return false;
    }
    return true;
}
// Inspect without consuming TCP data. The framework sees a complete, bounded request only.
inline RequestState inspectRequest(const uint8_t* data,size_t n) {
    if(n>MAX_REQUEST) return RequestState::Reject;
    size_t start=0,bodyLength=0;
    bool first=true,hasLength=false;
    for(size_t i=0;i<n;++i) {
        if(data[i]==0 || (data[i]=='\n' && (i==0 || data[i-1]!='\r'))) return RequestState::Reject;
        if(i-start>512) return RequestState::Reject;
        if(data[i]!='\n') continue;
        const size_t length=i-start-1;
        if(!length) {
            if(first) return RequestState::Reject;
            const size_t total=i+1+bodyLength;
            if(total>MAX_REQUEST) return RequestState::Reject;
            return n>=total ? RequestState::Ready:RequestState::Incomplete;
        }
        if(first) {
            if(length<4 || (memcmp(data+start,"GET ",4)!=0 && (length<5 || memcmp(data+start,"POST ",5)!=0))) return RequestState::Reject;
            first=false;
        } else {
            size_t colon=start;
            while(colon<i-1 && data[colon]!=':') ++colon;
            if(colon==i-1) return RequestState::Reject;
            size_t value=colon+1,end=i-1;
            while(value<end && (data[value]==' ' || data[value]=='\t')) ++value;
            while(end>value && (data[end-1]==' ' || data[end-1]=='\t')) --end;
            if(headerEquals(data+start,colon-start,"transfer-encoding")) return RequestState::Reject;
            if(headerEquals(data+start,colon-start,"content-type") && end-value>=10 && headerEquals(data+value,10,"multipart/")) return RequestState::Reject;
            if(headerEquals(data+start,colon-start,"content-length")) {
                if(hasLength || value==end) return RequestState::Reject;
                hasLength=true;
                for(;value<end;++value) {
                    if(data[value]<'0' || data[value]>'9') return RequestState::Reject;
                    bodyLength=bodyLength*10+data[value]-'0';
                    if(bodyLength>1536) return RequestState::Reject;
                }
            }
        }
        start=i+1;
    }
    return n==MAX_REQUEST ? RequestState::Reject:RequestState::Incomplete;
}
}
