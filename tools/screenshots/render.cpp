// Renders the CardOS screens on a PC, using the real interface code and the data of demo mode.
#include "screens.h"
#include "api.h"
#include "alerts.h"
#include "settings.h"
#include "led.h"
#include "demo.h"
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

namespace api {
String lastError;
bool online = true;
String urlEncode(const String& s) { return s; }
bool ready() { return true; }
bool get(const String& p, JsonDocument& d, uint32_t) { return demo::request("GET", p, d); }
bool post(const String& p, JsonDocument& d, uint32_t) { return demo::request("POST", p, d); }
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
        {scrSystem, "system"}, {scrPihole, "pihole"}, {scrSpeedtest, "speedtest"}, {scrCommands, "commands"}, {scrHa, "homeassistant"}, {scrAlerts, "alerts"}};
    for (auto& e : list) { app::push(e.s); shot(dir, e.n); app::pop(); }
    openGoveeGraph("Living room");
    shot(dir, "chart");
}
