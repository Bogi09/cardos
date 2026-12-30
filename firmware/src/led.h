// LED strip (Spider Z controller): infrared sender + HTTP bridge for other devices on the network
//   http://<ip>/   page with the colors      GET /api/send?k=red[&n=1..10]      GET /api/state
#pragma once
#include <Arduino.h>

struct LedCmd { const char* k; uint32_t code; char key; const char *en, *it; uint32_t col; };  // col = 0: not a color
extern const LedCmd LED_CMDS[];
extern const int LED_N;

namespace led {
void begin();                          // after WiFi.mode()
bool send(const char* k, int n = 1);   // queues it; false if the command does not exist
extern volatile int last;              // index of the last command sent, -1 if none
extern volatile uint32_t rev;          // changes on every send, including from the network
}
