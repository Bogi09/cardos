#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace api {
extern String lastError;
extern bool online;           // ultimo esito
bool get(const String& path, JsonDocument& doc, uint32_t timeoutMs = 8000);
bool post(const String& path, JsonDocument& doc, uint32_t timeoutMs = 8000);
String urlEncode(const String& s);
}
