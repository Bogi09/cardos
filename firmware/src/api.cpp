#include "api.h"
#include "settings.h"
#include "root_cas.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

namespace api {
String lastError;
bool online = false;

String urlEncode(const String& s) {
    static const char* hex = "0123456789ABCDEF";
    String o;
    for (size_t i = 0; i < s.length(); i++) {
        uint8_t c = s[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '@') o += (char)c;
        else {
            o += '%';
            o += hex[c >> 4];
            o += hex[c & 15];
        }
    }
    return o;
}

// CA per https: file sulla SD se "ca_file" e' impostato, altrimenti quelle incluse.
// nullptr = file illeggibile: la connessione va rifiutata, mai fatta senza verifica.
static const char* caCerts() {
    if (cfg.caFile.isEmpty()) return ROOT_CAS;
    static String pem;
    if (pem.isEmpty() && (!sdReadFile(cfg.caFile, pem) || pem.indexOf("-----BEGIN CERTIFICATE-----") < 0)) {
        pem = "";
        return nullptr;
    }
    return pem.c_str();
}

static bool request(const char* method, const String& path, JsonDocument& doc, uint32_t timeoutMs) {
    if (WiFi.status() != WL_CONNECTED) {
        lastError = "WiFi non connesso";
        online    = false;
        return false;
    }
    String url = cfg.agentUrl + path;
    HTTPClient http;
    WiFiClient plain;
    WiFiClientSecure secure;
    bool ok;
    if (url.startsWith("https://")) {
        const char* ca = caCerts();
        if (!ca) {
            lastError = "CA non valida: " + cfg.caFile;
            online    = false;
            return false;
        }
        secure.setCACert(ca);  // verifica catena e nome host prima di inviare il token
        ok = http.begin(secure, url);
    } else {
        ok = http.begin(plain, url);
    }
    if (!ok) {
        lastError = "URL non valido";
        return false;
    }
    http.setConnectTimeout(3000);
    http.setTimeout(timeoutMs);
    http.addHeader("X-Token", cfg.token);
    int code = strcmp(method, "POST") == 0 ? http.POST((uint8_t*)nullptr, 0) : http.GET();
    if (code <= 0) {
        lastError = HTTPClient::errorToString(code);
        char tls[80] = "";
        if (url.startsWith("https://") && secure.lastError(tls, sizeof(tls)) < 0 && tls[0]) lastError = String("TLS: ") + tls;
        http.end();
        online = false;
        return false;
    }
    online       = true;
    String body  = http.getString();
    http.end();
    doc.clear();
    DeserializationError e = deserializeJson(doc, body);
    if (code != 200) {
        if (code == 401) lastError = "Token errato (401)";
        else if (!e && doc["detail"].is<const char*>()) lastError = String(code) + " " + doc["detail"].as<const char*>();
        else lastError = "HTTP " + String(code);
        return false;
    }
    if (e) {
        lastError = String("JSON: ") + e.c_str();
        return false;
    }
    lastError = "";
    return true;
}

bool get(const String& path, JsonDocument& doc, uint32_t t) { return request("GET", path, doc, t); }
bool post(const String& path, JsonDocument& doc, uint32_t t) { return request("POST", path, doc, t); }
}  // namespace api
