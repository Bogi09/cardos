#pragma once
#include <Arduino.h>
#define WL_CONNECTED 3
struct IPAddress {
    uint8_t o[4] = {0, 0, 0, 0};
    IPAddress() {}
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) : o{a, b, c, d} {}
    uint8_t operator[](int i) const { return o[i]; }
    String toString() const { char b[16]; snprintf(b, sizeof b, "%u.%u.%u.%u", o[0], o[1], o[2], o[3]); return b; }
    bool fromString(const String&) { return true; }
};
struct WiFiShim {
    int status() { return WL_CONNECTED; }
    int RSSI() { return -58; }
    String SSID() { return "HomeWiFi"; }
    IPAddress localIP() { return {192, 168, 1, 60}; }
    IPAddress subnetMask() { return {255, 255, 255, 0}; }
    void disconnect() {}
    void reconnect() {}
};
extern WiFiShim WiFi;
