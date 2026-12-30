// Additional screens: Meross, Speedtest, Pi-hole, Docker, Home Assistant,
// Quick commands (+ job output), Wake-on-LAN, Alerts
#include "screens.h"
#include "api.h"
#include "settings.h"
#include "alerts.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <vector>

// ------------------------------------------------------------------ list helper
struct ListNav {
    int sel = 0, first = 0, vis = 6;
    // handles up/down; true if the key was consumed
    bool key(const Key& k, int n) {
        if (n <= 0) return false;
        if (k.isUp()) sel = (sel + n - 1) % n;
        else if (k.isDown()) sel = (sel + 1) % n;
        else return false;
        clamp(n);
        return true;
    }
    void clamp(int n) {
        sel = constrain(sel, 0, max(0, n - 1));
        if (sel < first) first = sel;
        if (sel >= first + vis) first = sel - vis + 1;
        first = constrain(first, 0, max(0, n - vis));
    }
};

static void wrapInto(const String& line, std::vector<String>& out, int cols) {
    if (!line.length()) {
        out.push_back("");
        return;
    }
    String l  = line;
    bool cont = false;
    while (l.length()) {
        int n = cont ? cols - 1 : cols;
        out.push_back((cont ? " " : "") + l.substring(0, n));
        l    = l.substring(n);
        cont = true;
    }
}

static float jf(JsonVariant v) { return v.isNull() ? NAN : v.as<float>(); }

static String fmtF(float v, int dec, const char* unit) {
    return isnan(v) ? String("--") : String(v, dec) + unit;
}

// ================================================================== JOB (command output)
class JobScreen : public Screen {
public:
    String jobId, name;
    std::vector<String> lines;
    int received = 0, first = 0;
    bool done = false, follow = true;
    int rc = 0, elapsed = 0;
    uint32_t lastPoll = 0;
    static const int VIS = 13, COLS = 39;

    void start(const String& id, const String& n) {
        jobId = id;
        name  = n;
        lines.clear();
        received = first = 0;
        done     = false;
        follow   = true;
        lastPoll = 0;
    }
    void poll() {
        lastPoll = millis();
        JsonDocument d;
        if (!api::get("/api/jobs/" + jobId + "?since=" + received, d, 6000)) {
            app::toast(api::lastError, th::ERR);
            return;
        }
        for (JsonVariant v : d["lines"].as<JsonArray>()) wrapInto(v.as<const char*>() ? v.as<const char*>() : "", lines, COLS);
        received = d["total"] | received;
        bool wasDone = done;
        done    = d["done"] | false;
        rc      = d["rc"] | 0;
        elapsed = d["elapsed"] | 0;
        while (lines.size() > 600) lines.erase(lines.begin());  // limit RAM
        if (follow) first = max(0, (int)lines.size() - VIS);
        if (done && !wasDone) uiBeep(0);
        app::dirty();
    }
    const char* title() override { return name.c_str(); }
    void tick() override {
        if (!done && millis() - lastPoll > 800) poll();
    }
    void key(const Key& k) override {
        int maxFirst = max(0, (int)lines.size() - VIS);
        if (k.isBack()) { app::pop(); return; }
        if (k.isUp()) first = max(0, first - 1);
        else if (k.isDown()) first = min(maxFirst, first + 1);
        else if (k.isLeft()) first = max(0, first - VIS);
        else if (k.isRight()) first = min(maxFirst, first + VIS);
        follow = first >= maxFirst;
        app::dirty();
    }
    void draw() override {
        cv.setFont(&fonts::Font0);
        for (int i = 0; i < VIS && first + i < (int)lines.size(); i++) {
            const String& l = lines[first + i];
            cv.setTextColor(l.startsWith("***") ? th::ERR : (l.startsWith(" ") ? th::DIM : th::TEXT));
            cv.drawString(l, 3, TOP + 2 + i * 8);
        }
        uiScrollbar(SCR_W - 3, TOP + 2, VIS * 8, first, VIS, lines.size());
        String st = done ? (rc == 0 ? "OK" : tr("ERROR rc=", "ERRORE rc=") + String(rc)) : tr("running...", "in esecuzione...");
        cv.setTextColor(done ? (rc == 0 ? th::OK : th::ERR) : th::WARN);
        cv.setTextDatum(textdatum_t::bottom_left);
        cv.drawString(st, 3, SCR_H - 1);
        cv.setTextColor(th::DIM);
        cv.setTextDatum(textdatum_t::bottom_right);
        cv.drawString(String(elapsed) + "s", SCR_W - 3, SCR_H - 1);
        cv.setTextDatum(textdatum_t::top_left);
    }
};
static JobScreen jobScreen;

static void runCommand(const String& id, const String& name) {
    app::busy(tr("Starting ", "Avvio ") + name + "...");
    JsonDocument d;
    if (!api::post("/api/commands/" + api::urlEncode(id), d)) {
        app::toast(api::lastError, th::ERR, 3500);
        return;
    }
    jobScreen.start(d["job"] | "", name);
    app::push(&jobScreen);
}

// ================================================================== QUICK COMMANDS
class CommandsScreen : public Screen {
    struct Cmd { String id, name; bool confirm; };
    std::vector<Cmd> list;
    ListNav nav;
    bool loaded = false;

    void fetch() {
        app::busy(tr("Reading commands...", "Lettura comandi..."));
        JsonDocument d;
        if (api::get("/api/commands", d)) {
            list.clear();
            for (JsonObject c : d["commands"].as<JsonArray>()) list.push_back({c["id"] | "", c["name"] | "", c["confirm"] | false});
            loaded = true;
        } else app::toast(api::lastError, th::ERR);
        nav.clamp(list.size());
        app::dirty();
    }

public:
    CommandsScreen() { nav.vis = 6; }
    void forget() override { list.clear(); loaded = false; }
    const char* title() override { return tr("Commands", "Comandi"); }
    void enter() override { if (!loaded) fetch(); }
    void key(const Key& k) override {
        if (k.isBack() || k.isLeft()) { app::pop(); return; }
        if (k.is('r')) { fetch(); return; }
        if (nav.key(k, list.size())) { app::dirty(); return; }
        if ((k.isOk() || k.isRight()) && !list.empty()) {
            const Cmd& c = list[nav.sel];
            if (c.confirm && !uiConfirm(tr("Run ", "Eseguire ") + c.name + "?")) { app::dirty(); return; }
            runCommand(c.id, c.name);
        }
    }
    void draw() override {
        if (list.empty()) { uiCenterMsg(loaded ? tr("No commands in config", "Nessun comando in config") : tr("R to load", "R per caricare")); return; }
        cv.setFont(&fonts::Font2);
        for (int i = nav.first; i < min((int)list.size(), nav.first + nav.vis); i++) {
            int y = TOP + 2 + (i - nav.first) * 17;
            if (i == nav.sel) cv.fillRoundRect(2, y, SCR_W - 8, 16, 3, th::SEL);
            cv.setTextColor(list[i].confirm ? th::WARN : th::ACCENT);
            cv.drawString(">", 8, y);
            cv.setTextColor(th::TEXT);
            uiTextFit(list[i].name, 22, y, SCR_W - 34);
        }
        uiScrollbar(SCR_W - 3, TOP + 2, nav.vis * 17, nav.first, nav.vis, list.size());
        uiHint(tr("Enter run (yellow = asks first)", "Enter esegui (giallo = chiede conferma)"));
    }
};

// ================================================================== MEROSS
class MerossScreen : public Screen {
    struct Plug { String name, ts; float power, today, volt; int on; };
    std::vector<Plug> plugs;
    std::vector<float> hist;
    String histFirst, histLast;
    int sel = 0;
    uint32_t lastFetch = 0;
    bool loaded = false;

    void fetch(bool withHistory) {
        lastFetch = millis();
        JsonDocument d;
        if (!api::get("/api/meross", d)) {
            if (!loaded) app::toast(api::lastError, th::ERR);
            app::dirty();
            return;
        }
        plugs.clear();
        for (JsonObject p : d["plugs"].as<JsonArray>())
            plugs.push_back({p["name"] | "?", p["ts"] | "", jf(p["power"]), jf(p["today"]), jf(p["voltage"]),
                             p["on"].isNull() ? -1 : (p["on"].as<bool>() ? 1 : 0)});
        loaded = true;
        sel    = constrain(sel, 0, max(0, (int)plugs.size() - 1));
        if (withHistory && !plugs.empty()) {
            JsonDocument h;
            hist.clear();
            if (api::get("/api/meross/history?limit=144&name=" + api::urlEncode(plugs[sel].name), h)) {
                for (JsonVariant v : h["power"].as<JsonArray>()) hist.push_back(jf(v));
                histFirst = h["first_ts"] | "";
                histLast  = h["last_ts"] | "";
            }
        }
        app::dirty();
    }

public:
    void forget() override { plugs.clear(); hist.clear(); loaded = false; }
    const char* title() override { return "Meross"; }
    void enter() override {
        app::busy(tr("Reading plugs...", "Lettura prese..."));
        fetch(true);
    }
    void tick() override {
        if (loaded && millis() - lastFetch > 30000) fetch(false);
    }
    void key(const Key& k) override {
        if (k.isBack()) { app::pop(); return; }
        int n = plugs.size();
        if (k.is('r')) { app::busy(tr("Refreshing...", "Aggiornamento...")); fetch(true); }
        else if (n > 1 && (k.isRight() || k.isDown())) { sel = (sel + 1) % n; app::busy("..."); fetch(true); }
        else if (n > 1 && (k.isLeft() || k.isUp())) { sel = (sel + n - 1) % n; app::busy("..."); fetch(true); }
        else if (k.isLeft()) app::pop();
    }
    void draw() override {
        if (plugs.empty()) { uiCenterMsg(loaded ? tr("No plugs", "Nessuna presa") : tr("Loading...", "Caricamento...")); return; }
        const Plug& p = plugs[sel];
        cv.setFont(&fonts::Font2);
        cv.setTextColor(th::TEXT);
        uiTextFit(p.name + (plugs.size() > 1 ? "  (" + String(sel + 1) + "/" + String(plugs.size()) + ")" : ""), 6, TOP + 2, 150);
        if (p.on >= 0) {
            cv.setFont(&fonts::Font0);
            cv.fillRoundRect(SCR_W - 34, TOP + 4, 30, 11, 3, p.on ? th::OK : th::ERR);
            cv.setTextColor(th::BG);
            cv.setTextDatum(textdatum_t::middle_center);
            cv.drawString(p.on ? "ON" : "OFF", SCR_W - 19, TOP + 10);
            cv.setTextDatum(textdatum_t::top_left);
        }
        cv.setFont(&fonts::Font4);
        cv.setTextColor(th::WARN);
        cv.drawString(fmtF(p.power, 1, ""), 6, TOP + 20);
        int wx = 6 + cv.textWidth(fmtF(p.power, 1, "")) + 3;
        cv.setFont(&fonts::Font2);
        cv.drawString("W", wx, TOP + 28);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        cv.drawString(tr("today", "oggi"), 120, TOP + 20);
        cv.drawString(tr("voltage", "tensione"), 120, TOP + 36);
        cv.setTextColor(th::TEXT);
        cv.setTextDatum(textdatum_t::top_right);
        cv.drawString(isnan(p.today) ? "--" : String(p.today, 2) + " kWh", SCR_W - 6, TOP + 20);
        cv.drawString(fmtF(p.volt, 0, " V"), SCR_W - 6, TOP + 36);
        cv.setTextDatum(textdatum_t::top_left);

        int gx = 4, gy = TOP + 52, gw = SCR_W - 8, gh = SCR_H - gy - 11;
        cv.drawRect(gx - 1, gy - 1, gw + 2, gh + 2, th::PANEL);
        float mn, mx;
        uiSeries(hist, gx, gy, gw, gh, th::WARN, mn, mx);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        if (mn <= mx) {
            cv.setTextDatum(textdatum_t::top_right);
            cv.drawString(String(mx, 0) + "W", gx + gw - 2, gy + 2);
            cv.setTextDatum(textdatum_t::bottom_right);
            cv.drawString(String(mn, 0) + "W", gx + gw - 2, gy + gh - 2);
        }
        cv.setTextDatum(textdatum_t::top_left);
        cv.drawString(histFirst, 4, SCR_H - 9);
        cv.setTextDatum(textdatum_t::top_right);
        cv.drawString(histLast + " (24h)", SCR_W - 4, SCR_H - 9);
        cv.setTextDatum(textdatum_t::top_left);
    }
};

// ================================================================== SPEEDTEST
class SpeedtestScreen : public Screen {
    float down = NAN, up = NAN, ping = NAN;
    String ts, server;
    std::vector<float> hd, hu;
    bool loaded = false;

    void fetch() {
        app::busy(tr("Reading speedtest...", "Lettura speedtest..."));
        JsonDocument d;
        if (!api::get("/api/speedtest", d)) {
            app::toast(api::lastError, th::ERR);
            return;
        }
        down   = jf(d["down"]);
        up     = jf(d["up"]);
        ping   = jf(d["ping"]);
        ts     = d["ts"] | "";
        server = d["server"] | "";
        hd.clear();
        hu.clear();
        if (api::get("/api/speedtest/history?limit=48", d)) {
            for (JsonVariant v : d["down"].as<JsonArray>()) hd.push_back(jf(v));
            for (JsonVariant v : d["up"].as<JsonArray>()) hu.push_back(jf(v));
        }
        loaded = true;
        app::dirty();
    }

    void bigValue(int x, const char* label, float v, const char* unit, uint16_t col) {
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        cv.drawString(label, x, TOP + 3);
        cv.setFont(&fonts::Font4);
        cv.setTextColor(col);
        cv.drawString(fmtF(v, 0, ""), x, TOP + 13);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        cv.drawString(unit, x, TOP + 40);
    }

public:
    void forget() override { hd.clear(); hu.clear(); loaded = false; }
    const char* title() override { return "Speedtest"; }
    void enter() override { if (!loaded) fetch(); }
    void key(const Key& k) override {
        if (k.isBack() || k.isLeft()) app::pop();
        else if (k.is('r')) fetch();
        else if (k.is('t') || k.isOk()) {
            if (uiConfirm(tr("Run a speedtest now?", "Lanciare uno speedtest ora?"))) runCommand("speedtest", "Speedtest");
            else app::dirty();
        }
    }
    void draw() override {
        if (!loaded) { uiCenterMsg(tr("Loading...", "Caricamento...")); return; }
        bigValue(6, "DOWNLOAD", down, "Mbit/s", th::OK);
        bigValue(86, "UPLOAD", up, "Mbit/s", th::HUM);
        bigValue(166, "PING", ping, "ms", ping > 100 ? th::ERR : th::WARN);
        int gx = 4, gy = TOP + 50, gw = SCR_W - 8, gh = SCR_H - gy - 11;
        cv.drawRect(gx - 1, gy - 1, gw + 2, gh + 2, th::PANEL);
        float mx = 1, a, b;
        for (float f : hd) if (!isnan(f)) mx = max(mx, f);
        for (float f : hu) if (!isnan(f)) mx = max(mx, f);
        uiSeries(hu, gx, gy, gw, gh, th::HUM, a, b, 0, mx * 1.1f);
        uiSeries(hd, gx, gy, gw, gh, th::OK, a, b, 0, mx * 1.1f);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        uiTextFit(ts + "  " + server, 4, SCR_H - 9, SCR_W - 60);
        cv.setTextDatum(textdatum_t::top_right);
        cv.drawString("T=test", SCR_W - 4, SCR_H - 9);
        cv.setTextDatum(textdatum_t::top_left);
        if (hd.size() < 2) {
            cv.setTextColor(th::DIM);
            cv.drawString(tr("not enough history", "storico insufficiente"), gx + 6, gy + 6);
        }
    }
};

// ================================================================== PI-HOLE
class PiholeScreen : public Screen {
    JsonDocument d;
    bool ok = false;
    uint32_t lastFetch = 0;

    void fetch(bool quiet = false) {
        if (!quiet) app::busy(tr("Reading Pi-hole...", "Lettura Pi-hole..."));
        lastFetch = millis();
        ok        = api::get("/api/pihole", d);
        if (!ok && !quiet) app::toast(api::lastError, th::ERR, 3500);
        app::dirty();
    }
    void setBlocking(bool enable, int seconds) {
        app::busy(enable ? tr("Resuming blocking...", "Riattivo blocco...") : tr("Pausing blocking...", "Pausa blocco..."));
        JsonDocument r;
        String path = enable ? "/api/pihole/enable" : "/api/pihole/disable?seconds=" + String(seconds);
        if (api::post(path, r)) app::toast(enable ? tr("Blocking on", "Blocco attivo") : tr("Blocking paused", "Blocco in pausa"), enable ? th::OK : th::WARN);
        else app::toast(api::lastError, th::ERR);
        fetch(true);
    }

public:
    void forget() override { d.clear(); ok = false; lastFetch = 0; }
    const char* title() override { return "Pi-hole"; }
    void enter() override { fetch(); }
    void tick() override {
        if (millis() - lastFetch > 15000) fetch(true);
    }
    void key(const Key& k) override {
        if (k.isBack() || k.isLeft()) { app::pop(); return; }
        if (k.is('r')) { fetch(); return; }
        if (k.isOk()) {
            const char* items[] = {tr("1 Pause 30 s", "1 Pausa 30 s"), tr("2 Pause 5 min", "2 Pausa 5 min"), tr("3 Pause 30 min", "3 Pausa 30 min"), tr("4 Pause 1 hour", "4 Pausa 1 ora"), tr("5 Resume", "5 Riattiva")};
            static const int secs[]    = {30, 300, 1800, 3600};
            int c = uiMenu(tr("Ad blocking", "Blocco annunci"), items, 5);
            if (c >= 0 && c < 4) setBlocking(false, secs[c]);
            else if (c == 4) setBlocking(true, 0);
            app::dirty();
        }
    }
    void draw() override {
        if (!ok) { uiCenterMsg(lastFetch ? tr("Pi-hole unreachable", "Pi-hole non raggiungibile") : tr("Loading...", "Caricamento..."), lastFetch ? th::ERR : th::DIM); return; }
        String b    = d["blocking"] | "?";
        bool active = b == "enabled";
        cv.fillRoundRect(4, TOP + 3, 92, 18, 4, active ? th::OK : th::ERR);
        cv.setFont(&fonts::Font2);
        cv.setTextColor(th::BG);
        cv.setTextDatum(textdatum_t::middle_center);
        cv.drawString(active ? tr("PROTECTED", "PROTETTO") : tr("PAUSED", "IN PAUSA"), 50, TOP + 12);
        cv.setTextDatum(textdatum_t::top_left);
        if (!active && !d["timer"].isNull()) {
            cv.setFont(&fonts::Font0);
            cv.setTextColor(th::WARN);
            cv.drawString(String(d["timer"].as<int>()) + "s", 100, TOP + 8);
        }
        float pct = d["percent"] | 0.0f;
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        cv.setTextDatum(textdatum_t::top_right);
        cv.drawString(String(d["clients"] | 0) + tr(" clients", " client"), SCR_W - 4, TOP + 3);
        cv.drawString(String((d["gravity"] | 0) / 1000) + tr("k domains", "k domini"), SCR_W - 4, TOP + 13);
        cv.setTextDatum(textdatum_t::top_left);

        int y = TOP + 26;
        cv.setTextColor(th::TEXT);
        cv.drawString(tr("Queries today ", "Query oggi ") + String(d["total"] | 0) + tr("   blocked ", "   bloccate ") + String(d["blocked"] | 0), 4, y);
        uiBar(4, y + 11, SCR_W - 50, 8, pct / 100, th::ACCENT);
        cv.setTextColor(th::ACCENT);
        cv.drawString(String(pct, 1) + "%", SCR_W - 42, y + 11);
        y += 25;
        cv.setTextColor(th::DIM);
        cv.drawString(tr("Top blocked", "Piu' bloccati"), 4, y);
        y += 10;
        for (JsonObject t : d["top_blocked"].as<JsonArray>()) {
            if (y > SCR_H - 18) break;
            cv.setTextColor(th::TEXT);
            uiTextFit(t["domain"] | "", 4, y, SCR_W - 50);
            cv.setTextColor(th::DIM);
            cv.setTextDatum(textdatum_t::top_right);
            cv.drawString(String(t["count"] | 0), SCR_W - 4, y);
            cv.setTextDatum(textdatum_t::top_left);
            y += 9;
        }
        uiHint(tr("Enter pause/resume   R refresh", "Enter pausa/riattiva   R aggiorna"));
    }
};

// ================================================================== DOCKER
class DockerScreen : public Screen {
    struct Ct { String name, state, status; float cpu; uint64_t mem; };
    std::vector<Ct> list;
    ListNav nav;
    bool actions = false, loaded = false;
    uint32_t lastFetch = 0;

    void fetch(bool quiet = false) {
        if (!quiet) app::busy("docker stats...");
        lastFetch = millis();
        JsonDocument d;
        if (api::get("/api/docker", d, 25000)) {
            list.clear();
            actions = d["actions"] | false;
            for (JsonObject c : d["containers"].as<JsonArray>())
                list.push_back({c["name"] | "", c["state"] | "", c["status"] | "", c["cpu"] | 0.0f, c["mem"] | 0ULL});
            loaded = true;
        } else if (!quiet) app::toast(api::lastError, th::ERR);
        nav.clamp(list.size());
        app::dirty();
    }
    void act(const Ct& c) {
        static const char* items[] = {"1 Restart", "2 Start", "3 Stop", "4 Log"};
        static const char* verbs[] = {"restart", "start", "stop"};
        int ch = actions ? uiMenu(c.name.c_str(), items, 4) : 3;
        if (ch < 0) return;
        String base = "/api/services/docker/" + api::urlEncode(c.name);
        if (ch == 3) { openTextView(c.name, base + "/logs?n=60"); return; }
        if (ch == 2 && !uiConfirm(tr("Stop ", "Fermare ") + c.name + "?")) return;
        app::busy(String(verbs[ch]) + " " + c.name + "...");
        JsonDocument d;
        if (api::post(base + "/" + verbs[ch], d, 60000) && (d["ok"] | false)) app::toast(String(verbs[ch]) + " OK", th::OK);
        else app::toast(api::lastError.length() ? api::lastError : String(d["msg"] | tr("error", "errore")), th::ERR, 3500);
        fetch(true);
    }

public:
    DockerScreen() { nav.vis = 6; }
    void forget() override { list.clear(); loaded = false; }
    const char* title() override { return "Docker"; }
    void enter() override { if (!loaded || millis() - lastFetch > 10000) fetch(); }
    void tick() override {
        if (loaded && millis() - lastFetch > 30000) fetch(true);
    }
    void key(const Key& k) override {
        if (k.isBack() || k.isLeft()) { app::pop(); return; }
        if (k.is('r')) { fetch(); return; }
        if (nav.key(k, list.size())) { app::dirty(); return; }
        if ((k.isOk() || k.isRight()) && !list.empty()) { act(list[nav.sel]); app::dirty(); }
        else if (k.is('l') && !list.empty()) openTextView(list[nav.sel].name, "/api/services/docker/" + api::urlEncode(list[nav.sel].name) + "/logs?n=60");
    }
    void draw() override {
        if (list.empty()) { uiCenterMsg(loaded ? tr("No containers", "Nessun container") : tr("R to load", "R per caricare")); return; }
        int running = 0;
        for (auto& c : list) running += c.state == "running";
        for (int i = nav.first; i < min((int)list.size(), nav.first + nav.vis); i++) {
            int y = TOP + 2 + (i - nav.first) * 17;
            const Ct& c = list[i];
            bool on = c.state == "running";
            if (i == nav.sel) cv.fillRoundRect(2, y, SCR_W - 8, 16, 3, th::SEL);
            cv.fillCircle(9, y + 8, 3, on ? th::OK : (c.state == "restarting" ? th::WARN : th::ERR));
            cv.setFont(&fonts::Font2);
            cv.setTextColor(on ? th::TEXT : th::DIM);
            uiTextFit(c.name, 17, y, 112);
            cv.setFont(&fonts::Font0);
            if (on) {
                uiBar(134, y + 5, 40, 6, c.cpu / 100, c.cpu > 80 ? th::ERR : th::ACCENT);
                cv.setTextColor(th::TEXT);
                cv.setTextDatum(textdatum_t::top_right);
                cv.drawString(String(c.cpu, c.cpu < 10 ? 1 : 0) + "%", 200, y + 4);
                cv.setTextColor(th::DIM);
                cv.drawString(fmtBytes(c.mem), SCR_W - 9, y + 4);
                cv.setTextDatum(textdatum_t::top_left);
            } else {
                cv.setTextColor(th::ERR);
                cv.drawString(c.state, 134, y + 4);
            }
        }
        uiScrollbar(SCR_W - 3, TOP + 2, nav.vis * 17, nav.first, nav.vis, list.size());
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        cv.setTextDatum(textdatum_t::bottom_right);
        cv.drawString(String(running) + "/" + String(list.size()) + tr(" running", " attivi"), SCR_W - 3, SCR_H - 1);
        cv.setTextDatum(textdatum_t::top_left);
        uiHint(tr("Enter actions  L log", "Enter azioni  L log  R agg."));
    }
};

// ================================================================== HOME ASSISTANT
class HaScreen : public Screen {
    struct Ent { String id, name, state, unit, action; };
    std::vector<Ent> list;
    ListNav nav;
    bool loaded = false;
    uint32_t lastFetch = 0;

    void fetch(bool quiet = false) {
        if (!quiet) app::busy("Home Assistant...");
        lastFetch = millis();
        JsonDocument d;
        if (api::get("/api/ha", d, 10000)) {
            list.clear();
            for (JsonObject e : d["entities"].as<JsonArray>())
                list.push_back({e["id"] | "", e["name"] | "", e["state"] | "", e["unit"] | "", e["action"] | ""});
            loaded = true;
        } else if (!quiet) app::toast(api::lastError, th::ERR, 3500);
        nav.clamp(list.size());
        app::dirty();
    }

    static uint16_t stateColor(const String& s) {
        if (s == "on" || s == "open" || s == "playing" || s == "home" || s == "heat") return th::OK;
        if (s == "off" || s == "closed" || s == "idle" || s == "standby") return th::DIM;
        if (s == "unavailable" || s == "unknown") return th::ERR;
        return th::ACCENT;
    }

public:
    HaScreen() { nav.vis = 6; }
    void forget() override { list.clear(); loaded = false; lastFetch = 0; }
    const char* title() override { return "Home Assistant"; }
    void enter() override { if (!loaded) fetch(); }
    void tick() override {
        if (loaded && millis() - lastFetch > 15000) fetch(true);
    }
    void key(const Key& k) override {
        if (k.isBack() || k.isLeft()) { app::pop(); return; }
        if (k.is('r')) { fetch(); return; }
        if (nav.key(k, list.size())) { app::dirty(); return; }
        if ((k.isOk() || k.is(' ')) && !list.empty()) {
            Ent& e = list[nav.sel];
            if (!e.action.length()) { app::toast(tr("Read only", "Solo lettura"), th::DIM); return; }
            JsonDocument d;
            if (api::post("/api/ha/" + api::urlEncode(e.id) + "/toggle", d, 10000)) {
                e.state = d["state"] | e.state.c_str();
                uiBeep(0);
                app::toast(e.name + ": " + e.state, th::OK, 1500);
            } else app::toast(api::lastError, th::ERR);
            app::dirty();
        }
    }
    void draw() override {
        if (list.empty()) { uiCenterMsg(loaded ? tr("No entities", "Nessuna entita'") : lastFetch ? tr("Not available", "Non disponibile") : tr("Loading...", "Caricamento...")); return; }
        for (int i = nav.first; i < min((int)list.size(), nav.first + nav.vis); i++) {
            int y = TOP + 2 + (i - nav.first) * 17;
            const Ent& e = list[i];
            if (i == nav.sel) cv.fillRoundRect(2, y, SCR_W - 8, 16, 3, th::SEL);
            uint16_t col = stateColor(e.state);
            if (e.action == "toggle") {  // drawn switch
                bool on = e.state == "on";
                cv.fillRoundRect(6, y + 4, 16, 8, 4, on ? th::OK : th::PANEL);
                cv.fillCircle(on ? 18 : 10, y + 8, 3, th::TEXT);
            } else if (e.action == "press") {
                cv.drawRoundRect(6, y + 3, 16, 10, 3, th::ACCENT);
            } else {
                cv.fillCircle(14, y + 8, 2, th::DIM);
            }
            cv.setFont(&fonts::Font2);
            cv.setTextColor(th::TEXT);
            uiTextFit(e.name, 28, y, 130);
            cv.setFont(&fonts::Font0);
            cv.setTextColor(col);
            cv.setTextDatum(textdatum_t::top_right);
            String st = e.action == "press" ? String("") : e.state + (e.unit.length() ? " " + e.unit : "");
            if (st.length() > 12) st = st.substring(0, 12);
            cv.drawString(st, SCR_W - 9, y + 4);
            cv.setTextDatum(textdatum_t::top_left);
        }
        uiScrollbar(SCR_W - 3, TOP + 2, nav.vis * 17, nav.first, nav.vis, list.size());
        uiHint(tr("Enter/Space toggle  R refresh", "Enter/Spazio accendi-spegni  R aggiorna"));
    }
};

// ================================================================== WAKE-ON-LAN
static bool parseMac(const String& s, uint8_t mac[6]) {
    int n = 0;
    String hex;
    for (size_t i = 0; i <= s.length() && n < 6; i++) {
        char c = i < s.length() ? s[i] : ':';
        if (isxdigit(c)) hex += c;
        else if (hex.length()) {
            mac[n++] = strtol(hex.c_str(), nullptr, 16);
            hex      = "";
        }
    }
    return n == 6;
}

static bool sendMagic(const WolHost& h) {
    uint8_t mac[6];
    if (!parseMac(h.mac, mac)) return false;
    if (cfg.demo) return true;  // nothing is sent in demo mode
    uint8_t pkt[102];
    memset(pkt, 0xFF, 6);
    for (int i = 0; i < 16; i++) memcpy(pkt + 6 + i * 6, mac, 6);
    IPAddress bc;
    if (!bc.fromString(h.broadcast)) bc = IPAddress(255, 255, 255, 255);
    // also the broadcast address of the current subnet
    IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask();
    IPAddress subnetBc(ip[0] | ~mask[0], ip[1] | ~mask[1], ip[2] | ~mask[2], ip[3] | ~mask[3]);
    WiFiUDP udp;
    bool ok = false;
    for (int r = 0; r < 3; r++) {
        for (IPAddress dst : {bc, subnetBc}) {
            for (uint16_t port : {9, 7}) {
                if (udp.beginPacket(dst, port)) {
                    udp.write(pkt, sizeof(pkt));
                    ok |= udp.endPacket();
                }
            }
        }
        delay(30);
    }
    return ok;
}

class WolScreen : public Screen {
    ListNav nav;
    std::vector<int> up;  // -1 unknown, 0 down, 1 up
    uint32_t lastPing = 0;

    void pingAll() {
        lastPing = millis();
        String ips;
        for (auto& h : cfg.wol)
            if (h.ip.length()) ips += (ips.length() ? "," : "") + h.ip;
        up.assign(cfg.wol.size(), -1);
        if (!ips.length()) return;
        JsonDocument d;
        if (!api::get("/api/hosts?ips=" + ips, d, 10000)) return;
        for (JsonObject o : d["hosts"].as<JsonArray>())
            for (size_t i = 0; i < cfg.wol.size(); i++)
                if (cfg.wol[i].ip == (o["ip"] | "")) up[i] = (o["up"] | false) ? 1 : 0;
        app::dirty();
    }

public:
    WolScreen() { nav.vis = 4; }
    const char* title() override { return "Wake-on-LAN"; }
    void enter() override {
        up.assign(cfg.wol.size(), -1);
        lastPing = 0;
    }
    void tick() override {
        if (lastPing == 0 || millis() - lastPing > 10000) pingAll();
    }
    void key(const Key& k) override {
        if (k.isBack() || k.isLeft()) { app::pop(); return; }
        if (k.is('r')) { pingAll(); return; }
        if (nav.key(k, cfg.wol.size())) { app::dirty(); return; }
        if (k.isOk() && !cfg.wol.empty()) {
            const WolHost& h = cfg.wol[nav.sel];
            if (sendMagic(h)) {
                uiBeep(0);
                app::toast(tr("Magic packet sent to ", "Magic packet inviato a ") + h.name, th::OK, 3000);
                lastPing = millis() - 5000;  // check again in 5 s
            } else app::toast(tr("Invalid MAC", "MAC non valido"), th::ERR);
        }
    }
    void draw() override {
        if (cfg.wol.empty()) {
            uiCenterMsg(tr("Add \"wol\" to config.json", "Aggiungi \"wol\" in config.json"));
            return;
        }
        for (int i = nav.first; i < min((int)cfg.wol.size(), nav.first + nav.vis); i++) {
            const WolHost& h = cfg.wol[i];
            int y = TOP + 3 + (i - nav.first) * 26;
            if (i == nav.sel) cv.fillRoundRect(3, y, SCR_W - 6, 24, 4, th::SEL);
            int s = i < (int)up.size() ? up[i] : -1;
            cv.fillCircle(12, y + 12, 4, s == 1 ? th::OK : s == 0 ? th::ERR : th::PANEL);
            cv.setFont(&fonts::Font2);
            cv.setTextColor(th::TEXT);
            cv.drawString(h.name, 22, y + 1);
            cv.setFont(&fonts::Font0);
            cv.setTextColor(th::DIM);
            cv.drawString(h.mac + (h.ip.length() ? "  " + h.ip : ""), 22, y + 16);
            cv.setTextDatum(textdatum_t::top_right);
            cv.setTextColor(s == 1 ? th::OK : s == 0 ? th::ERR : th::DIM);
            cv.drawString(s == 1 ? tr("up", "acceso") : s == 0 ? tr("down", "spento") : "", SCR_W - 8, y + 4);
            cv.setTextDatum(textdatum_t::top_left);
        }
        uiHint(tr("Enter = wake   R = check again", "Enter = accendi   R = ricontrolla"));
    }
};

// ================================================================== ALERTS
class AlertsScreen : public Screen {
    ListNav nav;

public:
    AlertsScreen() { nav.vis = 7; }
    const char* title() override { return tr("Alerts", "Allarmi"); }
    void enter() override {
        app::busy(tr("Checking...", "Controllo..."));
        if (!alerts::refresh()) app::toast(api::lastError, th::ERR);
    }
    void key(const Key& k) override {
        if (k.isBack() || k.isLeft()) { app::pop(); return; }
        if (k.is('r')) { enter(); app::dirty(); return; }
        if (k.is('m')) {
            alerts::muted = !alerts::muted;
            app::toast(alerts::muted ? tr("Buzzer muted", "Buzzer silenziato") : tr("Buzzer on", "Buzzer attivo"), th::ACCENT);
            return;
        }
        if (nav.key(k, alerts::count())) app::dirty();
    }
    void draw() override {
        const auto& l = alerts::items();
        if (l.empty()) {
            cv.fillCircle(SCR_W / 2, TOP + 38, 14, th::OK);
            cv.setFont(&fonts::Font2);
            cv.setTextColor(th::BG);
            cv.setTextDatum(textdatum_t::middle_center);
            cv.drawString("OK", SCR_W / 2, TOP + 39);
            cv.setTextColor(th::TEXT);
            cv.drawString(tr("All good", "Tutto regolare"), SCR_W / 2, TOP + 68);
            cv.setTextDatum(textdatum_t::top_left);
        } else {
            for (int i = nav.first; i < min((int)l.size(), nav.first + nav.vis); i++) {
                int y = TOP + 2 + (i - nav.first) * 15;
                bool crit = l[i].level == "crit";
                if (i == nav.sel) cv.fillRoundRect(2, y, SCR_W - 8, 14, 3, th::SEL);
                cv.fillRoundRect(5, y + 3, 4, 8, 1, crit ? th::ERR : th::WARN);
                cv.setFont(&fonts::Font2);
                cv.setTextColor(crit ? th::ERR : th::WARN);
                uiTextFit(l[i].msg, 14, y - 1, SCR_W - 26);
            }
            uiScrollbar(SCR_W - 3, TOP + 2, nav.vis * 15, nav.first, nav.vis, l.size());
        }
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        uint32_t ago = alerts::lastCheck() ? (millis() - alerts::lastCheck()) / 1000 : 0;
        String info  = alerts::lastCheck() ? tr("checked ", "controllato ") + String(ago) + tr("s ago", "s fa") : tr("never checked", "mai controllato");
        if (alerts::muted) info += tr("  [muted]", "  [muto]");
        if (!cfg.alertInterval) info += "  [polling off]";
        uiHint((info + tr("   M mute", "   M muto")).c_str());
    }
};

static CommandsScreen sCommands;
static MerossScreen sMeross;
static SpeedtestScreen sSpeedtest;
static PiholeScreen sPihole;
static DockerScreen sDocker;
static HaScreen sHa;
static WolScreen sWol;
static AlertsScreen sAlerts;

Screen* scrCommands  = &sCommands;
Screen* scrMeross    = &sMeross;
Screen* scrSpeedtest = &sSpeedtest;
Screen* scrPihole    = &sPihole;
Screen* scrDocker    = &sDocker;
Screen* scrHa        = &sHa;
Screen* scrWol       = &sWol;
Screen* scrAlerts    = &sAlerts;
