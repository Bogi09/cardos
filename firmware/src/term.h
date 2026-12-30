// Emulatore VT100/xterm minimale per lo schermo del Cardputer
#pragma once
#include <Arduino.h>
#include <functional>

class Term {
public:
    static const int COLS = 40, ROWS = 16;

    struct Cell {
        char ch;
        uint8_t fg : 4, bg : 4;
        uint8_t attr;  // bit0 bold, bit1 reverse, bit2 underline
    };

    std::function<void(const char*, size_t)> reply;  // risposte (DSR, DA) verso il server

    Term() { reset(); }
    void reset();
    void write(const uint8_t* data, size_t len);
    void draw(int x0, int y0, bool showCursor);
    bool dirty = true;

private:
    Cell main_[ROWS][COLS], alt_[ROWS][COLS];
    Cell (*buf)[COLS] = main_;
    bool altActive = false;
    int cx = 0, cy = 0, savedX = 0, savedY = 0;
    int top = 0, bottom = ROWS - 1;
    bool wrapPending = false, autowrap = true, cursorVisible = true;
    uint8_t fg = 7, bg = 0, attr = 0;
    uint8_t savedFg = 7, savedBg = 0, savedAttr = 0;

    enum State { NORMAL, ESC, CSI, OSC, OSC_ESC, CHARSET } st = NORMAL;
    int params[16];
    int nparams = 0;
    bool priv = false;
    int utf8Left = 0;
    uint32_t utf8Cp = 0;

    void put(char c);
    void newline();
    void scrollUp(int t, int b, int n);
    void scrollDown(int t, int b, int n);
    void clearCells(int y, int x0, int x1);
    void csi(char final);
    void sgr();
    int p(int i, int def) { return (i < nparams && params[i] > 0) ? params[i] : def; }
    Cell blank() { return Cell{' ', fg, bg, 0}; }
    void setAlt(bool on);
};
