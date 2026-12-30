// Renders the CardOS screens on a PC, using the real interface code and made-up data.
#include "screens.h"
#include "api.h"
#include "alerts.h"
#include "settings.h"
#include "led.h"
#include <WiFi.h>
#include <fstream>
#include <vector>

CardputerShim M5Cardputer;
EspShim ESP;
WiFiShim WiFi;
Settings cfg;
Screen* scrSsh = nullptr;
static uint32_t now = 1000;
uint32_t millis() { return now; }
bool getLocalTime(struct tm* t, uint32_t) { memset(t, 0, sizeof *t); t->tm_hour = 21; t->tm_min = 30; return true; }
void inputBegin() {}
static Key pending;
Key inputPoll() { Key k = pending; pending = Key(); return k; }
bool sdReadFile(const String&, String&, size_t) { return false; }
void settingsLoad() {}

const LedCmd LED_CMDS[] = {
#include "led_cmds.inc"
};
const int LED_N = sizeof(LED_CMDS) / sizeof(*LED_CMDS);
namespace led { volatile int last = 7; volatile uint32_t rev = 0; bool send(const char*, int) { return true; } }

static std::string wave(int n, double base, double amp, double phase, double noise) {
    std::string o = "[";
    for (int i = 0; i < n; i++) {
        char b[32];
        double v = base + amp * sin(phase + i * 6.283 / n) + noise * sin(i * 1.7) * cos(i * 0.6);
        snprintf(b, sizeof b, "%s%.1f", i ? "," : "", v);
        o += b;
    }
    return o + "]";
}
static std::string demo(const std::string& p) {
    auto is = [&](const char* s) { return p.rfind(s, 0) == 0; };
    if (is("/api/system")) return R"({"host":"homeserver","ip":"192.168.1.50","uptime":1062000,"load":[0.42,0.51,0.47],"cpu_pct":23.4,"cpu_temp":48,"mem":{"used":6871947673,"total":16777216000},"disks":[{"mount":"/","used":118111600640,"total":250000000000},{"mount":"/data","used":1300000000000,"total":2000000000000}]})";
    if (is("/api/services")) return R"({"actions":true,"services":[{"kind":"systemd","name":"ssh.service","state":"active","sub":"running","ok":true},{"kind":"systemd","name":"nginx.service","state":"active","sub":"running","ok":true},{"kind":"systemd","name":"grafana-server.service","state":"active","sub":"running","ok":true},{"kind":"systemd","name":"backup.service","state":"failed","sub":"failed","ok":false},{"kind":"docker","name":"homeassistant","state":"running","sub":"Up 12 days","ok":true},{"kind":"docker","name":"pihole","state":"running","sub":"Up 12 days","ok":true}]})";
    if (is("/api/govee/history")) return R"({"first_ts":"29/12 21:30","last_ts":"30/12 21:30","temp":)" + wave(60, 20.5, 1.4, 2.2, 0.2) + R"(,"hum":)" + wave(60, 47, 5, 5, 0.8) + "}";
    if (is("/api/govee")) return R"({"sensors":[{"name":"Living room","temp":21.4,"hum":46,"ts":"30/12 21:28"},{"name":"Bedroom","temp":19.2,"hum":51,"ts":"30/12 21:28"},{"name":"Outdoor","temp":3.7,"hum":78,"ts":"30/12 21:27"}]})";
    if (is("/api/meross/history")) return R"({"first_ts":"29/12 21:30","last_ts":"30/12 21:30","power":)" + wave(144, 24, 5, 1, 4) + "}";
    if (is("/api/meross")) return R"({"plugs":[{"name":"Server","power":23.8,"today":0.512,"voltage":231.4,"on":true,"ts":"30/12 21:29"}]})";
    if (is("/api/speedtest/history")) return R"({"first_ts":"28/12 21:00","last_ts":"30/12 21:00","down":)" + wave(48, 220, 25, 0, 18) + R"(,"up":)" + wave(48, 48, 6, 2, 5) + "}";
    if (is("/api/speedtest")) return R"({"down":231.6,"up":49.8,"ping":11.2,"ts":"30/12 21:00","server":"Demo ISP"})";
    if (is("/api/pihole")) return R"({"blocking":"enabled","timer":null,"total":18432,"blocked":3871,"percent":21.0,"clients":14,"gravity":162000,"top_blocked":[{"domain":"ads.example.com","count":812},{"domain":"tracker.example.net","count":530},{"domain":"metrics.example.org","count":377}]})";
    if (is("/api/docker")) return R"({"actions":true,"containers":[{"name":"homeassistant","state":"running","status":"Up 12 days","cpu":3.1,"mem":482344960},{"name":"pihole","state":"running","status":"Up 12 days","cpu":0.6,"mem":96468992},{"name":"jellyfin","state":"running","status":"Up 5 days","cpu":0.4,"mem":356515840},{"name":"test-db","state":"exited","status":"Exited (0) 2 days ago","cpu":0,"mem":0}]})";
    if (is("/api/commands")) return R"({"commands":[{"id":"uptime","name":"Uptime and users"},{"id":"df","name":"Disk space"},{"id":"topmem","name":"Top RAM processes"},{"id":"reboot","name":"Reboot server","confirm":true}]})";
    if (is("/api/alerts")) return R"({"alerts":[{"level":"crit","key":"svc:backup","msg":"backup failed"}]})";
    return "{}";
}
namespace api {
String lastError;
bool online = true;
String urlEncode(const String& s) { return s; }
bool get(const String& p, JsonDocument& d, uint32_t) { return !deserializeJson(d, demo(p)); }
bool post(const String&, JsonDocument&, uint32_t) { return false; }
}

static void shot(const std::string& dir, const char* name) {
    for (int i = 0; i < 3; i++) { now += 6000; app::loop(); }
    app::render();
    std::ofstream f(dir + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << SCR_W << " " << SCR_H << "\n255\n";
    for (int y = 0; y < SCR_H; y++)
        for (int x = 0; x < SCR_W; x++) { auto c = cv.readPixelRGB(x, y); f.put(c.R8()); f.put(c.G8()); f.put(c.B8()); }
}

int main(int argc, char** argv) {
    std::string dir = argc > 1 ? argv[1] : ".";
    cfg.italian = argc > 2 && !strcmp(argv[2], "it");
    cfg.alertBeep = false;
    app::begin();
    alerts::refresh();
    now += 10000;   // let the initial toast expire
    app::push(scrHome);
    shot(dir, "home");
    struct { Screen* s; const char* n; } list[] = {
        {scrLuci, "lights"}, {scrGovee, "govee"}, {scrMeross, "meross"}, {scrServices, "services"}, {scrDocker, "docker"},
        {scrSystem, "system"}, {scrPihole, "pihole"}, {scrSpeedtest, "speedtest"}, {scrCommands, "commands"}, {scrAlerts, "alerts"}};
    for (auto& e : list) { app::push(e.s); shot(dir, e.n); app::pop(); }
    openGoveeGraph("Living room");
    shot(dir, "chart");
}
