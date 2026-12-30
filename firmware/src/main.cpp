// CardOS — home server control panel for the M5Stack Cardputer
#include <M5Cardputer.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include "libssh_esp32.h"
#include "config.h"
#include "settings.h"
#include "ui.h"
#include "screens.h"
#include "alerts.h"
#include "led.h"

SET_LOOP_TASK_STACK_SIZE(32 * 1024);  // libssh needs a large stack

static WiFiMulti wifiMulti;
static uint32_t lastWifiTry = 0;

static void splash(const String& line) {
    cv.fillScreen(th::BG);
    cv.setFont(&fonts::Font4);
    cv.setTextColor(th::ACCENT);
    cv.setTextDatum(textdatum_t::middle_center);
    cv.drawString("CardOS", SCR_W / 2, 50);
    cv.setFont(&fonts::Font0);
    cv.setTextColor(th::DIM);
    cv.drawString("home server control  v" CARDOS_VERSION, SCR_W / 2, 72);
    cv.setTextColor(th::TEXT);
    cv.drawString(line, SCR_W / 2, 100);
    cv.setTextDatum(textdatum_t::top_left);
    cv.pushSprite(0, 0);
}

void setup() {
    auto m5cfg = M5.config();
    Serial.begin(115200);
    Serial.setTxTimeoutMs(50);
    M5Cardputer.begin(m5cfg, true);
    M5Cardputer.Display.setRotation(1);
    app::begin();
    inputBegin();

    splash(tr("Reading config...", "Lettura config..."));
    settingsLoad();
    M5Cardputer.Display.setBrightness(cfg.brightness);

    WiFi.mode(WIFI_STA);
    WiFi.setHostname("cardos");
    led::begin();
    for (auto& w : cfg.wifi) wifiMulti.addAP(w.ssid.c_str(), w.pass.c_str());
    if (cfg.wifi.empty()) {
        splash(tr("No WiFi network in config!", "Nessuna rete WiFi in config!"));
        delay(1500);
    } else {
        splash(tr("Connecting to WiFi...", "Connessione WiFi..."));
        wifiMulti.run(10000);
    }
    configTzTime(cfg.tz.c_str(), "pool.ntp.org", "time.google.com");
    libssh_begin();

    app::push(scrHome);
    if (!cfg.fromSd) app::toast(cfg.loadMsg, th::WARN, 3500);
}

// USB diagnostics: "shot" sends the screen, "luci" opens the Lights screen, "?" the status
static void usbTick() {
    static String l;
    while (Serial.available()) {
        char c = Serial.read();
        if (c != '\n') { if (l.length() < 20) l += c; continue; }
        l.trim();
        if (l == "?") Serial.printf("CARDOS %s online=%d ip=%s heap=%u luce=%d\n", CARDOS_VERSION, (int)(WiFi.status() == WL_CONNECTED), WiFi.localIP().toString().c_str(), (unsigned)ESP.getFreeHeap(), (int)M5Cardputer.Display.getBrightness());
        else if (l == "luci" && app::current() == scrHome) { app::push(scrLuci); Serial.println("KEY"); }
        else if (l == "shot") {
            const uint8_t* b = (const uint8_t*)cv.getBuffer();
            Serial.print("SHOT\n");
            uint32_t t = millis();
            for (size_t i = 0, n = SCR_W * SCR_H * 2; i < n && millis() - t < 8000;) { size_t w = Serial.write(b + i, min((size_t)128, n - i)); i += w; if (!w) delay(2); }
        }
        l = "";
    }
}

void loop() {
    usbTick();
    M5Cardputer.update();
    app::loop();
    // background alerts (never during a full-screen SSH session)
    alerts::tick(app::current() && !app::current()->fullscreen());

    // background WiFi reconnection (not during an SSH session)
    if (!cfg.wifi.empty() && WiFi.status() != WL_CONNECTED && millis() - lastWifiTry > 15000) {
        lastWifiTry = millis();
        wifiMulti.run(3000);
        app::dirty();
    }
    delay(5);
}
