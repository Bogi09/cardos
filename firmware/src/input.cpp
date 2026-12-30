// Tastiera: genera un evento solo per i tasti appena premuti (niente doppioni
// con il rollover) + autorepeat per il tasto tenuto premuto.
#include "input.h"
#include <M5Cardputer.h>
#include <vector>

static std::vector<Point2D_t> prevKeys;
static Key lastKey;
static Point2D_t lastPos;
static bool hasLast        = false;
static uint32_t lastTime   = 0;
static bool repeating      = false;
static const uint32_t REPEAT_DELAY = 420, REPEAT_RATE = 70;

static bool contains(const std::vector<Point2D_t>& v, const Point2D_t& p) {
    for (auto& k : v)
        if (k.x == p.x && k.y == p.y) return true;
    return false;
}

static bool isModifier(uint8_t first) {
    return first == KEY_FN || first == KEY_OPT || first == KEY_LEFT_CTRL || first == KEY_LEFT_SHIFT ||
           first == KEY_LEFT_ALT;
}

void inputBegin() {
    prevKeys.clear();
    hasLast = false;
}

static Key translate(const Point2D_t& pos, const Keyboard_Class::KeysState& st) {
    Key k;
    KeyValue_t kv = M5Cardputer.Keyboard.getKeyValue(pos);
    k.ctrl  = st.ctrl;
    k.alt   = st.alt;
    k.opt   = st.opt;
    k.shift = st.shift;
    if (st.fn) {
        switch ((uint8_t)kv.value_third) {
            case KEY_ESCAPE: k.type = Key::ESC; return k;
            case KEY_UP: k.type = Key::UP; return k;
            case KEY_DOWN: k.type = Key::DOWN; return k;
            case KEY_LEFT: k.type = Key::LEFT; return k;
            case KEY_RIGHT: k.type = Key::RIGHT; return k;
            case KEY_DELETE: k.type = Key::DEL; return k;
            default:
                if ((uint8_t)kv.value_third >= KEY_F1 && (uint8_t)kv.value_third <= KEY_F12) {
                    k.type = Key::FKEY;
                    k.ch   = (uint8_t)kv.value_third - KEY_F1 + 1;
                    return k;
                }
                break;  // fn + tasto senza funzione: tratta come tasto normale
        }
    }
    switch ((uint8_t)kv.value_first) {
        case KEY_TAB: k.type = Key::TAB; return k;
        case KEY_BACKSPACE: k.type = Key::BKSP; return k;
        case KEY_ENTER: k.type = Key::ENTER; return k;
    }
    k.type = Key::CHAR;
    bool upper = st.shift || M5Cardputer.Keyboard.capslocked();
    k.ch = upper ? kv.value_second : kv.value_first;
    return k;
}

Key inputPoll() {
    const auto& keys = M5Cardputer.Keyboard.keyList();
    auto& st         = M5Cardputer.Keyboard.keysState();
    Key out;
    uint32_t now = millis();

    // tasti nuovi rispetto al frame precedente
    for (auto& p : keys) {
        if (contains(prevKeys, p)) continue;
        KeyValue_t kv = M5Cardputer.Keyboard.getKeyValue(p);
        if (isModifier((uint8_t)kv.value_first)) continue;
        out       = translate(p, st);
        lastKey   = out;
        lastPos   = p;
        hasLast   = true;
        lastTime  = now;
        repeating = false;
        break;  // un evento per frame; gli altri arrivano al frame dopo
    }
    if (out) {
        // aggiungi solo il tasto emesso: gli altri nuovi verranno emessi dopo
        prevKeys.push_back(lastPos);
    }
    // rimuovi da prevKeys i tasti rilasciati
    for (size_t i = 0; i < prevKeys.size();) {
        if (!contains(keys, prevKeys[i])) prevKeys.erase(prevKeys.begin() + i);
        else ++i;
    }
    // tieni nei prev anche i modificatori premuti
    for (auto& p : keys) {
        KeyValue_t kv = M5Cardputer.Keyboard.getKeyValue(p);
        if (isModifier((uint8_t)kv.value_first) && !contains(prevKeys, p)) prevKeys.push_back(p);
    }
    if (out) return out;

    // autorepeat
    if (hasLast && contains(keys, lastPos)) {
        uint32_t wait = repeating ? REPEAT_RATE : REPEAT_DELAY;
        if (now - lastTime >= wait) {
            lastTime  = now;
            repeating = true;
            Key r     = translate(lastPos, st);
            r.repeat  = true;
            return r;
        }
    } else {
        hasLast = false;
    }
    return Key();
}
