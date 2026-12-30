#pragma once
#include <M5Cardputer.h>
#include "input.h"
#include <vector>

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

namespace th {
constexpr uint16_t BG     = rgb(12, 16, 24);
constexpr uint16_t PANEL  = rgb(26, 32, 46);
constexpr uint16_t SEL    = rgb(40, 70, 110);
constexpr uint16_t BAR    = rgb(20, 24, 34);
constexpr uint16_t TEXT   = rgb(225, 230, 240);
constexpr uint16_t DIM    = rgb(120, 130, 150);
constexpr uint16_t ACCENT = rgb(80, 200, 230);
constexpr uint16_t OK     = rgb(80, 210, 120);
constexpr uint16_t WARN   = rgb(250, 190, 60);
constexpr uint16_t ERR    = rgb(240, 80, 80);
constexpr uint16_t TEMP   = rgb(255, 150, 60);
constexpr uint16_t HUM    = rgb(90, 160, 255);
}  // namespace th

constexpr int SCR_W = 240, SCR_H = 135, BAR_H = 13, TOP = BAR_H + 1;

extern M5Canvas cv;

class Screen {
public:
    virtual ~Screen() {}
    virtual const char* title() { return ""; }
    virtual void enter() {}               // quando diventa visibile
    virtual void key(const Key& k) {}
    virtual void tick() {}                // ogni loop
    virtual void draw() = 0;
    virtual bool fullscreen() { return false; }
};

namespace app {
void begin();
void push(Screen* s);
void pop();
Screen* current();
void dirty();
void render();                            // disegna subito (usato prima di chiamate bloccanti)
void loop();
void toast(const String& msg, uint16_t color = th::ACCENT, uint32_t ms = 2200);
void busy(const String& msg);             // overlay "attendere" disegnato subito
}

// helpers di disegno
void uiTextFit(const String& s, int x, int y, int maxW);           // tronca con "…"
void uiBar(int x, int y, int w, int h, float frac, uint16_t col);
void uiScrollbar(int x, int y, int h, int first, int visible, int total);
void uiHint(const char* txt);                                       // riga suggerimenti in basso
String fmtBytes(uint64_t b);
String fmtUptime(uint32_t s);
uint16_t tempColor(float t);

// Grafico a linea; restituisce min/max dei valori validi (NAN ignorati).
// lo/hi: se forniti (non NAN) fissano la scala verticale
void uiSeries(const std::vector<float>& v, int x, int y, int w, int h, uint16_t col, float& mn, float& mx,
              float lo = NAN, float hi = NAN);
void uiBeep(uint8_t pattern);   // 0 = click, 1 = avviso, 2 = critico
void uiCenterMsg(const String& msg, uint16_t col = th::DIM);

// Popup menu modale (bloccante, ritorna indice o -1)
int uiMenu(const char* title, const char* const* items, int n, int sel = 0);
// Conferma sì/no (bloccante)
bool uiConfirm(const String& question);
// Input testo (bloccante). Ritorna false se annullato.
bool uiInput(const String& prompt, String& value, bool masked);
