
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ArduinoOTA.h>
#include <ESP8266mDNS.h>

#include "secrets.h"

// ==========================================
// Network configuration
// ==========================================
const char* HOSTNAME = "mpuw1801";

// ==========================================
// Hardware configuration
// ==========================================
constexpr uint8_t PIN_BUTTON = 2;
constexpr uint8_t PIN_BLUE_LED = 12;
constexpr uint8_t PIN_POWER = 13;

// GPIO13 relay connection remains unverified.
constexpr uint8_t POWER_ON = LOW;
constexpr uint8_t POWER_OFF = HIGH;

constexpr unsigned long DEBOUNCE_MS = 50;

ESP8266WebServer server(80);

bool powerState = false;
bool buttonState = HIGH;
bool lastButtonReading = HIGH;
bool blueLedState = false;
bool lastWifiState = false;

unsigned long lastDebounce = 0;
unsigned long lastBlink = 0;
unsigned long lastHeartbeat = 0;

// ==========================================
// Power control
// ==========================================
void setPower(bool state) {
    powerState = state;

    digitalWrite(
        PIN_POWER,
        state ? POWER_ON : POWER_OFF
    );

    Serial.printf(
        "Power commanded: %s\n",
        state ? "ON" : "OFF"
    );
}

// ==========================================
// Physical button
// ==========================================
void handleButton() {
    bool reading = digitalRead(PIN_BUTTON);

    if (reading != lastButtonReading) {
        lastDebounce = millis();
    }

    if (millis() - lastDebounce >= DEBOUNCE_MS) {
        if (reading != buttonState) {
            buttonState = reading;

            if (buttonState == LOW) {
                Serial.println("Button pressed");
                setPower(!powerState);
            } else {
                Serial.println("Button released");
            }
        }
    }

    lastButtonReading = reading;
}

// ==========================================
// Wi-Fi status LED
// ==========================================
void handleWifiLED() {
    bool connected = WiFi.status() == WL_CONNECTED;

    if (connected != lastWifiState) {
        lastWifiState = connected;

        if (connected) {
            Serial.print("WiFi connected: ");
            Serial.println(WiFi.localIP());
        } else {
            Serial.println("WiFi disconnected");
        }
    }

    if (connected) {
        digitalWrite(PIN_BLUE_LED, LOW);
    } else if (millis() - lastBlink >= 500) {
        lastBlink = millis();
        blueLedState = !blueLedState;
        digitalWrite(
            PIN_BLUE_LED,
            blueLedState ? LOW : HIGH
        );
    }
}

// ==========================================
// JSON status
// ==========================================
String getStatus() {
    String json = "{";

    json += "\"device\":\"MPUW1801\",";
    json += "\"firmware\":\"0.1.1-diagnostic\",";
    json += "\"power\":\"";
    json += powerState ? "on" : "off";
    json += "\",";
    json += "\"ip\":\"";
    json += WiFi.localIP().toString();
    json += "\",";
    json += "\"rssi\":";
    json += String(WiFi.RSSI());
    json += ",";
    json += "\"uptime\":";
    json += String(millis() / 1000);
    json += ",";
    json += "\"free_heap\":";
    json += String(ESP.getFreeHeap());
    json += "}";

    return json;
}

// ==========================================
// HTTP interface
// ==========================================
void setupWebServer() {
    server.on("/", HTTP_GET, []() {
        String html =
            "<html><head>"
            "<meta name='viewport' "
            "content='width=device-width,initial-scale=1'>"
            "<title>MPUW1801</title>"
            "</head><body>"
            "<h1>MPUW1801 Diagnostic Firmware</h1>"
            "<p>Power commanded: ";

        html += powerState ? "ON" : "OFF";

        html +=
            "</p>"
            "<form action='/on' method='post'>"
            "<button>ON</button></form>"
            "<form action='/off' method='post'>"
            "<button>OFF</button></form>"
            "<form action='/toggle' method='post'>"
            "<button>TOGGLE</button></form>"
            "<p><a href='/status'>JSON Status</a></p>"
            "</body></html>";

        server.send(200, "text/html", html);
    });

    server.on("/on", HTTP_POST, []() {
        setPower(true);
        server.send(200, "application/json", getStatus());
    });

    server.on("/off", HTTP_POST, []() {
        setPower(false);
        server.send(200, "application/json", getStatus());
    });

    server.on("/toggle", HTTP_POST, []() {
        setPower(!powerState);
        server.send(200, "application/json", getStatus());
    });

    server.on("/status", HTTP_GET, []() {
        server.send(200, "application/json", getStatus());
    });

    server.begin();
    Serial.println("HTTP server started");
}

// ==========================================
// OTA firmware updates
// ==========================================
void setupOTA() {
    ArduinoOTA.setHostname(HOSTNAME);
    ArduinoOTA.setPassword(OTA_PASSWORD);

    ArduinoOTA.onStart([]() {
        setPower(false);
        Serial.println("OTA update started");
    });

    ArduinoOTA.onEnd([]() {
        Serial.println("\nOTA update complete");
    });

    ArduinoOTA.onError([](ota_error_t error) {
        Serial.printf("OTA error: %u\n", error);
    });

    ArduinoOTA.begin();

    Serial.println("OTA initialized");
}

// ==========================================
// Setup
// ==========================================
void setup() {
    // Set inactive output levels before enabling outputs.
    digitalWrite(PIN_POWER, POWER_OFF);
    pinMode(PIN_POWER, OUTPUT);

    digitalWrite(PIN_BLUE_LED, HIGH);
    pinMode(PIN_BLUE_LED, OUTPUT);

    pinMode(PIN_BUTTON, INPUT_PULLUP);

    buttonState = digitalRead(PIN_BUTTON);
    lastButtonReading = buttonState;

    // Leave unidentified pins undriven.
    pinMode(4, INPUT);
    pinMode(14, INPUT);
    pinMode(15, INPUT);

    Serial.begin(115200);
    delay(100);

    Serial.println();
    Serial.println("========================");
    Serial.println("MPUW1801 Diagnostic");
    Serial.println("Firmware: 0.1.1");
    Serial.println("========================");

    setPower(false);

    Serial.printf(
        "Flash size: %u bytes\n",
        ESP.getFlashChipRealSize()
    );

    Serial.printf(
        "Free heap: %u bytes\n",
        ESP.getFreeHeap()
    );

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.hostname(HOSTNAME);
    WiFi.setAutoReconnect(true);

    Serial.printf(
        "Connecting to %s\n",
        WIFI_SSID
    );

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    setupWebServer();
    setupOTA();
}

// ==========================================
// Main loop
// ==========================================
void loop() {
    handleButton();
    handleWifiLED();

    if (WiFi.status() == WL_CONNECTED) {
        server.handleClient();
        ArduinoOTA.handle();
    }

    if (millis() - lastHeartbeat >= 15000) {
        lastHeartbeat = millis();
        Serial.println(getStatus());
    }

    delay(1);
}
