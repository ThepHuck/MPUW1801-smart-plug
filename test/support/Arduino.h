#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
extern uint32_t testMillis;
inline uint32_t millis() { return testMillis; }
struct FakeESP { uint32_t getChipId() const { return 0x123abc; } };
extern FakeESP ESP;
struct IPAddress {
    IPAddress(int=0,int=0,int=0,int=0) {}
};
