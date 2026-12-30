#pragma once
#include <WiFi.h>
struct WiFiUDP {
    int begin(int) { return 1; }
    int beginPacket(const IPAddress&, int) { return 1; }
    int beginPacket(const char*, int) { return 1; }
    size_t write(const uint8_t*, size_t n) { return n; }
    int endPacket() { return 1; }
    void stop() {}
};
