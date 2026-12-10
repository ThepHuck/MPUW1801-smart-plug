#pragma once
#include <stdint.h>
void deriveConfigPassword(const char* password,const uint8_t salt[16],uint8_t hash[32]);
