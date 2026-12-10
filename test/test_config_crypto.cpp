#include "config_auth.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include "expected_pbkdf2.h"
int main() {
    uint8_t salt[16],hash[32]; for(unsigned i=0;i<16;++i) salt[i]=i;
    deriveConfigPassword("fixture-password",salt,hash);
    assert(!memcmp(hash,expected,32));
    std::cout<<"Production PBKDF2 matches Python hashlib known-answer fixture\n";
}
