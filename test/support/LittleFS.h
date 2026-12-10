#pragma once
#include "Arduino.h"
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <stdexcept>

struct PowerLoss : std::runtime_error { PowerLoss():std::runtime_error("simulated power loss"){} };
struct FakeDisk {
    std::map<std::string,std::vector<uint8_t>> files;
    bool formatted = false, failWrites = false;
    int cut = -1, operations = 0, formats = 0;
    void checkpoint() { if (operations++ == cut) throw PowerLoss(); }
};
extern FakeDisk disk;
class File {
    std::string path;
    bool valid = false;
    size_t position = 0;
public:
    File() = default;
    File(const char* p,bool v):path(p),valid(v){}
    explicit operator bool() const { return valid; }
    size_t size() const { return valid ? disk.files.at(path).size():0; }
    size_t write(const uint8_t* bytes,size_t n) {
        disk.checkpoint();
        if (disk.failWrites) return 0;
        auto& data=disk.files.at(path); data.assign(bytes,bytes+n);
        disk.checkpoint(); return n;
    }
    int read() { auto& data=disk.files.at(path); return position<data.size()?data[position++]:-1; }
    size_t read(uint8_t* bytes,size_t n) {
        size_t count=0; while(count<n && position<size()) bytes[count++]=uint8_t(read()); return count;
    }
    void flush() { disk.checkpoint(); }
    void close() { valid=false; }
};
struct LittleFSConfig { bool autoFormat; explicit LittleFSConfig(bool enabled):autoFormat(enabled){} };
struct FakeLittleFS {
    bool autoFormat=true;
    void setConfig(LittleFSConfig c) { autoFormat=c.autoFormat; }
    bool begin() { if(!disk.formatted && autoFormat) return format(); return disk.formatted; }
    void end() {}
    bool format() { disk.checkpoint(); disk.files.clear(); ++disk.formats; disk.formatted=true; disk.checkpoint(); return true; }
    bool exists(const char* p) const { return disk.formatted && disk.files.count(p); }
    File open(const char* p,const char* mode) {
        if (!disk.formatted) return File();
        if (*mode=='w') { disk.checkpoint(); disk.files[p].clear(); disk.checkpoint(); return File(p,true); }
        return File(p,exists(p));
    }
    bool rename(const char* from,const char* to) {
        disk.checkpoint();
        if (disk.failWrites || !exists(from)) return false;
        disk.files[to]=disk.files.at(from); disk.files.erase(from); disk.checkpoint(); return true;
    }
    bool remove(const char* p) { disk.checkpoint(); bool result=disk.files.erase(p); disk.checkpoint(); return result; }
};
extern FakeLittleFS LittleFS;
