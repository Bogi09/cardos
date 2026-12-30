// Striscia LED (controller Spider Z): invio infrarosso + ponte HTTP per Echo, Variscite, telefono e Node-RED
//   http://<ip>/   pagina con i colori      GET /api/send?k=red[&n=1..10]      GET /api/state
#pragma once
#include <Arduino.h>

struct LedCmd { const char* k; uint32_t code; char key; const char* name; uint32_t col; };  // col = 0: non e' un colore
extern const LedCmd LED_CMDS[];
extern const int LED_N;

namespace led {
void begin();                          // dopo WiFi.mode()
bool send(const char* k, int n = 1);   // mette in coda; false se il comando non esiste
extern volatile int last;              // indice dell'ultimo comando inviato, -1 se nessuno
extern volatile uint32_t rev;          // cambia a ogni invio, anche dalla rete
}
