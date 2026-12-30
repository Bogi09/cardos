#include "demo.h"
#include <math.h>
#include <vector>

namespace demo {
// states changed by the user: they last until the next restart
struct Change { String name, state; };
static std::vector<Change> changes;
static void setState(const String& name, const String& state) {
    for (auto& c : changes) if (c.name == name) { c.state = state; return; }
    changes.push_back({name, state});
}
static String getState(const String& name, const char* def) {
    for (auto& c : changes) if (c.name == name) return c.state;
    return def;
}

static void series(JsonDocument& d, const char* key, int n, float base, float amp, float phase, float noise) {
    JsonArray a = d[key].to<JsonArray>();
    for (int i = 0; i < n; i++)
        a.add(roundf((base + amp * sinf(phase + i * 6.283f / n) + noise * sinf(i * 1.7f) * cosf(i * 0.6f)) * 10) / 10);
}
static void range(JsonDocument& d) {
    d["first_ts"] = "29/12 21:30";
    d["last_ts"]  = "30/12 21:30";
}

static const char SYSTEM[] = R"({"host":"demo-server","ip":"192.168.1.50","uptime":1062000,"load":[0.42,0.51,0.47],"cpu_pct":23.4,"cpu_temp":48,"mem":{"used":6871947673,"total":16777216000},"disks":[{"mount":"/","used":118111600640,"total":250000000000},{"mount":"/data","used":1300000000000,"total":2000000000000}]})";
static const char SERVICES[] = R"({"actions":true,"services":[{"kind":"systemd","name":"ssh.service","state":"active","sub":"running"},{"kind":"systemd","name":"nginx.service","state":"active","sub":"running"},{"kind":"systemd","name":"grafana-server.service","state":"active","sub":"running"},{"kind":"systemd","name":"backup.service","state":"failed","sub":"failed"},{"kind":"docker","name":"homeassistant","state":"running"},{"kind":"docker","name":"pihole","state":"running"}]})";
static const char DOCKER[] = R"({"actions":true,"containers":[{"name":"homeassistant","state":"running","cpu":3.1,"mem":482344960},{"name":"pihole","state":"running","cpu":0.6,"mem":96468992},{"name":"jellyfin","state":"running","cpu":0.4,"mem":356515840},{"name":"test-db","state":"exited","cpu":0,"mem":0}]})";
static const char GOVEE[] = R"({"sensors":[{"name":"Living room","temp":21.4,"hum":46,"ts":"30/12 21:28"},{"name":"Bedroom","temp":19.2,"hum":51,"ts":"30/12 21:28"},{"name":"Outdoor","temp":3.7,"hum":78,"ts":"30/12 21:27"}]})";
static const char MEROSS[] = R"({"plugs":[{"name":"Server","power":23.8,"today":0.512,"voltage":231.4,"on":true,"ts":"30/12 21:29"}]})";
static const char PIHOLE[] = R"({"total":18432,"blocked":3871,"percent":21.0,"clients":14,"gravity":162000,"top_blocked":[{"domain":"ads.example.com","count":812},{"domain":"tracker.example.net","count":530},{"domain":"metrics.example.org","count":377}]})";
static const char COMMANDS[] = R"({"commands":[{"id":"uptime","name":"Uptime and users"},{"id":"df","name":"Disk space"},{"id":"topmem","name":"Top RAM processes"},{"id":"reboot","name":"Reboot server","confirm":true}]})";
static const char HA[] = R"({"entities":[{"id":"light.living_room","name":"Living room light","state":"on","action":"toggle"},{"id":"light.kitchen","name":"Kitchen light","state":"off","action":"toggle"},{"id":"switch.desk","name":"Desk plug","state":"on","action":"toggle"},{"id":"sensor.outdoor","name":"Outdoor temperature","state":"3.7","unit":"C","action":""},{"id":"scene.movie","name":"Movie night","state":"","action":"press"}]})";

static bool isUp(const String& s) { return s == "active" || s == "running"; }

static void get(const String& p, JsonDocument& d) {
    auto is = [&](const char* s) { return p.startsWith(s); };
    if (is("/api/system")) deserializeJson(d, SYSTEM);
    else if (p.indexOf("/logs") >= 0) {
        for (const char* l : {"21:28:01 demo service started", "21:28:02 listening on port 8080", "21:29:40 GET /status 200", "21:30:12 GET /status 200"})
            d["lines"].add(l);
    } else if (is("/api/services")) {
        deserializeJson(d, SERVICES);
        for (JsonObject s : d["services"].as<JsonArray>()) {
            String st = getState(s["name"] | "", s["state"] | "");
            if (st != (s["state"] | "")) { s["state"] = st; s["sub"] = st; }
            s["ok"] = isUp(st);
        }
    } else if (is("/api/docker")) {
        deserializeJson(d, DOCKER);
        for (JsonObject c : d["containers"].as<JsonArray>()) {
            String st = getState(c["name"] | "", c["state"] | "");
            c["state"] = st;
            if (!isUp(st)) c["cpu"] = 0;
        }
    } else if (is("/api/govee/history")) {
        range(d);
        series(d, "temp", 60, 20.5, 1.4, 2.2, 0.2);
        series(d, "hum", 60, 47, 5, 5, 0.8);
    } else if (is("/api/govee")) deserializeJson(d, GOVEE);
    else if (is("/api/meross/history")) {
        range(d);
        series(d, "power", 144, 24, 5, 1, 4);
    } else if (is("/api/meross")) deserializeJson(d, MEROSS);
    else if (is("/api/speedtest/history")) {
        series(d, "down", 48, 220, 25, 0, 18);
        series(d, "up", 48, 48, 6, 2, 5);
    } else if (is("/api/speedtest")) {
        d["down"] = 231.6; d["up"] = 49.8; d["ping"] = 11.2;
        d["ts"] = "30/12 21:00"; d["server"] = "Demo ISP";
    } else if (is("/api/pihole")) {
        deserializeJson(d, PIHOLE);
        d["blocking"] = getState("blocking", "enabled");
    } else if (is("/api/commands")) deserializeJson(d, COMMANDS);
    else if (is("/api/jobs/")) {
        if (p.endsWith("since=0"))
            for (const char* l : {"Demo mode: nothing was run.", "This is where the output", "of the command appears."}) d["lines"].add(l);
        d["total"] = 3; d["done"] = true; d["rc"] = 0; d["elapsed"] = 1;
    } else if (is("/api/ha")) {
        deserializeJson(d, HA);
        for (JsonObject e : d["entities"].as<JsonArray>()) e["state"] = getState(e["id"] | "", e["state"] | "");
    } else if (is("/api/alerts")) {
        d["alerts"].to<JsonArray>();
        if (!isUp(getState("backup.service", "failed"))) {
            JsonObject a = d["alerts"].add<JsonObject>();
            a["level"] = "crit"; a["key"] = "svc:backup"; a["msg"] = "backup failed";
        }
    } else if (is("/api/ping")) d["host"] = "demo-server";
    else if (is("/api/hosts")) d["hosts"].to<JsonArray>();
}

static void post(const String& p, JsonDocument& d) {
    d["ok"] = true;
    if (p.startsWith("/api/pihole/")) setState("blocking", p.indexOf("enable") >= 0 ? "enabled" : "disabled");
    else if (p.startsWith("/api/commands/")) d["job"] = "demo";
    else if (p.startsWith("/api/ha/")) {
        String id = p.substring(8, p.lastIndexOf('/'));
        if (id.startsWith("light.") || id.startsWith("switch.")) setState(id, getState(id, id == "light.kitchen" ? "off" : "on") == "on" ? "off" : "on");
        d["state"] = getState(id, "");
    } else if (p.startsWith("/api/services/")) {  // /api/services/<kind>/<name>/<action>
        bool docker = p.startsWith("/api/services/docker/");
        int a = p.lastIndexOf('/');
        String name = p.substring(docker ? 21 : 22, a);
        bool stop = p.endsWith("/stop");
        setState(name, stop ? (docker ? "exited" : "inactive") : (docker ? "running" : "active"));
    }
}

bool request(const char* method, const String& path, JsonDocument& doc) {
    doc.clear();
    if (strcmp(method, "POST") == 0) post(path, doc);
    else get(path, doc);
    return true;
}
}  // namespace demo
