#include "ui.h"
#include "config.h"
#include "alerts.h"
#include "settings.h"
#include <WiFi.h>
#include <vector>
#include <time.h>

M5Canvas cv(&M5Cardputer.Display);

namespace app {
static std::vector<Screen*> stack;
static bool isDirty = true;
static String toastMsg;
static uint16_t toastCol;
static uint32_t toastUntil = 0;
static uint32_t lastStatus = 0;
static int battLevel       = -1;
static bool charging       = false;

void begin() {
    cv.setColorDepth(16);
    cv.createSprite(SCR_W, SCR_H);
    cv.setTextWrap(false);
}

Screen* current() { return stack.empty() ? nullptr : stack.back(); }
void dirty() { isDirty = true; }

void push(Screen* s) {
    stack.push_back(s);
    s->enter();
    isDirty = true;
}

void pop() {
    if (stack.size() > 1) {
        stack.pop_back();
        stack.back()->enter();
    }
    isDirty = true;
}

void toast(const String& msg, uint16_t color, uint32_t ms) {
    toastMsg   = msg;
    toastCol   = color;
    toastUntil = millis() + ms;
    isDirty    = true;
}

static void drawStatusBar(const char* title) {
    cv.fillRect(0, 0, SCR_W, BAR_H, th::BAR);
    cv.drawFastHLine(0, BAR_H, SCR_W, th::PANEL);
    cv.setFont(&fonts::Font0);
    cv.setTextSize(1);
    cv.setTextDatum(textdatum_t::middle_left);
    cv.setTextColor(cfg.demo ? th::WARN : th::ACCENT);
    cv.drawString(cfg.demo ? "DEMO" : "CardOS", 3, BAR_H / 2 + 1);
    cv.setTextColor(th::DIM);
    cv.drawString(title, 44, BAR_H / 2 + 1);

    int x = SCR_W - 3;
    // battery
    if (battLevel >= 0) {
        String b = String(battLevel) + "%";
        cv.setTextDatum(textdatum_t::middle_right);
        cv.setTextColor(charging ? th::OK : (battLevel < 20 ? th::ERR : th::TEXT));
        cv.drawString(b, x, BAR_H / 2 + 1);
        x -= cv.textWidth(b) + 6;
    }
    // wifi
    bool wc = WiFi.status() == WL_CONNECTED;
    int rssi = wc ? WiFi.RSSI() : -100;
    int bars = !wc ? 0 : rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1;
    for (int i = 0; i < 4; i++) {
        int h = 3 + i * 2;
        cv.fillRect(x - 14 + i * 4, BAR_H - 2 - h, 3, h, i < bars ? th::TEXT : th::PANEL);
    }
    x -= 20;
    // alert badge
    int na = alerts::count();
    if (na > 0) {
        String b = "!" + String(na);
        int bw   = cv.textWidth(b) + 6;
        cv.fillRoundRect(x - bw, 1, bw, BAR_H - 2, 3, alerts::critCount() ? th::ERR : th::WARN);
        cv.setTextDatum(textdatum_t::middle_right);
        cv.setTextColor(th::BG);
        cv.drawString(b, x - 3, BAR_H / 2 + 1);
        x -= bw + 4;
    }
    // clock
    struct tm t;
    if (getLocalTime(&t, 0)) {
        char buf[6];
        strftime(buf, sizeof(buf), "%H:%M", &t);
        cv.setTextDatum(textdatum_t::middle_right);
        cv.setTextColor(th::TEXT);
        cv.drawString(buf, x, BAR_H / 2 + 1);
    }
    cv.setTextDatum(textdatum_t::top_left);
}

static void drawToast() {
    if (!toastMsg.length() || millis() > toastUntil) return;
    cv.setFont(&fonts::Font0);
    int w = min((int)cv.textWidth(toastMsg) + 16, SCR_W - 8);
    int x = (SCR_W - w) / 2, y = SCR_H - 22;
    cv.fillRoundRect(x, y, w, 17, 4, th::PANEL);
    cv.drawRoundRect(x, y, w, 17, 4, toastCol);
    cv.setTextColor(toastCol);
    cv.setTextDatum(textdatum_t::middle_center);
    cv.drawString(toastMsg, SCR_W / 2, y + 9);
    cv.setTextDatum(textdatum_t::top_left);
}

void render() {
    Screen* s = current();
    if (!s) return;
    cv.fillScreen(th::BG);
    if (!s->fullscreen()) drawStatusBar(s->title());
    s->draw();
    drawToast();
    cv.pushSprite(0, 0);
    isDirty = false;
}

void busy(const String& msg) {
    render();
    cv.setFont(&fonts::Font2);
    int w = cv.textWidth(msg) + 24;
    int x = (SCR_W - w) / 2, y = 52;
    cv.fillRoundRect(x, y, w, 30, 6, th::PANEL);
    cv.drawRoundRect(x, y, w, 30, 6, th::ACCENT);
    cv.setTextColor(th::TEXT);
    cv.setTextDatum(textdatum_t::middle_center);
    cv.drawString(msg, SCR_W / 2, y + 15);
    cv.setTextDatum(textdatum_t::top_left);
    cv.pushSprite(0, 0);
}

void loop() {
    Screen* s = current();
    if (!s) return;
    Key k = inputPoll();
    if (k) s->key(k);
    s = current();
    s->tick();
    uint32_t now = millis();
    if (now - lastStatus > 5000 || battLevel < 0) {
        lastStatus = now;
        battLevel  = M5Cardputer.Power.getBatteryLevel();
        charging   = M5Cardputer.Power.isCharging() == m5::Power_Class::is_charging;
        if (!s->fullscreen()) isDirty = true;
    }
    if (toastUntil && now > toastUntil) {
        toastUntil = 0;
        toastMsg   = "";
        isDirty    = true;
    }
    if (isDirty) render();
}
}  // namespace app

// ------------------------------------------------------------------ helpers
void uiTextFit(const String& s, int x, int y, int maxW) {
    if ((int)cv.textWidth(s) <= maxW) {
        cv.drawString(s, x, y);
        return;
    }
    String t = s;
    while (t.length() > 1 && (int)cv.textWidth(t + "..") > maxW) t.remove(t.length() - 1);
    cv.drawString(t + "..", x, y);
}

void uiBar(int x, int y, int w, int h, float frac, uint16_t col) {
    frac = constrain(frac, 0.f, 1.f);
    cv.fillRoundRect(x, y, w, h, 2, th::PANEL);
    if (frac > 0) cv.fillRoundRect(x, y, max(3, (int)(w * frac)), h, 2, col);
}

void uiScrollbar(int x, int y, int h, int first, int visible, int total) {
    if (total <= visible) return;
    cv.fillRect(x, y, 2, h, th::PANEL);
    int th_ = max(6, h * visible / total);
    int ty  = y + (h - th_) * first / max(1, total - visible);
    cv.fillRect(x, ty, 2, th_, th::DIM);
}

void uiHint(const char* txt) {
    cv.setFont(&fonts::Font0);
    cv.setTextColor(th::DIM);
    cv.setTextDatum(textdatum_t::bottom_left);
    cv.drawString(txt, 3, SCR_H - 1);
    cv.setTextDatum(textdatum_t::top_left);
}

String fmtBytes(uint64_t b) {
    const char* u[] = {"B", "K", "M", "G", "T"};
    double v = b;
    int i    = 0;
    while (v >= 1024 && i < 4) {
        v /= 1024;
        i++;
    }
    return String(v, v < 10 && i ? 1 : 0) + u[i];
}

String fmtUptime(uint32_t s) {
    uint32_t d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60;
    if (d) return String(d) + tr("d ", "g ") + String(h) + "h";
    if (h) return String(h) + "h " + String(m) + "m";
    return String(m) + "m";
}

uint16_t tempColor(float t) {
    if (t < 16) return th::HUM;
    if (t < 26) return th::OK;
    if (t < 30) return th::WARN;
    return th::ERR;
}

void uiSeries(const std::vector<float>& v, int x, int y, int w, int hgt, uint16_t col, float& mn, float& mx,
              float lo, float hi) {
    mn = 1e9;
    mx = -1e9;
    for (float f : v)
        if (!isnan(f)) {
            mn = min(mn, f);
            mx = max(mx, f);
        }
    if (mn > mx) return;
    if (isnan(lo) || isnan(hi)) {
        float pad = max(0.5f, (mx - mn) * 0.1f);
        lo        = mn - pad;
        hi        = mx + pad;
    }
    if (hi <= lo) hi = lo + 1;
    int px = -1, py = -1;
    for (size_t i = 0; i < v.size(); i++) {
        if (isnan(v[i])) {
            px = -1;
            continue;
        }
        int xx = x + (v.size() > 1 ? (int)(i * (w - 1) / (v.size() - 1)) : w / 2);
        int yy = y + hgt - 1 - (int)((constrain(v[i], lo, hi) - lo) / (hi - lo) * (hgt - 1));
        if (px >= 0) {
            cv.drawLine(px, py, xx, yy, col);
            cv.drawLine(px, py + 1, xx, yy + 1, col);
        } else if (v.size() == 1) {
            cv.fillCircle(xx, yy, 2, col);
        }
        px = xx;
        py = yy;
    }
}

void uiBeep(uint8_t pattern) {
    if (!cfg.alertBeep && pattern > 0) return;
    auto& sp = M5Cardputer.Speaker;
    if (!sp.isEnabled()) return;
    sp.setVolume(pattern == 0 ? 40 : 160);
    if (pattern == 0) sp.tone(3000, 20);
    else if (pattern == 1) {
        sp.tone(1800, 120);
        delay(160);
        sp.tone(1800, 120);
    } else {
        for (int i = 0; i < 3; i++) {
            sp.tone(2600, 150);
            delay(200);
            sp.tone(1600, 150);
            delay(200);
        }
    }
}

void uiCenterMsg(const String& msg, uint16_t col) {
    cv.setFont(&fonts::Font2);
    cv.setTextColor(col);
    cv.setTextDatum(textdatum_t::middle_center);
    cv.drawString(msg, SCR_W / 2, (TOP + SCR_H) / 2);
    cv.setTextDatum(textdatum_t::top_left);
}

// ------------------------------------------------------------------ modals
static Key waitKey() {
    while (true) {
        M5Cardputer.update();
        Key k = inputPoll();
        if (k) return k;
        delay(10);
    }
}

int uiMenu(const char* title, const char* const* items, int n, int sel) {
    const int rowH = 16, w = 140;
    int h = 20 + n * rowH + 4;
    int x = (SCR_W - w) / 2, y = max(TOP, (SCR_H - h) / 2);
    while (true) {
        app::render();
        cv.fillRoundRect(x, y, w, h, 5, th::PANEL);
        cv.drawRoundRect(x, y, w, h, 5, th::ACCENT);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::ACCENT);
        cv.setTextDatum(textdatum_t::top_left);
        uiTextFit(title, x + 8, y + 6, w - 16);
        cv.setFont(&fonts::Font2);
        for (int i = 0; i < n; i++) {
            int ry = y + 18 + i * rowH;
            if (i == sel) cv.fillRoundRect(x + 4, ry, w - 8, rowH, 3, th::SEL);
            cv.setTextColor(th::TEXT);
            cv.drawString(items[i], x + 10, ry);
        }
        cv.pushSprite(0, 0);
        Key k = waitKey();
        if (k.isUp()) sel = (sel + n - 1) % n;
        else if (k.isDown()) sel = (sel + 1) % n;
        else if (k.isOk()) return sel;
        else if (k.isBack()) return -1;
        else if (k.type == Key::CHAR && k.ch >= '1' && k.ch < '1' + n) return k.ch - '1';
    }
}

bool uiConfirm(const String& q) {
    app::render();
    int w = SCR_W - 30, x = 15, y = 40, h = 50;
    cv.fillRoundRect(x, y, w, h, 5, th::PANEL);
    cv.drawRoundRect(x, y, w, h, 5, th::WARN);
    cv.setFont(&fonts::Font2);
    cv.setTextColor(th::TEXT);
    cv.setTextDatum(textdatum_t::top_center);
    cv.drawString(q, SCR_W / 2, y + 8);
    cv.setFont(&fonts::Font0);
    cv.setTextColor(th::DIM);
    cv.drawString(tr("Y / Enter = yes    N / Esc = no", "Y / Enter = si    N / Esc = no"), SCR_W / 2, y + 32);
    cv.setTextDatum(textdatum_t::top_left);
    cv.pushSprite(0, 0);
    while (true) {
        Key k = waitKey();
        if (k.is('y') || k.isOk()) return true;
        if (k.is('n') || k.isBack() || k.type == Key::ESC) return false;
    }
}

bool uiInput(const String& prompt, String& value, bool masked) {
    String v = value;
    while (true) {
        app::render();
        int x = 8, y = 38, w = SCR_W - 16, h = 56;
        cv.fillRoundRect(x, y, w, h, 5, th::PANEL);
        cv.drawRoundRect(x, y, w, h, 5, th::ACCENT);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::ACCENT);
        cv.drawString(prompt, x + 8, y + 6);
        cv.fillRect(x + 6, y + 18, w - 12, 18, th::BG);
        cv.setFont(&fonts::Font2);
        cv.setTextColor(th::TEXT);
        String shown = masked ? String() : v;
        if (masked)
            for (size_t i = 0; i < v.length(); i++) shown += '*';
        // show the tail if too long
        while (shown.length() && (int)cv.textWidth(shown + "_") > w - 20) shown.remove(0, 1);
        cv.drawString(shown + ((millis() / 400) % 2 ? "_" : " "), x + 10, y + 19);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(th::DIM);
        cv.drawString(tr("Enter = ok   Fn+` = cancel", "Enter = ok   Fn+` = annulla"), x + 8, y + 42);
        cv.pushSprite(0, 0);

        Key k;
        uint32_t t0 = millis();
        while (millis() - t0 < 400) {
            M5Cardputer.update();
            k = inputPoll();
            if (k) break;
            delay(10);
        }
        if (!k) continue;  // redraw for the blinking cursor
        if (k.type == Key::ENTER) {
            value = v;
            return true;
        }
        if (k.type == Key::ESC) return false;
        if (k.type == Key::BKSP) {
            if (v.length()) v.remove(v.length() - 1);
        } else if (k.type == Key::CHAR && v.length() < 120) {
            v += k.ch;
        }
    }
}
