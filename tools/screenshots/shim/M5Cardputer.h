#pragma once
#include <Arduino.h>
#include <memory>
#include <vector>
#include "lgfx/v1/platforms/common.hpp"
#include "lgfx/v1/LGFXBase.hpp"
#include "lgfx/v1/LGFX_Sprite.hpp"
using namespace lgfx::v1::datum;
namespace fonts { using namespace lgfx::v1::fonts; }
namespace m5 { struct Power_Class { enum is_charging_t { is_discharging, is_charging }; }; }
struct Canvas : public lgfx::LGFX_Sprite {
    using lgfx::LGFX_Sprite::LGFX_Sprite;
    Canvas(void*) {}
    using lgfx::LGFX_Sprite::drawString;
    using lgfx::LGFX_Sprite::textWidth;
    size_t drawString(const String& s, int x, int y) { return lgfx::LGFX_Sprite::drawString(s.c_str(), x, y); }
    int textWidth(const String& s) { return lgfx::LGFX_Sprite::textWidth(s.c_str()); }
    void pushSprite(int, int) {}
};
#define M5Canvas Canvas
struct CardputerShim {
    struct { void setBrightness(int) {} int getBrightness() { return 90; } } Display;
    struct { int getBatteryLevel() { return 87; } int isCharging() { return m5::Power_Class::is_discharging; } } Power;
    struct { bool isEnabled() { return false; } void setVolume(int) {} void tone(int, int) {} } Speaker;
    void update() {}
};
extern CardputerShim M5Cardputer;
