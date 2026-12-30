// Demo mode: answers API requests with made-up data, so CardOS can be tried without a server.
// Enable it with "demo": true in config.json, or with D on the home screen.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace demo {
bool request(const char* method, const String& path, JsonDocument& doc);
}
