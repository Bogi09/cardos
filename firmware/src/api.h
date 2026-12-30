#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace api {
extern String lastError;
extern bool online;           // result of the last request
bool get(const String& path, JsonDocument& doc, uint32_t timeoutMs = 8000);
bool post(const String& path, JsonDocument& doc, uint32_t timeoutMs = 8000);
bool ready();                 // WiFi connected, or demo mode
String urlEncode(const String& s);
}
