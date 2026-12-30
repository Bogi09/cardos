// Lights screen: LED strip colors and effects
#include "settings.h"
#include "screens.h"
#include "led.h"
#include <WiFi.h>

class LuciScreen : public Screen {
    int sel = 0;
    uint32_t seen = 0, sentAt = 0;

    static void rectOf(int i, int& x, int& y, int& w, int& h) {
        if (i < 4) { x = 3 + i * 59; y = TOP + 4; w = 56; h = 20; }
        else if (i < 20) { x = 3 + (i - 4) % 8 * 29 + (i - 4) % 8 / 2; y = TOP + 28 + (i - 4) / 8 * 24; w = 27; h = 21; }
        else { x = 3 + (i - 20) * 59; y = TOP + 76; w = 56; h = 18; }
    }
    static int move(int s, const Key& k) {
        static const int first[4] = {0, 4, 12, 20}, len[4] = {4, 8, 8, 4};
        int row = s < 4 ? 0 : s < 12 ? 1 : s < 20 ? 2 : 3, col = s - first[row];
        if (k.isLeft()) return first[row] + (col + len[row] - 1) % len[row];
        if (k.isRight()) return first[row] + (col + 1) % len[row];
        int nr = (row + (k.isUp() ? 3 : 1)) % 4;
        return first[nr] + min((2 * col + 1) * len[nr] / (2 * len[row]), len[nr] - 1);
    }

public:
    const char* title() override { return tr("Lights", "Luci"); }
    void enter() override { seen = led::rev; }
    void tick() override {
        if (seen != led::rev) { seen = led::rev; sentAt = millis() | 1; if (led::last >= 0) sel = led::last; app::dirty(); }
        else if (sentAt && millis() - sentAt > 2000) { sentAt = 0; app::dirty(); }
    }
    void key(const Key& k) override {
        if (k.isBack()) { app::pop(); return; }
        if (k.isUp() || k.isDown() || k.isLeft() || k.isRight()) { sel = move(sel, k); sentAt = 0; }
        else if (k.isOk()) led::send(LED_CMDS[sel].k);
        else if (k.type == Key::CHAR && !k.repeat) {
            char c = tolower(k.ch);
            if (c == '+') c = '=';
            if (c == '_') c = '-';
            for (int i = 0; i < LED_N; i++) if (LED_CMDS[i].key && LED_CMDS[i].key == c) { sel = i; led::send(LED_CMDS[i].k); break; }
        }
        app::dirty();
    }
    void draw() override {
        cv.setFont(&fonts::Font0);
        for (int i = 0; i < LED_N; i++) {
            int x, y, w, h; rectOf(i, x, y, w, h);
            uint32_t c = LED_CMDS[i].col;
            cv.fillRoundRect(x, y, w, h, 4, c ? rgb(c >> 16, c >> 8, c) : i == sel ? th::SEL : th::PANEL);
            if (!c) {
                cv.setTextColor(th::TEXT);
                cv.setTextDatum(textdatum_t::middle_center);
                cv.drawString(tr(LED_CMDS[i].en, LED_CMDS[i].it), x + w / 2, y + h / 2 + 1);
                cv.setTextDatum(textdatum_t::top_left);
            }
            if (i == sel) {
                cv.drawRoundRect(x - 2, y - 2, w + 4, h + 4, 5, th::TEXT);
                cv.drawRoundRect(x - 1, y - 1, w + 2, h + 2, 5, th::TEXT);
                cv.drawRoundRect(x, y, w, h, 4, th::BG);
            }
        }
        cv.setTextColor(sentAt ? th::OK : th::TEXT);
        cv.drawString((sentAt ? tr("Sent: ", "Inviato: ") : "") + String(tr(LED_CMDS[sel].en, LED_CMDS[sel].it)), 4, TOP + 99);
        if (WiFi.status() == WL_CONNECTED) {
            cv.setTextColor(th::DIM);
            cv.setTextDatum(textdatum_t::top_right);
            cv.drawString(WiFi.localIP().toString(), SCR_W - 4, TOP + 99);
            cv.setTextDatum(textdatum_t::top_left);
        }
        uiHint(tr("Arrows select  Enter send  ` back", "Frecce scegli  Enter invia  ` indietro"));
    }
};
static LuciScreen sLuci;
Screen* scrLuci = &sLuci;
