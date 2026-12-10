#include "config_auth.h"
#include <bearssl/bearssl_hmac.h>
#include <string.h>
#ifdef ARDUINO
#include <Arduino.h>
#endif

// PBKDF2-HMAC-SHA256, 10,000 rounds, one 32-byte block.
void deriveConfigPassword(const char* password,const uint8_t salt[16],uint8_t hash[32]) {
    br_hmac_key_context key;
    br_hmac_key_init(&key,&br_sha256_vtable,password,strlen(password));
    br_hmac_context context;
    uint8_t u[32],next[32];
    const uint8_t block[]={0,0,0,1};
    br_hmac_init(&context,&key,0); br_hmac_update(&context,salt,16); br_hmac_update(&context,block,4); br_hmac_out(&context,u);
    memcpy(hash,u,32);
    for(unsigned round=1;round<10000;++round) {
        br_hmac_init(&context,&key,0); br_hmac_update(&context,u,32); br_hmac_out(&context,next);
        memcpy(u,next,32); for(unsigned i=0;i<32;++i) hash[i]^=u[i];
#ifdef ARDUINO
        if(!(round%64)) yield();
#endif
    }
    memset(u,0,sizeof(u)); memset(next,0,sizeof(next)); memset(&key,0,sizeof(key));
}
