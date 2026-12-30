// CardOS — impostazioni di default (sovrascritte da /cardos/config.json sulla microSD)
#pragma once

#define CARDOS_VERSION "1.2.1"

// WiFi di fallback se la SD non c'è
#define DEF_WIFI_SSID   ""
#define DEF_WIFI_PASS   ""

// Agent sul server (cardputer_agent.py)
#define DEF_AGENT_URL   "http://192.168.1.50:8765"
#define DEF_AGENT_TOKEN ""

// SSH di default
#define DEF_SSH_NAME    "Home server"
#define DEF_SSH_HOST    "192.168.1.50"
#define DEF_SSH_PORT    22
#define DEF_SSH_USER    "user"

#define DEF_TZ          "CET-1CEST,M3.5.0,M10.5.0/3"   // Europe/Rome
#define DEF_BRIGHTNESS  90                              // 0-255

#define CONFIG_PATH     "/cardos/config.json"

// Pin microSD del Cardputer
#define SD_SCK  40
#define SD_MISO 39
#define SD_MOSI 14
#define SD_CS   12
