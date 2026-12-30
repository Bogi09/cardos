#include "term.h"
#include "ui.h"

// palette ANSI 16 colori
static const uint16_t PALETTE[16] = {
    rgb(12, 16, 24),   rgb(205, 60, 60),   rgb(80, 200, 100),  rgb(220, 190, 70),
    rgb(70, 130, 230), rgb(190, 90, 200),  rgb(60, 190, 200),  rgb(210, 215, 225),
    rgb(100, 105, 120), rgb(250, 100, 100), rgb(120, 240, 140), rgb(250, 230, 110),
    rgb(120, 170, 255), rgb(230, 130, 240), rgb(110, 230, 240), rgb(255, 255, 255),
};

void Term::reset() {
    fg = 7; bg = 0; attr = 0;
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++) main_[y][x] = alt_[y][x] = blank();
    buf = main_;
    altActive = false;
    cx = cy = savedX = savedY = 0;
    top = 0; bottom = ROWS - 1;
    wrapPending = false; autowrap = true; cursorVisible = true;
    st = NORMAL;
    dirty = true;
}

void Term::clearCells(int y, int x0, int x1) {
    if (y < 0 || y >= ROWS) return;
    x0 = max(0, x0); x1 = min(COLS - 1, x1);
    for (int x = x0; x <= x1; x++) buf[y][x] = blank();
}

void Term::scrollUp(int t, int b, int n) {
    n = min(n, b - t + 1);
    for (int y = t; y <= b - n; y++) memcpy(buf[y], buf[y + n], sizeof(Cell) * COLS);
    for (int y = b - n + 1; y <= b; y++) clearCells(y, 0, COLS - 1);
}

void Term::scrollDown(int t, int b, int n) {
    n = min(n, b - t + 1);
    for (int y = b; y >= t + n; y--) memcpy(buf[y], buf[y - n], sizeof(Cell) * COLS);
    for (int y = t; y < t + n; y++) clearCells(y, 0, COLS - 1);
}

void Term::newline() {
    if (cy == bottom) scrollUp(top, bottom, 1);
    else if (cy < ROWS - 1) cy++;
}

void Term::setAlt(bool on) {
    if (on == altActive) return;
    altActive = on;
    buf = on ? alt_ : main_;
    if (on)
        for (int y = 0; y < ROWS; y++) clearCells(y, 0, COLS - 1);
}

void Term::put(char c) {
    if (wrapPending) {
        if (autowrap) {
            cx = 0;
            newline();
        }
        wrapPending = false;
    }
    Cell& cell = buf[cy][cx];
    cell.ch = c; cell.fg = fg; cell.bg = bg; cell.attr = attr;
    if (cx == COLS - 1) wrapPending = true;
    else cx++;
}

// mappa i codepoint Unicode più comuni (box drawing, blocchi) in ASCII
static char mapUnicode(uint32_t cp) {
    if (cp >= 0x2500 && cp <= 0x257F) {
        if (cp == 0x2500 || cp == 0x2501 || cp == 0x2550) return '-';
        if (cp == 0x2502 || cp == 0x2503 || cp == 0x2551) return '|';
        return '+';
    }
    if (cp >= 0x2580 && cp <= 0x259F) return '#';
    if (cp == 0x00B0) return 'o';
    if (cp == 0x2026) return '.';
    if (cp == 0x2018 || cp == 0x2019) return '\'';
    if (cp == 0x201C || cp == 0x201D) return '"';
    if (cp >= 0x00C0 && cp <= 0x00FF) {
        static const char* lat = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
        return lat[cp - 0xC0];
    }
    return '?';
}

void Term::write(const uint8_t* data, size_t len) {
    dirty = true;
    for (size_t i = 0; i < len; i++) {
        uint8_t c = data[i];
        switch (st) {
            case NORMAL:
                if (utf8Left) {
                    if ((c & 0xC0) == 0x80) {
                        utf8Cp = (utf8Cp << 6) | (c & 0x3F);
                        if (--utf8Left == 0) put(mapUnicode(utf8Cp));
                        continue;
                    }
                    utf8Left = 0;
                }
                if (c == 0x1B) { st = ESC; continue; }
                if (c >= 0xC0) {
                    utf8Left = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
                    utf8Cp   = c & (c >= 0xF0 ? 0x07 : c >= 0xE0 ? 0x0F : 0x1F);
                    continue;
                }
                if (c >= 0x80) continue;
                switch (c) {
                    case '\r': cx = 0; wrapPending = false; break;
                    case '\n': case 0x0B: case 0x0C: newline(); wrapPending = false; break;
                    case '\b': if (cx > 0) cx--; wrapPending = false; break;
                    case '\t': cx = min(COLS - 1, (cx / 8 + 1) * 8); break;
                    case 0x07: break;
                    default:
                        if (c >= 0x20 && c < 0x7F) put((char)c);
                }
                break;

            case ESC:
                st = NORMAL;
                switch (c) {
                    case '[': st = CSI; nparams = 0; priv = false; memset(params, 0, sizeof(params)); break;
                    case ']': st = OSC; break;
                    case '(': case ')': case '*': case '+': st = CHARSET; break;
                    case '7': savedX = cx; savedY = cy; savedFg = fg; savedBg = bg; savedAttr = attr; break;
                    case '8': cx = savedX; cy = savedY; fg = savedFg; bg = savedBg; attr = savedAttr; wrapPending = false; break;
                    case 'D': newline(); break;
                    case 'E': cx = 0; newline(); break;
                    case 'M':
                        if (cy == top) scrollDown(top, bottom, 1);
                        else if (cy > 0) cy--;
                        break;
                    case 'c': reset(); break;
                    default: break;  // '=', '>' ecc. ignorati
                }
                break;

            case CHARSET: st = NORMAL; break;

            case OSC:  // titolo finestra ecc.: scarta fino a BEL o ST
                if (c == 0x07) st = NORMAL;
                else if (c == 0x1B) st = OSC_ESC;
                break;
            case OSC_ESC: st = (c == '\\') ? NORMAL : OSC; break;

            case CSI:
                if (c >= '0' && c <= '9') {
                    if (nparams == 0) nparams = 1;
                    params[nparams - 1] = min(9999, params[nparams - 1] * 10 + (c - '0'));
                } else if (c == ';' || c == ':') {
                    if (nparams == 0) nparams = 1;
                    if (nparams < 16) params[nparams++] = 0;
                } else if (c == '?' || c == '>' || c == '=') {
                    priv = true;
                } else if (c >= 0x40 && c <= 0x7E) {
                    csi((char)c);
                    st = NORMAL;
                } else if (c == 0x1B) {
                    st = ESC;
                }  // byte intermedi (spazio, ", $ …) ignorati
                break;
        }
    }
}

void Term::sgr() {
    if (nparams == 0) { fg = 7; bg = 0; attr = 0; return; }
    for (int i = 0; i < nparams; i++) {
        int v = params[i];
        if (v == 0) { fg = 7; bg = 0; attr = 0; }
        else if (v == 1) attr |= 1;
        else if (v == 4) attr |= 4;
        else if (v == 7) attr |= 2;
        else if (v == 22) attr &= ~1;
        else if (v == 24) attr &= ~4;
        else if (v == 27) attr &= ~2;
        else if (v >= 30 && v <= 37) fg = v - 30;
        else if (v == 39) fg = 7;
        else if (v >= 40 && v <= 47) bg = v - 40;
        else if (v == 49) bg = 0;
        else if (v >= 90 && v <= 97) fg = v - 90 + 8;
        else if (v >= 100 && v <= 107) bg = v - 100 + 8;
        else if ((v == 38 || v == 48) && i + 1 < nparams) {
            uint8_t col = 7;
            if (params[i + 1] == 5 && i + 2 < nparams) {
                int n = params[i + 2];
                if (n < 16) col = n;
                else if (n >= 232) col = n < 238 ? 0 : n < 244 ? 8 : n < 250 ? 7 : 15;
                else {  // cubo 6x6x6 -> colore ANSI più vicino
                    n -= 16;
                    int r = n / 36, g = (n / 6) % 6, b = n % 6;
                    col = (r > 2 ? 1 : 0) | (g > 2 ? 2 : 0) | (b > 2 ? 4 : 0);
                    if (r > 3 || g > 3 || b > 3) col += 8;
                }
                i += 2;
            } else if (params[i + 1] == 2 && i + 4 < nparams) {
                int r = params[i + 2], g = params[i + 3], b = params[i + 4];
                col = (r > 127 ? 1 : 0) | (g > 127 ? 2 : 0) | (b > 127 ? 4 : 0);
                if (r > 200 || g > 200 || b > 200) col += 8;
                i += 4;
            }
            if (v == 38) fg = col; else bg = col;
        }
    }
}

void Term::csi(char f) {
    // SGR/EL/modi non annullano il "pending wrap" (comportamento xterm/VTE)
    bool keepWrap = (f == 'm' || f == 'K' || f == 'h' || f == 'l' || f == 'n' || f == 'c');
    bool wasPending = wrapPending;
    if (!keepWrap) wrapPending = false;
    if (priv) {
        if (f == 'h' || f == 'l') {
            bool on = f == 'h';
            for (int i = 0; i < max(1, nparams); i++) {
                int m = params[i];
                if (m == 25) cursorVisible = on;
                else if (m == 7) autowrap = on;
                else if (m == 1049 || m == 47 || m == 1047) {
                    if (m == 1049 && on) { savedX = cx; savedY = cy; }
                    setAlt(on);
                    if (m == 1049 && !on) { cx = savedX; cy = savedY; }
                }
            }
        } else if (f == 'c' && reply) {
            reply("\x1b[>0;0;0c", 9);
        }
        return;
    }
    switch (f) {
        case 'A': cy = max(top <= cy ? top : 0, cy - p(0, 1)); break;
        case 'B': cy = min(cy <= bottom ? bottom : ROWS - 1, cy + p(0, 1)); break;
        case 'C': case 'a': cx = min(COLS - 1, cx + p(0, 1)); break;
        case 'D': cx = max(0, cx - p(0, 1)); break;
        case 'E': cx = 0; cy = min(ROWS - 1, cy + p(0, 1)); break;
        case 'F': cx = 0; cy = max(0, cy - p(0, 1)); break;
        case 'G': case '`': cx = constrain(p(0, 1) - 1, 0, COLS - 1); break;
        case 'd': cy = constrain(p(0, 1) - 1, 0, ROWS - 1); break;
        case 'H': case 'f':
            cy = constrain(p(0, 1) - 1, 0, ROWS - 1);
            cx = constrain(p(1, 1) - 1, 0, COLS - 1);
            break;
        case 'J': {
            int m = nparams ? params[0] : 0;
            if (m == 0) { clearCells(cy, cx, COLS - 1); for (int y = cy + 1; y < ROWS; y++) clearCells(y, 0, COLS - 1); }
            else if (m == 1) { clearCells(cy, 0, cx); for (int y = 0; y < cy; y++) clearCells(y, 0, COLS - 1); }
            else for (int y = 0; y < ROWS; y++) clearCells(y, 0, COLS - 1);
            break;
        }
        case 'K': {
            int m = nparams ? params[0] : 0;
            if (m == 0) { if (!wasPending) clearCells(cy, cx, COLS - 1); }
            else if (m == 1) clearCells(cy, 0, cx);
            else clearCells(cy, 0, COLS - 1);
            break;
        }
        case 'L': if (cy >= top && cy <= bottom) scrollDown(cy, bottom, p(0, 1)); break;
        case 'M': if (cy >= top && cy <= bottom) scrollUp(cy, bottom, p(0, 1)); break;
        case 'S': scrollUp(top, bottom, p(0, 1)); break;
        case 'T': scrollDown(top, bottom, p(0, 1)); break;
        case 'P': {
            int n = min(p(0, 1), COLS - cx);
            memmove(&buf[cy][cx], &buf[cy][cx + n], sizeof(Cell) * (COLS - cx - n));
            clearCells(cy, COLS - n, COLS - 1);
            break;
        }
        case '@': {
            int n = min(p(0, 1), COLS - cx);
            memmove(&buf[cy][cx + n], &buf[cy][cx], sizeof(Cell) * (COLS - cx - n));
            clearCells(cy, cx, cx + n - 1);
            break;
        }
        case 'X': clearCells(cy, cx, cx + p(0, 1) - 1); break;
        case 'm': sgr(); break;
        case 'r':
            top    = constrain(p(0, 1) - 1, 0, ROWS - 1);
            bottom = constrain(p(1, ROWS) - 1, 0, ROWS - 1);
            if (top >= bottom) { top = 0; bottom = ROWS - 1; }
            cx = 0; cy = 0;
            break;
        case 's': savedX = cx; savedY = cy; break;
        case 'u': cx = savedX; cy = savedY; break;
        case 'n':
            if (reply && p(0, 0) == 6) {
                char b[16];
                int n = snprintf(b, sizeof(b), "\x1b[%d;%dR", cy + 1, cx + 1);
                reply(b, n);
            } else if (reply && p(0, 0) == 5) reply("\x1b[0n", 4);
            break;
        case 'c': if (reply) reply("\x1b[?1;2c", 7); break;
        default: break;
    }
}

void Term::draw(int x0, int y0, bool showCursor) {
    const int CW = 6, CH = 8;
    cv.setFont(&fonts::Font0);
    cv.setTextSize(1);
    cv.setTextDatum(textdatum_t::top_left);
    for (int y = 0; y < ROWS; y++) {
        for (int x = 0; x < COLS; x++) {
            const Cell& c = buf[y][x];
            uint8_t f = c.fg, b = c.bg;
            if ((c.attr & 1) && f < 8) f += 8;
            uint16_t fc = PALETTE[f], bc = PALETTE[b];
            if (c.attr & 2) std::swap(fc, bc);
            int px = x0 + x * CW, py = y0 + y * CH;
            if (bc != PALETTE[0]) cv.fillRect(px, py, CW, CH, bc);
            if (c.ch != ' ') {
                cv.setTextColor(fc);
                cv.drawChar(c.ch, px, py);
            }
            if (c.attr & 4) cv.drawFastHLine(px, py + CH - 1, CW, fc);
        }
    }
    if (showCursor && cursorVisible) {
        int px = x0 + cx * CW, py = y0 + cy * CH;
        cv.fillRect(px, py + CH - 2, CW, 2, th::ACCENT);
    }
    dirty = false;
}
