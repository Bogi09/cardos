// Allarmi: polling periodico di /api/alerts in background, buzzer sui nuovi allarmi
#pragma once
#include <Arduino.h>
#include <vector>

namespace alerts {
struct Item {
    String level, key, msg;
};
void tick(bool allowed);              // chiamare nel loop (allowed=false durante l'SSH)
bool refresh();                       // fetch immediato
int count();
int critCount();
const std::vector<Item>& items();
uint32_t lastCheck();                 // millis dell'ultimo controllo riuscito
extern bool muted;                    // silenzia il buzzer finché gli allarmi non cambiano
}
