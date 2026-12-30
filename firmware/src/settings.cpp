#include "settings.h"
#include "config.h"
#include <SPI.h>
#include <SD.h>
#include <ArduinoJson.h>
#include <Preferences.h>

Settings cfg;

static bool sdMount() {
    static bool tried = false, ok = false;
    if (tried) return ok;
    tried = true;
    SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    ok = SD.begin(SD_CS, SPI, 25000000);
    return ok;
}

bool sdReadFile(const String& path, String& out, size_t maxLen) {
    if (!sdMount()) return false;
    File f = SD.open(path, FILE_READ);
    if (!f) return false;
    out = "";
    out.reserve(min((size_t)f.size(), maxLen));
    while (f.available() && out.length() < maxLen) out += (char)f.read();
    f.close();
    return true;
}

static void loadDefaults() {
    cfg = Settings();
    if (strlen(DEF_WIFI_SSID)) cfg.wifi.push_back({DEF_WIFI_SSID, DEF_WIFI_PASS});
    cfg.agentUrl   = DEF_AGENT_URL;
    cfg.token      = DEF_AGENT_TOKEN;
    cfg.tz         = DEF_TZ;
    cfg.brightness = DEF_BRIGHTNESS;
    SshHost h;
    h.name = DEF_SSH_NAME;
    h.host = DEF_SSH_HOST;
    h.port = DEF_SSH_PORT;
    h.user = DEF_SSH_USER;
    cfg.ssh.push_back(h);
}

// network saved in internal memory by the older LED Bridge app: added to those on the SD card
static void addSavedWifi() {
    Preferences p;
    if (!p.begin("spiderir", true)) return;
    String s = p.getString("s", ""), w = p.getString("p", "");
    p.end();
    if (s.isEmpty()) return;
    for (auto& n : cfg.wifi) if (n.ssid == s) return;
    cfg.wifi.push_back({s, w});
}

static void loadConfig();
void settingsLoad() {
    loadConfig();
    addSavedWifi();
}

static void loadConfig() {
    loadDefaults();
    cfg.sdOk = sdMount();
    if (!cfg.sdOk) {
        cfg.loadMsg = tr("No SD card: using config.h", "SD assente: uso config.h");
        return;
    }
    String txt;
    if (!sdReadFile(CONFIG_PATH, txt)) {
        cfg.loadMsg = String(CONFIG_PATH) + tr(" not found", " non trovato");
        return;
    }
    JsonDocument d;
    DeserializationError e = deserializeJson(d, txt);
    if (e) {
        cfg.loadMsg = String("config.json: ") + e.c_str();
        return;
    }
    cfg.demo    = d["demo"] | false;
    cfg.italian = !strcmp(d["lang"] | "en", "it");
    if (d["wifi"].is<JsonArray>()) {
        cfg.wifi.clear();
        for (JsonObject w : d["wifi"].as<JsonArray>())
            cfg.wifi.push_back({w["ssid"] | "", w["pass"] | ""});
    }
    if (d["agent_url"].is<const char*>()) cfg.agentUrl = d["agent_url"].as<const char*>();
    if (d["token"].is<const char*>()) cfg.token = d["token"].as<const char*>();
    if (d["ca_file"].is<const char*>()) cfg.caFile = d["ca_file"].as<const char*>();
    if (d["tz"].is<const char*>()) cfg.tz = d["tz"].as<const char*>();
    if (d["brightness"].is<int>()) cfg.brightness = constrain(d["brightness"].as<int>(), 10, 255);
    if (d["ssh"].is<JsonArray>()) {
        cfg.ssh.clear();
        for (JsonObject s : d["ssh"].as<JsonArray>()) {
            SshHost h;
            h.host       = s["host"] | "";
            h.name       = s["name"] | h.host.c_str();
            h.port       = s["port"] | 22;
            h.user       = s["user"] | "root";
            h.password   = s["password"] | "";
            h.keyPath    = s["key"] | "";
            h.passphrase = s["passphrase"] | "";
            if (h.host.length()) cfg.ssh.push_back(h);
        }
    }
    if (d["wol"].is<JsonArray>()) {
        cfg.wol.clear();
        for (JsonObject w : d["wol"].as<JsonArray>()) {
            WolHost h;
            h.mac       = w["mac"] | "";
            h.name      = w["name"] | h.mac.c_str();
            h.ip        = w["ip"] | "";
            h.broadcast = w["broadcast"] | "255.255.255.255";
            if (h.mac.length()) cfg.wol.push_back(h);
        }
    }
    if (d["alerts"].is<JsonObject>()) {
        cfg.alertInterval = d["alerts"]["interval"] | 60;
        cfg.alertBeep     = d["alerts"]["beep"] | true;
    }
    while (cfg.agentUrl.endsWith("/")) cfg.agentUrl.remove(cfg.agentUrl.length() - 1);
    cfg.fromSd  = true;
    cfg.loadMsg = tr("Config loaded from SD", "Config caricata da SD");
}
