#pragma once
#include <Arduino.h>
#include <vector>

struct WifiNet {
    String ssid, pass;
};

struct SshHost {
    String name, host, user, password, keyPath, passphrase;
    uint16_t port = 22;
};

struct WolHost {
    String name, mac, ip, broadcast;
};

struct Settings {
    std::vector<WifiNet> wifi;
    bool demo = false;        // made-up data, no server needed
    bool italian = false;     // "lang": "it" in config.json
    String agentUrl, token, tz, caFile;
    std::vector<SshHost> ssh;
    std::vector<WolHost> wol;
    uint16_t alertInterval = 60;   // seconds, 0 = off
    bool alertBeep = true;
    uint8_t brightness = 90;
    bool sdOk = false;
    bool fromSd = false;
    String loadMsg;
};

extern Settings cfg;

void settingsLoad();            // default + SD
// Interface text in the selected language
inline const char* tr(const char* en, const char* it) { return cfg.italian ? it : en; }
bool sdReadFile(const String& path, String& out, size_t maxLen = 16384);
