#pragma once
#include <stddef.h>
// Iterate the flash table without retaining the database in RAM.
bool nextTimeZone(size_t& position,char (&name)[49],char (&rule)[64]);
bool findTimeZone(const char* selected,char (&rule)[64]);
