#pragma once
#include <Arduino.h>

struct Key {
    enum Type : uint8_t { NONE, CHAR, ENTER, BKSP, TAB, ESC, UP, DOWN, LEFT, RIGHT, DEL, FKEY };
    Type type  = NONE;
    char ch    = 0;     // CHAR: carattere (shift già applicato); FKEY: 1..12
    bool ctrl  = false, alt = false, opt = false, shift = false;
    bool repeat = false;

    operator bool() const { return type != NONE; }
    // Navigazione "da menu": accetta anche ; . , / senza Fn
    bool isUp() const    { return type == UP    || (type == CHAR && ch == ';'); }
    bool isDown() const  { return type == DOWN  || (type == CHAR && ch == '.'); }
    bool isLeft() const  { return type == LEFT  || (type == CHAR && ch == ','); }
    bool isRight() const { return type == RIGHT || (type == CHAR && ch == '/'); }
    bool isBack() const  { return type == ESC || type == BKSP || (type == CHAR && ch == '`'); }
    bool isOk() const    { return type == ENTER; }
    bool is(char c) const { return type == CHAR && (ch == c || ch == (char)toupper(c)); }
};

void inputBegin();
Key inputPoll();   // chiamare una volta per loop, dopo M5Cardputer.update()
