#include "screens.h"
#include "api.h"
#include "settings.h"
#include "config.h"
#include "alerts.h"
#include <WiFi.h>
#include <vector>

// =================================================================== HOME
class HomeScreen : public Screen {
    struct Item { const char *en, *it; Screen** target; uint16_t color; };
    static const int N = 14, VIS = 6, ROWH = 20;
    Item items[N] = {
        {"Lights", "Luci", &scrLuci, rgb(255, 80, 180)},
        {"Govee", "Govee", &scrGovee, th::TEMP},
        {"Meross", "Meross", &scrMeross, th::WARN},
        {"Services", "Servizi", &scrServices, th::OK},
        {"Docker", "Docker", &scrDocker, th::HUM},
        {"System", "Sistema", &scrSystem, th::ACCENT},
        {"Pi-hole", "Pi-hole", &scrPihole, th::ERR},
        {"Speedtest", "Speedtest", &scrSpeedtest, th::OK},
        {"Commands", "Comandi", &scrCommands, th::ACCENT},
        {"Wake-on-LAN", "Wake-on-LAN", &scrWol, th::WARN},
        {"Home Assist.", "Home Assist.", &scrHa, th::HUM},
        {"Alerts", "Allarmi", &scrAlerts, th::ERR},
        {"Terminal", "Terminale", &scrSsh, th::TEXT},
        {"Settings", "Impostazioni", &scrSettings, th::DIM},
    };
    int sel = 0, first = 0;
    uint32_t lastFetch = 0;
    bool have = false;
    String host;
    float cpu = 0, ctemp = -1;
    uint64_t memU = 0, memT = 1;
    int svcOk = 0, svcTot = 0;
    String govName;
    float govT = NAN, govH = NAN;

    void fetch() {
        lastFetch = millis();
        JsonDocument d;
        if (api::get("/api/system", d)) {
            have  = true;
            host  = d["host"] | "";
            cpu   = d["cpu_pct"] | 0.0f;
            ctemp = d["cpu_temp"].isNull() ? -1 : d["cpu_temp"].as<float>();
            memU  = d["mem"]["used"] | 0ULL;
            memT  = d["mem"]["total"] | 1ULL;
        } else {
            have = false;
            app::dirty();
            return;
        }
        if (api::get("/api/services", d)) {
            svcOk = svcTot = 0;
            for (JsonObject s : d["services"].as<JsonArray>()) {
                svcTot++;
                if (s["ok"]) svcOk++;
            }
        }
        if (api::get("/api/govee", d) && d["sensors"].size()) {
            JsonObject s = d["sensors"][0];
            govName = s["name"] | "";
            govT    = s["temp"].isNull() ? NAN : s["temp"].as<float>();
            govH    = s["hum"].isNull() ? NAN : s["hum"].as<float>();
        }
        app::dirty();
    }

    static void demoHint(int x, int y) {
        cv.setTextColor(th::ACCENT);
        cv.drawString(tr("D = demo mode", "D = demo"), x, y);
    }
    static void toggleDemo() {
        if (!cfg.demo && !uiConfirm(tr("Start demo mode?", "Avviare la demo?"))) return;
        cfg.demo = !cfg.demo;
        for (Screen* s : {scrHome, scrGovee, scrServices, scrSystem, scrCommands, scrMeross, scrSpeedtest, scrPihole, scrDocker, scrHa}) s->forget();
        alerts::reset();
        api::online = false;
        app::toast(cfg.demo ? tr("Sample data. D = exit demo", "Dati finti. D = esci dalla demo") : tr("Demo ended", "Demo terminata"), th::WARN, 3000);
    }

public:
    void forget() override { have = false; lastFetch = 0; svcOk = svcTot = 0; govName = ""; govT = govH = NAN; }
    const char* title() override { return "home"; }
    void enter() override { lastFetch = 0; }
    void tick() override {
        if (api::ready() && (lastFetch == 0 || millis() - lastFetch > 20000)) fetch();
    }
    void key(const Key& k) override {
        if (k.isUp()) sel = (sel + N - 1) % N;
        else if (k.isDown()) sel = (sel + 1) % N;
        else if (k.isOk() || k.isRight()) app::push(*items[sel].target);
        else if (k.type == Key::CHAR && k.ch >= '0' && k.ch <= '9') app::push(*items[k.ch - '0'].target);  // 0 = Lights, 1-9 = the next nine
        else if (k.is('a')) app::push(scrAlerts);
        else if (k.is('t')) app::push(scrSsh);
        else if (k.is('l')) app::push(scrLuci);
        else if (k.is('h')) app::push(scrHa);
        else if (k.is('d')) toggleDemo();
        else if (k.is('r')) fetch();
        else return;
        if (sel < first) first = sel;
        if (sel >= first + VIS) first = sel - VIS + 1;
        app::dirty();
    }
    void draw() override {
        // menu on the left
        cv.setFont(&fonts::Font2);
        for (int i = first; i < min(N, first + VIS); i++) {
            int y = TOP + 1 + (i - first) * ROWH;
            if (i == sel) cv.fillRoundRect(3, y, 112, ROWH - 1, 4, th::SEL);
            cv.fillCircle(13, y + 9, 4, items[i].color);
            cv.setTextColor(i == sel ? th::TEXT : th::DIM);
            cv.drawString(tr(items[i].en, items[i].it), 23, y + 2);
            if (items[i].target == &scrAlerts && alerts::count()) {
                cv.setFont(&fonts::Font0);
                cv.setTextColor(alerts::critCount() ? th::ERR : th::WARN);
                cv.drawString(String(alerts::count()), 100, y + 6);
                cv.setFont(&fonts::Font2);
            }
        }
        uiScrollbar(117, TOP + 1, VIS * ROWH, first, VIS, N);
        // status card on the right
        int x = 121, y = TOP + 3, w = SCR_W - x - 3, h = SCR_H - y - 3;
        cv.fillRoundRect(x, y, w, h, 5, th::PANEL);
        cv.setFont(&fonts::Font0);
        if (!api::ready()) {
            cv.setTextColor(th::WARN);
            cv.drawString(tr("WiFi not connected", "WiFi non connesso"), x + 6, y + 8);
            demoHint(x + 6, y + h - 14);
            return;
        }
        if (!have) {
            cv.setTextColor(lastFetch ? th::ERR : th::DIM);
            cv.drawString(lastFetch ? "Server offline" : tr("Connecting...", "Connessione..."), x + 6, y + 8);
            cv.setTextColor(th::DIM);
            uiTextFit(api::lastError, x + 6, y + 22, w - 12);
            if (lastFetch) demoHint(x + 6, y + h - 14);
            return;
        }
        cv.fillCircle(x + 9, y + 9, 3, th::OK);
        cv.setTextColor(th::TEXT);
        uiTextFit(host, x + 17, y + 6, w - 22);

        cv.setTextColor(th::DIM);
        cv.drawString("CPU", x + 6, y + 22);
        uiBar(x + 30, y + 22, w - 36, 7, cpu / 100, cpu > 80 ? th::ERR : th::ACCENT);
        cv.drawString("RAM", x + 6, y + 34);
        float mf = (float)memU / memT;
        uiBar(x + 30, y + 34, w - 36, 7, mf, mf > 0.85 ? th::ERR : th::ACCENT);

        cv.setTextColor(th::DIM);
        cv.drawString("Temp", x + 6, y + 48);
        if (ctemp >= 0) {
            cv.setTextColor(tempColor(ctemp - 25));
            cv.drawString(String(ctemp, 0) + "C", x + 40, y + 48);
        }
        cv.setTextColor(th::DIM);
        cv.drawString(tr("Services", "Servizi"), x + 6, y + 61);
        cv.setTextColor(svcOk == svcTot ? th::OK : th::ERR);
        cv.drawString(String(svcOk) + "/" + String(svcTot), x + 60, y + 61);
        if (alerts::count()) {
            cv.setTextColor(alerts::critCount() ? th::ERR : th::WARN);
            cv.setTextDatum(textdatum_t::top_right);
            cv.drawString("!" + String(alerts::count()), x + w - 6, y + 61);
            cv.setTextDatum(textdatum_t::top_left);
        }

        if (govName.length()) {
            cv.drawFastHLine(x + 6, y + 75, w - 12, th::BG);
            cv.setTextColor(th::DIM);
            uiTextFit(govName, x + 6, y + 81, w - 12);
            cv.setFont(&fonts::Font2);
            if (!isnan(govT)) {
                cv.setTextColor(tempColor(govT));
                cv.drawString(String(govT, 1) + "C", x + 6, y + 92);
            }
            if (!isnan(govH)) {
                cv.setTextColor(th::HUM);
                cv.drawString(String(govH, 0) + "%", x + 66, y + 92);
            }
        }
    }
};

// =================================================================== GOVEE
class GoveeScreen : public Screen {
    struct Sensor { String name, ts; float t, h; };
    std::vector<Sensor> list;
    int sel = 0, first = 0;
    bool loaded = false;
    static const int ROW = 18, VIS = 5;

    void fetch() {
        app::busy(tr("Reading sensors...", "Lettura sensori..."));
        JsonDocument d;
        list.clear();
        if (api::get("/api/govee", d)) {
            for (JsonObject s : d["sensors"].as<JsonArray>())
                list.push_back({s["name"] | "?", s["ts"] | "",
                                s["temp"].isNull() ? NAN : s["temp"].as<float>(),
                                s["hum"].isNull() ? NAN : s["hum"].as<float>()});
            loaded = true;
        } else {
            app::toast(api::lastError, th::ERR);
        }
        sel = min(sel, max(0, (int)list.size() - 1));
        app::dirty();
    }

public:
    void forget() override { list.clear(); loaded = false; }
    const char* title() override { return "Govee"; }
    void enter() override { if (!loaded) fetch(); }
    void key(const Key& k) override {
        int n = list.size();
        if (k.isBack() || k.isLeft()) { app::pop(); return; }
        if (k.is('r')) { fetch(); return; }
        if (!n) return;
        if (k.isUp()) sel = (sel + n - 1) % n;
        else if (k.isDown()) sel = (sel + 1) % n;
        else if (k.isOk() || k.isRight()) { openGoveeGraph(list[sel].name); return; }
        if (sel < first) first = sel;
        if (sel >= first + VIS) first = sel - VIS + 1;
        app::dirty();
    }
    void draw() override {
        cv.setFont(&fonts::Font2);
        if (list.empty()) {
            cv.setTextColor(th::DIM);
            cv.drawString(loaded ? tr("No sensors", "Nessun sensore") : tr("Press R to load", "Premi R per caricare"), 10, TOP + 20);
            return;
        }
        for (int i = first; i < min((int)list.size(), first + VIS); i++) {
            int y = TOP + 2 + (i - first) * ROW;
            const Sensor& s = list[i];
            if (i == sel) cv.fillRoundRect(2, y, SCR_W - 8, ROW - 1, 3, th::SEL);
            cv.setTextColor(th::TEXT);
            uiTextFit(s.name, 8, y + 1, 120);
            if (!isnan(s.t)) {
                cv.setTextColor(tempColor(s.t));
                cv.setTextDatum(textdatum_t::top_right);
                cv.drawString(String(s.t, 1) + "C", 182, y + 1);
            }
            if (!isnan(s.h)) {
                cv.setTextColor(th::HUM);
                cv.setTextDatum(textdatum_t::top_right);
                cv.drawString(String(s.h, 0) + "%", SCR_W - 10, y + 1);
            }
            cv.setTextDatum(textdatum_t::top_left);
        }
        uiScrollbar(SCR_W - 3, TOP + 2, VIS * ROW, first, VIS, list.size());
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        cv.drawString(tr("last: ", "ultimo: ") + list[sel].ts, 4, TOP + 2 + VIS * ROW + 2);
        uiHint(tr("Enter chart  R refresh  ` back", "Enter grafico  R aggiorna  ` indietro"));
    }
};

// ------------------------------------------------------------------- chart
class GoveeGraphScreen : public Screen {
public:
    String name, firstTs, lastTs;
    std::vector<float> t, h;
    int limit = 60;

    void fetch() {
        app::busy(tr("History...", "Storico..."));
        JsonDocument d;
        t.clear();
        h.clear();
        if (api::get("/api/govee/history?name=" + api::urlEncode(name) + "&limit=" + limit, d)) {
            for (JsonVariant v : d["temp"].as<JsonArray>()) t.push_back(v.isNull() ? NAN : v.as<float>());
            for (JsonVariant v : d["hum"].as<JsonArray>()) h.push_back(v.isNull() ? NAN : v.as<float>());
            firstTs = d["first_ts"] | "";
            lastTs  = d["last_ts"] | "";
        } else {
            app::toast(api::lastError, th::ERR);
        }
        app::dirty();
    }
    const char* title() override { return name.c_str(); }
    void enter() override {}
    void key(const Key& k) override {
        if (k.isBack()) { app::pop(); return; }
        if (k.isLeft() && limit < 240) { limit *= 2; fetch(); }
        else if (k.isRight() && limit > 30) { limit /= 2; fetch(); }
        else if (k.is('r')) fetch();
    }

    static void series(const std::vector<float>& v, int x, int y, int w, int hgt, uint16_t col, float& mn, float& mx) {
        mn = 1e9;
        mx = -1e9;
        for (float f : v)
            if (!isnan(f)) { mn = min(mn, f); mx = max(mx, f); }
        if (mn > mx) return;
        float pad = max(0.5f, (mx - mn) * 0.1f);
        float lo = mn - pad, hi = mx + pad;
        int px = -1, py = -1;
        for (size_t i = 0; i < v.size(); i++) {
            if (isnan(v[i])) { px = -1; continue; }
            int xx = x + (v.size() > 1 ? (int)(i * (w - 1) / (v.size() - 1)) : 0);
            int yy = y + hgt - 1 - (int)((v[i] - lo) / (hi - lo) * (hgt - 1));
            if (px >= 0) { cv.drawLine(px, py, xx, yy, col); cv.drawLine(px, py + 1, xx, yy + 1, col); }
            px = xx;
            py = yy;
        }
    }

    void draw() override {
        if (t.empty()) {
            cv.setFont(&fonts::Font2);
            cv.setTextColor(th::DIM);
            cv.drawString(tr("No data", "Nessun dato"), 10, TOP + 20);
            return;
        }
        // current values
        float ct = t.back(), chh = h.empty() ? NAN : h.back();
        cv.setFont(&fonts::Font4);
        if (!isnan(ct)) {
            cv.setTextColor(tempColor(ct));
            cv.drawString(String(ct, 1), 6, TOP + 3);
        }
        cv.setFont(&fonts::Font2);
        cv.setTextColor(th::TEMP);
        cv.drawString("C", 6 + 52, TOP + 3);
        if (!isnan(chh)) {
            cv.setTextColor(th::HUM);
            cv.drawString(String(chh, 0) + tr("% RH", "% UR"), 80, TOP + 8);
        }
        int gx = 4, gy = TOP + 32, gw = SCR_W - 8, gh = SCR_H - gy - 12;
        cv.drawRect(gx - 1, gy - 1, gw + 2, gh + 2, th::PANEL);
        float tmn, tmx, hmn, hmx;
        series(h, gx, gy, gw, gh, rgb(50, 90, 160), hmn, hmx);
        series(t, gx, gy, gw, gh, th::TEMP, tmn, tmx);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        cv.setTextDatum(textdatum_t::top_right);
        if (tmn <= tmx) cv.drawString("T " + String(tmn, 1) + "-" + String(tmx, 1), SCR_W - 4, TOP + 4);
        if (hmn <= hmx) cv.drawString("H " + String(hmn, 0) + "-" + String(hmx, 0) + "%", SCR_W - 4, TOP + 15);
        cv.setTextDatum(textdatum_t::top_left);
        uiTextFit(firstTs, 4, SCR_H - 9, 110);
        cv.setTextDatum(textdatum_t::top_right);
        cv.drawString(lastTs.substring(max(0, (int)lastTs.length() - 19)), SCR_W - 4, SCR_H - 9);
        cv.setTextDatum(textdatum_t::top_left);
    }
};
static GoveeGraphScreen graphScreen;

void openGoveeGraph(const String& name) {
    graphScreen.name  = name;
    graphScreen.limit = 60;
    app::push(&graphScreen);
    graphScreen.fetch();
}

// =================================================================== TEXT VIEW (log)
class TextViewScreen : public Screen {
public:
    String ttl, path;
    std::vector<String> lines;
    int first = 0;
    static const int VIS = 14, COLS = 39;

    void fetch() {
        app::busy(tr("Reading log...", "Lettura log..."));
        JsonDocument d;
        lines.clear();
        if (api::get(path, d)) {
            for (JsonVariant v : d["lines"].as<JsonArray>()) {
                String l = v.as<const char*>() ? v.as<const char*>() : "";
                if (!l.length()) lines.push_back("");
                bool cont = false;
                while (l.length()) {  // word wrap
                    lines.push_back((cont ? " " : "") + l.substring(0, cont ? COLS - 1 : COLS));
                    l    = l.substring(cont ? COLS - 1 : COLS);
                    cont = true;
                }
            }
        } else {
            lines.push_back(tr("Error: ", "Errore: ") + api::lastError);
        }
        first = max(0, (int)lines.size() - VIS);
        app::dirty();
    }
    const char* title() override { return ttl.c_str(); }
    void key(const Key& k) override {
        int maxFirst = max(0, (int)lines.size() - VIS);
        if (k.isBack()) { app::pop(); return; }
        if (k.isUp()) first = max(0, first - 1);
        else if (k.isDown()) first = min(maxFirst, first + 1);
        else if (k.isLeft()) first = max(0, first - VIS);
        else if (k.isRight()) first = min(maxFirst, first + VIS);
        else if (k.is('r')) { fetch(); return; }
        app::dirty();
    }
    void draw() override {
        cv.setFont(&fonts::Font0);
        for (int i = 0; i < VIS && first + i < (int)lines.size(); i++) {
            const String& l = lines[first + i];
            bool err = l.indexOf("rror") >= 0 || l.indexOf("ERR") >= 0 || l.indexOf("fail") >= 0;
            cv.setTextColor(err ? th::ERR : (l.startsWith(" ") ? th::DIM : th::TEXT));
            cv.drawString(l, 3, TOP + 2 + i * 8);
        }
        uiScrollbar(SCR_W - 3, TOP + 2, VIS * 8, first, VIS, lines.size());
    }
};
static TextViewScreen textView;

void openTextView(const String& title, const String& path) {
    textView.ttl  = title;
    textView.path = path;
    app::push(&textView);
    textView.fetch();
}

// =================================================================== SERVICES
class ServicesScreen : public Screen {
    struct Svc { String kind, name, state, sub; bool ok; };
    std::vector<Svc> list;
    int sel = 0, first = 0;
    bool actions = true, loaded = false;
    uint32_t lastFetch = 0;
    static const int ROW = 16, VIS = 6;

    void fetch(bool quiet = false) {
        if (!quiet) app::busy(tr("Reading services...", "Lettura servizi..."));
        lastFetch = millis();
        JsonDocument d;
        if (api::get("/api/services", d)) {
            list.clear();
            actions = d["actions"] | true;
            for (JsonObject s : d["services"].as<JsonArray>())
                list.push_back({s["kind"] | "", s["name"] | "", s["state"] | "", s["sub"] | "", s["ok"] | false});
            loaded = true;
        } else if (!quiet) {
            app::toast(api::lastError, th::ERR);
        }
        sel = min(sel, max(0, (int)list.size() - 1));
        app::dirty();
    }

    static String shortName(const String& n) {
        return n.endsWith(".service") ? n.substring(0, n.length() - 8) : n;
    }

    void act(const Svc& s) {
        static const char* items[] = {"1 Restart", "2 Start", "3 Stop", "4 Log"};
        static const char* verbs[] = {"restart", "start", "stop"};
        int c = uiMenu(shortName(s.name).c_str(), items, actions ? 4 : 1, actions ? 0 : 0);
        if (c < 0) return;
        if (!actions) c = 3;  // logs only
        String base = "/api/services/" + s.kind + "/" + api::urlEncode(s.name);
        if (c == 3) {
            openTextView(shortName(s.name), base + "/logs?n=60");
            return;
        }
        if (c == 2 && !uiConfirm(tr("Stop ", "Fermare ") + shortName(s.name) + "?")) return;
        app::busy(String(verbs[c]) + " " + shortName(s.name) + "...");
        JsonDocument d;
        if (api::post(base + "/" + verbs[c], d) && (d["ok"] | false))
            app::toast(String(verbs[c]) + " OK", th::OK);
        else
            app::toast(api::lastError.length() ? api::lastError : String(d["msg"] | tr("error", "errore")), th::ERR, 3500);
        fetch(true);
    }

public:
    void forget() override { list.clear(); loaded = false; }
    const char* title() override { return tr("Services", "Servizi"); }
    void enter() override { if (!loaded) fetch(); }
    void tick() override {
        if (loaded && millis() - lastFetch > 15000) fetch(true);
    }
    void key(const Key& k) override {
        int n = list.size();
        if (k.isBack() || k.isLeft()) { app::pop(); return; }
        if (k.is('r')) { fetch(); return; }
        if (!n) return;
        if (k.isUp()) sel = (sel + n - 1) % n;
        else if (k.isDown()) sel = (sel + 1) % n;
        else if (k.isOk() || k.isRight()) { act(list[sel]); app::dirty(); return; }
        else if (k.is('l')) {
            openTextView(shortName(list[sel].name),
                         "/api/services/" + list[sel].kind + "/" + api::urlEncode(list[sel].name) + "/logs?n=60");
            return;
        }
        if (sel < first) first = sel;
        if (sel >= first + VIS) first = sel - VIS + 1;
        app::dirty();
    }
    void draw() override {
        if (list.empty()) {
            cv.setFont(&fonts::Font2);
            cv.setTextColor(th::DIM);
            cv.drawString(loaded ? tr("No services", "Nessun servizio") : tr("Press R to load", "Premi R per caricare"), 10, TOP + 20);
            return;
        }
        int okc = 0;
        for (auto& s : list) okc += s.ok;
        for (int i = first; i < min((int)list.size(), first + VIS); i++) {
            int y = TOP + 2 + (i - first) * ROW;
            const Svc& s = list[i];
            if (i == sel) cv.fillRoundRect(2, y, SCR_W - 8, ROW - 1, 3, th::SEL);
            uint16_t col = s.ok ? th::OK : (s.state == "activating" || s.state == "restarting" ? th::WARN : th::ERR);
            cv.fillCircle(10, y + 7, 4, col);
            cv.setFont(&fonts::Font0);
            cv.setTextColor(th::DIM);
            cv.drawString(s.kind == "docker" ? "D" : "S", 19, y + 4);
            cv.setFont(&fonts::Font2);
            cv.setTextColor(th::TEXT);
            uiTextFit(shortName(s.name), 28, y, 130);
            cv.setFont(&fonts::Font0);
            cv.setTextColor(col);
            cv.setTextDatum(textdatum_t::top_right);
            cv.drawString(s.kind == "docker" ? s.state : (s.sub.length() ? s.sub : s.state), SCR_W - 9, y + 4);
            cv.setTextDatum(textdatum_t::top_left);
        }
        uiScrollbar(SCR_W - 3, TOP + 2, VIS * ROW, first, VIS, list.size());
        cv.setFont(&fonts::Font0);
        cv.setTextColor(okc == (int)list.size() ? th::OK : th::WARN);
        cv.setTextDatum(textdatum_t::bottom_right);
        cv.drawString(String(okc) + "/" + String(list.size()) + " ok", SCR_W - 3, SCR_H - 1);
        cv.setTextDatum(textdatum_t::top_left);
        uiHint(tr("Enter actions  L log  R refresh", "Enter azioni  L log  R aggiorna"));
    }
};

// =================================================================== SYSTEM
class SystemScreen : public Screen {
    JsonDocument d;
    bool ok = false;
    uint32_t lastFetch = 0;

    void fetch() {
        lastFetch = millis();
        ok        = api::get("/api/system", d);
        app::dirty();
    }

public:
    void forget() override { d.clear(); ok = false; lastFetch = 0; }
    const char* title() override { return tr("System", "Sistema"); }
    void enter() override { lastFetch = 0; }
    void tick() override {
        if (lastFetch == 0 || millis() - lastFetch > 5000) fetch();
    }
    void key(const Key& k) override {
        if (k.isBack() || k.isLeft()) app::pop();
        else if (k.is('r')) fetch();
    }
    void draw() override {
        cv.setFont(&fonts::Font2);
        if (!ok) {
            cv.setTextColor(lastFetch ? th::ERR : th::DIM);
            cv.drawString(lastFetch ? tr("Server unreachable", "Server non raggiungibile") : tr("Loading...", "Caricamento..."), 8, TOP + 10);
            cv.setFont(&fonts::Font0);
            cv.setTextColor(th::DIM);
            uiTextFit(api::lastError, 8, TOP + 30, SCR_W - 16);
            return;
        }
        int y = TOP + 2;
        cv.setTextColor(th::TEXT);
        uiTextFit(String(d["host"] | "?"), 6, y, 120);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        cv.setTextDatum(textdatum_t::top_right);
        cv.drawString(String(d["ip"] | ""), SCR_W - 6, y + 1);
        cv.drawString("up " + fmtUptime(d["uptime"] | 0), SCR_W - 6, y + 9);
        cv.setTextDatum(textdatum_t::top_left);
        y += 20;

        auto row = [&](const char* label, float frac, const String& val, uint16_t col) {
            cv.setFont(&fonts::Font0);
            cv.setTextColor(th::DIM);
            cv.drawString(label, 6, y + 1);
            uiBar(44, y, 128, 9, frac, col);
            cv.setTextColor(th::TEXT);
            cv.drawString(val, 178, y + 1);
            y += 14;
        };
        float cpu = d["cpu_pct"] | 0.0f;
        row("CPU", cpu / 100, String(cpu, 0) + "%", cpu > 80 ? th::ERR : th::ACCENT);
        if (!d["cpu_temp"].isNull()) {
            float t = d["cpu_temp"];
            row("Temp", (t - 30) / 70, String(t, 0) + " C", tempColor(t - 25));
        }
        uint64_t mu = d["mem"]["used"] | 0ULL, mt = d["mem"]["total"] | 1ULL;
        row("RAM", (float)mu / mt, fmtBytes(mu) + "/" + fmtBytes(mt), (float)mu / mt > .85 ? th::ERR : th::ACCENT);
        for (JsonObject dk : d["disks"].as<JsonArray>()) {
            if (y > SCR_H - 22) break;
            uint64_t u = dk["used"] | 0ULL, t = dk["total"] | 1ULL;
            String lbl = dk["mount"] | "/";
            if (lbl.length() > 6) lbl = lbl.substring(lbl.length() - 6);
            row(lbl.c_str(), (float)u / t, fmtBytes(u) + "/" + fmtBytes(t), (float)u / t > .9 ? th::ERR : th::OK);
        }
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        JsonArray l = d["load"];
        cv.drawString("load " + String(l[0] | 0.0f, 2) + "  " + String(l[1] | 0.0f, 2) + "  " + String(l[2] | 0.0f, 2),
                      6, SCR_H - 9);
    }
};

// =================================================================== SETTINGS
class SettingsScreen : public Screen {
    int sel = 0;
    static const int N = 6;

public:
    const char* title() override { return tr("Settings", "Impostazioni"); }
    void key(const Key& k) override {
        if (k.isBack()) { app::pop(); return; }
        if (k.isUp()) sel = (sel + N - 1) % N;
        else if (k.isDown()) sel = (sel + 1) % N;
        else if ((k.isLeft() || k.isRight()) && sel == 0) {
            int b = cfg.brightness + (k.isRight() ? 20 : -20);
            cfg.brightness = constrain(b, 10, 255);
            M5Cardputer.Display.setBrightness(cfg.brightness);
        } else if (k.isOk()) {
            if (sel == 1) {
                app::busy(tr("Reconnecting WiFi...", "Riconnessione WiFi..."));
                WiFi.disconnect();
                delay(200);
                WiFi.reconnect();
            } else if (sel == 2) {
                settingsLoad();
                M5Cardputer.Display.setBrightness(cfg.brightness);
                app::toast(cfg.loadMsg, cfg.fromSd ? th::OK : th::WARN, 3000);
            } else if (sel == 3) {
                app::busy("Test agent...");
                JsonDocument d;
                if (api::get("/api/ping", d)) app::toast(String("OK: ") + (d["host"] | ""), th::OK);
                else app::toast(api::lastError, th::ERR, 3500);
            } else if (sel == 4) {
                cfg.alertBeep = !cfg.alertBeep;
                if (cfg.alertBeep) uiBeep(1);
            } else if (sel == 5) {
                if (uiConfirm(tr("Restart the Cardputer?", "Riavviare il Cardputer?"))) ESP.restart();
            }
        }
        app::dirty();
    }
    void draw() override {
        const char* labels[N] = {tr("Brightness", "Luminosita"), tr("Reconnect WiFi", "Riconnetti WiFi"), tr("Reload SD config", "Ricarica config SD"), "Test agent", tr("Alert buzzer", "Buzzer allarmi"), tr("Restart", "Riavvia")};
        cv.setFont(&fonts::Font2);
        for (int i = 0; i < N; i++) {
            int y = TOP + 2 + i * 16;
            if (i == sel) cv.fillRoundRect(2, y, 130, 15, 3, th::SEL);
            cv.setTextColor(i == sel ? th::TEXT : th::DIM);
            cv.drawString(labels[i], 8, y);
        }
        uiBar(80, TOP + 6, 46, 6, cfg.brightness / 255.f, th::ACCENT);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(cfg.alertBeep ? th::OK : th::DIM);
        cv.drawString(cfg.alertBeep ? "ON" : "OFF", 112, TOP + 2 + 4 * 16 + 4);
        // info on the right
        int x = 138;
        cv.setFont(&fonts::Font0);
        auto info = [&](int y, const char* k, const String& v, uint16_t c = th::TEXT) {
            cv.setTextColor(th::DIM);
            cv.drawString(k, x, y);
            cv.setTextColor(c);
            uiTextFit(v, x, y + 8, SCR_W - x - 3);
        };
        bool wc = WiFi.status() == WL_CONNECTED;
        info(TOP + 2, "WiFi", wc ? WiFi.SSID() + " " + WiFi.RSSI() : String("offline"), wc ? th::OK : th::ERR);
        info(TOP + 21, "IP", wc ? WiFi.localIP().toString() : String("-"));
        String url = cfg.agentUrl;
        url.replace("http://", "");
        url.replace("https://", "");
        info(TOP + 40, "Agent", url, api::online ? th::OK : th::TEXT);
        info(TOP + 59, "Config", cfg.fromSd ? "SD" : "config.h", cfg.fromSd ? th::OK : th::WARN);
        info(TOP + 78, "Heap", String(ESP.getFreeHeap() / 1024) + " KB");
        info(TOP + 97, "CardOS", CARDOS_VERSION);
    }
};

static HomeScreen sHome;
static GoveeScreen sGovee;
static ServicesScreen sServices;
static SystemScreen sSystem;
static SettingsScreen sSettings;

Screen* scrHome     = &sHome;
Screen* scrGovee    = &sGovee;
Screen* scrServices = &sServices;
Screen* scrSystem   = &sSystem;
Screen* scrSettings = &sSettings;
