#include "alerts.h"
#include "api.h"
#include "settings.h"
#include "ui.h"
#include <WiFi.h>

namespace alerts {
bool muted = false;
static std::vector<Item> list;
static uint32_t lastTry = 0, lastOk = 0;
static bool first = true;

int count() { return list.size(); }
int critCount() {
    int n = 0;
    for (auto& a : list) n += a.level == "crit";
    return n;
}
const std::vector<Item>& items() { return list; }
uint32_t lastCheck() { return lastOk; }

void reset() {
    list.clear();
    lastTry = lastOk = 0;
    first = true;
}

bool refresh() {
    lastTry = millis();
    JsonDocument d;
    if (!api::get("/api/alerts", d, 10000)) return false;
    std::vector<Item> fresh;
    for (JsonObject a : d["alerts"].as<JsonArray>())
        fresh.push_back({a["level"] | "warn", a["key"] | "", a["msg"] | ""});

    // any alerts that were not there last time?
    bool anyNew = false, newCrit = false;
    for (auto& f : fresh) {
        bool known = false;
        for (auto& o : list)
            if (o.key == f.key) known = true;
        if (!known) {
            anyNew = true;
            if (f.level == "crit") newCrit = true;
        }
    }
    if (anyNew) muted = false;
    list   = fresh;
    lastOk = millis();
    app::dirty();
    if (anyNew && !first) {
        app::toast(tr("ALERT: ", "ALLARME: ") + fresh.back().msg, newCrit ? th::ERR : th::WARN, 5000);
        if (!muted) uiBeep(newCrit ? 2 : 1);
    } else if (anyNew && first && !list.empty()) {
        app::toast(String(list.size()) + tr(" active alerts", " allarmi attivi"), th::WARN, 3500);
        if (!muted) uiBeep(1);
    }
    first = false;
    return true;
}

void tick(bool allowed) {
    if (!allowed || cfg.alertInterval == 0 || !api::ready()) return;
    uint32_t iv = (uint32_t)cfg.alertInterval * 1000;
    if (lastTry == 0 || millis() - lastTry > iv) refresh();
}
}  // namespace alerts
