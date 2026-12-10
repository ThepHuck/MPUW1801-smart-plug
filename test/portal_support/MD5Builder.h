#pragma once
#include "app.h"
struct MD5Builder {
    void begin() {}
    void add(const String&) {}
    void calculate() {}
    String toString() const { return "fixture-digest"; }
};
