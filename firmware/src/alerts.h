// Alerts: periodic background polling of /api/alerts, buzzer on new alerts
#pragma once
#include <Arduino.h>
#include <vector>

namespace alerts {
struct Item {
    String level, key, msg;
};
void tick(bool allowed);              // call in the loop (allowed=false during SSH)
void reset();                         // forget everything (demo mode on/off)
bool refresh();                       // fetch now
int count();
int critCount();
const std::vector<Item>& items();
uint32_t lastCheck();                 // millis of the last successful check
extern bool muted;                    // mutes the buzzer until the alerts change
}
