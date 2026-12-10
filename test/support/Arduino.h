#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <algorithm>
#include <cctype>
#include <type_traits>
#define F(text) text
#define HEX 16
#define ARDUINOJSON_ENABLE_ARDUINO_STRING 1
#define ARDUINOJSON_ENABLE_PROGMEM 0
class String {
    std::string value;
public:
    String()=default;
    String(const char* text):value(text?text:"") {}
    String(const char* text,size_t size):value(text,size) {}
    String(const std::string& text):value(text) {}
    String(char c):value(1,c) {}
    template<typename N,typename=std::enable_if_t<std::is_integral_v<N>>> String(N n):value(std::to_string(n)) {}
    String(uint32_t n,int base) { char b[32]; snprintf(b,sizeof(b),base==16?"%x":"%u",n); value=b; }
    const char* c_str() const { return value.c_str(); }
    char* begin() { return value.data(); }
    size_t length() const { return value.size(); }
    char operator[](size_t i) const { return value[i]; }
    bool reserve(size_t n) { value.reserve(n); return true; }
    bool concat(const char* text,size_t n) { value.append(text,n); return true; }
    bool concat(const char* text) { value+=text; return true; }
    void toLowerCase() { for(auto& c:value) c=char(std::tolower(static_cast<unsigned char>(c))); }
    void trim() { const auto a=value.find_first_not_of(" \t\r\n"),b=value.find_last_not_of(" \t\r\n"); value=a==std::string::npos?"":value.substr(a,b-a+1); }
    int indexOf(char c,size_t start=0) const { const auto p=value.find(c,start); return p==std::string::npos?-1:int(p); }
    String substring(size_t first,size_t last=std::string::npos) const { if(first>=value.size()) return {}; return value.substr(first,last==std::string::npos?last:last-first); }
    bool startsWith(const String& text) const { return value.compare(0,text.length(),text.value)==0; }
    bool endsWith(const String& text) const { return value.size()>=text.value.size() && value.compare(value.size()-text.value.size(),text.value.size(),text.value)==0; }
    bool equalsIgnoreCase(const String& text) const { String a=*this,b=text; a.toLowerCase(); b.toLowerCase(); return a.value==b.value; }
    void remove(size_t first) { if(first<value.size()) value.erase(first); }
    void toCharArray(char* out,size_t n) const { if(n) { size_t size=std::min(n-1,value.size()); memcpy(out,value.data(),size); out[size]=0; } }
    String& operator+=(const String& text) { value+=text.value; return *this; }
    String& operator+=(char c) { value+=c; return *this; }
    template<typename N,typename=std::enable_if_t<std::is_integral_v<N>>> String& operator+=(N n) { value+=std::to_string(n); return *this; }
    friend String operator+(String a,const String& b) { a+=b; return a; }
    friend bool operator==(const String& a,const String& b) { return a.value==b.value; }
    friend bool operator!=(const String& a,const String& b) { return !(a==b); }
};
extern uint32_t testMillis;
inline uint32_t millis() { return testMillis; }
struct FakeESP {
    uint32_t next=1;
    uint32_t getChipId() const { return 0x123abc; }
    void random(uint8_t* out,size_t n) { for(size_t i=0;i<n;++i) { next^=next<<13; next^=next>>17; next^=next<<5; out[i]=uint8_t(next); } }
};
extern FakeESP ESP;
struct FakeSerial { int available() const { return 0; } int read() const { return -1; } void println(const char*) {} };
extern FakeSerial Serial;
struct IPAddress {
    IPAddress(int=0,int=0,int=0,int=0) {}
};
