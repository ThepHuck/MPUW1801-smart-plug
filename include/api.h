#pragma once
#include <ESP8266WiFi.h>

void registerApi();
void handleApiClient(WiFiClient& client,const uint8_t* prefix,size_t length,uint32_t acceptedAt);
